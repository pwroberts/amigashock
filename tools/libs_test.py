#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Test the core libraries on the Mac and on emulated Amigas.

  tools/libs_test.py [--host] [--data folder]

The Mac and the Amiga must print the same text, so they must draw the same pixels.
Every resource of the game is also compared with what this script reads by itself.
The frames that were drawn go to build/pictures as PNG files.
"""
import argparse
import re
import struct
import subprocess
import sys
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from amiga_run import run
from paths import DATA, ROOT

EXTRA = ["ARCHIVE.DAT", "SAVGAM00.DAT"]  # these are resource files too
OTHER = ["SHADTABL.DAT", "IPAL.DAT"]
SOME = ["gamescr.res", "mfdart.res", "obj3d.res", "sideart.res"]  # every type, and LZW
CONFIGS = [  # build, CPU, Kickstart, fast RAM in MB, resource files (None: all)
    ("020", "68020", "3.0", 4, SOME),  # emulated at its real speed: all files take 10 minutes
    ("020", "68030", "3.1", 8, None),
    ("020", "68040", "3.1", 8, None),
    ("060", "68060", "3.1", 8, None),
]


def unlzw(data, size):
    """LG's LZW: 14-bit codes, 0x3fff ends the data, 0x3ffe empties the table."""
    out, table, prev, bit = bytearray(), [], None, 0
    while len(out) < size:
        i = bit >> 3
        code = int.from_bytes(data[i:i + 3].ljust(3, b"\0"), "big") >> (10 - (bit & 7)) & 0x3fff
        bit += 14
        if code == 0x3fff:
            break
        if code == 0x3ffe:
            table, prev = [], None
            continue
        if code < 256:
            s = bytes([code])
        elif code - 256 < len(table):
            s = table[code - 256]
        else:
            s = prev + prev[:1]
        if prev is not None and len(table) < 0x3ffe - 256:
            table.append(prev + s[:1])
        out += s
        prev = s
    assert len(out) == size
    return bytes(out)


def read_resources(path):
    """Yields id, type, compound?, data."""
    d = path.read_bytes()
    directory, = struct.unpack_from("<I", d, 0x7c)
    count, pos = struct.unpack_from("<HI", d, directory)
    for i in range(count):
        id, a, b = struct.unpack_from("<HII", d, directory + 6 + 10 * i)
        size, flags, csize, kind = a & 0xffffff, a >> 24, b & 0xffffff, b >> 24
        raw = d[pos:pos + csize]
        pos = pos + csize + 3 & ~3
        if id == 0:
            continue
        if flags & 1:
            table = 6 + 4 * struct.unpack_from("<H", raw)[0] if flags & 2 else 0
            raw = raw[:table] + unlzw(raw[table:], size - table)
        assert len(raw) == size
        yield id, kind, bool(flags & 2), raw


def swap(b, pos, fmt):
    """Turn little-endian numbers at pos into big-endian ones."""
    struct.pack_into(">" + fmt, b, pos, *struct.unpack_from("<" + fmt, b, pos))
    return pos + struct.calcsize("<" + fmt)


# Operands of the opcodes of 3d objects: h is 16 bits, i 32 bits; after * for each point.
OPS = {0: "", 1: "h6i", 2: "2h", 3: "2h*3i", 4: "h*h", 5: "h", 6: "6i2h", 8: "h*2h", 9: "h",
       10: "2hi", 11: "2hi", 12: "2hi", 13: "2h2i", 14: "2h2i", 15: "2h2i", 20: "h",
       21: "h3i", 22: "h3ih", 25: "h", 26: "h", 27: "h", 28: "2h", 29: "h*h2i", 30: "h",
       31: "h", 32: "2h", 34: "2h", 35: "2h", 36: "h2i", 37: "h*h2i", 38: "2h*h", 39: "3h"}
JUMPS = {1: [2], 6: [26, 28], 20: [2]}


def swap_object(b, start, end):
    todo, done = [start], set()
    while todo:
        pos = todo.pop()
        while pos not in done:
            done.add(pos)
            op, = struct.unpack_from("<H", b, pos)
            fixed, _, each = OPS[op].partition("*")
            n = struct.unpack_from("<H", b, pos + (4 if op == 38 else 2))[0] if each else 0
            jumps = [pos + struct.unpack_from("<h", b, pos + j)[0] for j in JUMPS.get(op, [])]
            pos = swap(b, swap(b, pos, "h"), fixed)
            for _ in range(n):
                pos = swap(b, pos, each)
            todo += jumps
            if op == 0:
                break
        assert pos <= end


def big_endian(kind, compound, data):
    """What a resource should look like in the memory of an Amiga."""
    b = bytearray(data)
    items = [(0, len(b))]
    if compound:
        n, = struct.unpack_from("<H", b)
        off = struct.unpack_from(f"<{n + 1}I", b, 2)
        swap(b, 0, f"H{n + 1}I")
        items = list(zip(off, off[1:]))
    for start, end in items:
        if kind == 2 and end - start >= 28:
            struct.pack_into("<I", b, start, 0)
            palette, = struct.unpack_from("<I", b, start + 24)
            swap(b, swap(b, start + 6, "4h") + 2, "4hI")
            if palette:
                swap(b, palette, "2h")
        elif kind == 3:
            lo, hi = struct.unpack_from("<2h", b, start + 36)
            swap(b, start, "H")
            swap(b, start + 36, "2h")
            swap(b, start + 72, f"2I2h{hi - lo + 2}h")
        elif kind == 15:
            swap_object(b, start, end)
    return bytes(b)


def expected(files, big):
    out = []
    for name, path in files.items():
        for id, kind, compound, data in read_resources(path):
            if big:
                data = big_endian(kind, compound, data)
            elif kind == 2 and compound:  # the pointer in each image is cleared
                b = bytearray(data)
                n, = struct.unpack_from("<H", b)
                off = struct.unpack_from(f"<{n + 1}I", b, 2)
                for a, z in zip(off, off[1:]):
                    b[a:a + 4] = bytes(4) if z - a >= 28 else b[a:a + 4]
                data = b
            out.append((name, id, f"res {name} {id:x} {kind} {zlib.crc32(data):08x}"))
    return [line for _, _, line in sorted(out)]


def png(raw, path):
    b = raw.read_bytes()
    rows = b"".join(b"\0" + b[768 + y * 320:1088 + y * 320] for y in range(200))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 320, 200, 8, 3, 0, 0, 0))
                     + chunk(b"PLTE", b[:768]) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def compare(label, code, text, want_res, want_rest):
    lines = text.splitlines()
    res = sorted((l for l in lines if l.startswith("res ") and l != "res write done"),
                 key=lambda l: (l.split()[1], int(l.split()[2], 16)))
    rest = [l for l in lines if not l.startswith("res ") or l == "res write done"]
    good = code == 0 and rest[-1:] == ["LIBRARY TESTS PASSED"]
    wrong = sorted(set(res) ^ set(want_res))
    differ = [f"{a}   (Mac: {b})" for a, b in zip(rest, want_rest or rest) if a != b]
    if want_rest and len(rest) != len(want_rest):
        differ.append(f"{len(rest)} lines, the Mac has {len(want_rest)}")
    good = good and not wrong and not differ
    print(f"{'ok ' if good else 'BAD'} {label}: exit code {code}, {len(res)} resources, "
          f"{sum(l.startswith('frame') for l in rest)} pictures", flush=True)
    if not good:
        print("\n".join([l for l in rest if "FAILED" in l][:20] + wrong[:20] + differ[:20]
                        or [text[-1000:] or "no output"]), flush=True)
    return good, rest


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--host", action="store_true", help="only on the Mac")
    p.add_argument("--data", type=Path, default=DATA, help="DATA folder of the PC game")
    a = p.parse_args()
    paths = {f.name.lower(): f for f in sorted(a.data.iterdir())
             if f.suffix == ".RES" or f.name in EXTRA}
    names = list(paths)

    out = ROOT / "build/run/libtest-host"
    out.mkdir(parents=True, exist_ok=True)
    r = subprocess.run([ROOT / "build/host/libtest", a.data, *names], cwd=out, capture_output=True, text=True)
    ok, rest = compare("Mac", r.returncode, r.stdout, expected(paths, False), None)
    pictures = ROOT / "build/pictures"
    pictures.mkdir(exist_ok=True)
    for name in re.findall(r"^frame (\w+)", r.stdout, re.M):
        png(out / f"{name}.raw", pictures / f"{name}.png")
    if a.host:
        return ok

    want = expected(paths, True)
    files = {f"data/{f.name.lower()}": f for f in [*paths.values(), *(a.data / n for n in OTHER)]}

    def one(cfg):
        build, cpu, kick, fast, some = cfg
        # The list of files is too long for a line in a script.
        listing = ROOT / f"build/run/files-{cpu}.txt"
        listing.write_text("".join(n + "\n" for n in some or names))
        res = [l for l in want if not some or l.split()[1] in some]
        code, text, _ = run(ROOT / f"build/{build}/libtest.exe", ["SYS:data", "@SYS:files.txt"], cpu=cpu,
                            kick=kick, fast=fast, name=f"libtest{build}-{cpu}", timeout=1800,
                            files={**files, "files.txt": listing})
        return compare(f"build {build} on {cpu}, Kickstart {kick}, {fast} MB fast", code, text, res, rest)[0]

    with ThreadPoolExecutor(4) as pool:
        return all([ok, *pool.map(one, CONFIGS)])


if __name__ == "__main__":
    sys.exit(0 if main() else 1)
