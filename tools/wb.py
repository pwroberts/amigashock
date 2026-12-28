#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Unpacks an archive of tools/package.py onto an emulated Amiga with a real Workbench, where a
script for tests/typer double-clicks the icons.

  tools/wb.py [--fast 8] [--option NAME=VALUE] [--first ARCHIVE] [--name wb] ARCHIVE script

With --first, that archive is unpacked first. The game's data and saved games are copied into the drawer if the
archive has none, as a player does.

Pictures end up in build/run/NAME/hd, as .png too.
"""
import argparse
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

import package
from amiga_run import run
from libs_test import png
from paths import DATA, ROOT
from play import data_files

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument("--fast", type=int, default=8)
p.add_argument("--kick", default="3.1")
p.add_argument("--cpu", default="68030")
p.add_argument("--option", action="append", default=[])
p.add_argument("--timeout", type=float, default=110)
p.add_argument("--first")
p.add_argument("--name", default="wb")
p.add_argument("archive")
p.add_argument("script")
a = p.parse_args()
hd = ROOT / "build/run" / a.name / "hd"
shutil.rmtree(hd, ignore_errors=True)
hd.mkdir(parents=True)
for name in ([a.first] if a.first else []) + [a.archive]:
    subprocess.run([package.BIN / "lha", "xqf", Path(name).resolve()], cwd=hd, check=True, capture_output=True)
game = hd / "SystemShock"
if not (game / "data/archive.dat").exists():
    for f in data_files():
        shutil.copyfile(f, game / "data" / f.name.lower())
    for f in DATA.glob("SAVGAM0?.DAT"):
        shutil.copyfile(f, game / f.name.lower())
package.icon(hd / "Disk.info", package.DISK, package.SRC / "doc.svg", (20, 20), window=(100, 20, 300, 90))
setup = """DF0:C/Assign >NIL: ENV: RAM:
DF0:C/Assign >NIL: T: RAM:
DF0:C/Assign >NIL: C: DF0:C
DF0:C/Assign >NIL: L: DF0:L
DF0:C/Assign >NIL: LIBS: DF0:Libs
DF0:C/Assign >NIL: LIBS: DF0:Classes ADD
DF0:C/Assign >NIL: DEVS: DF0:Devs
DF0:C/Assign >NIL: SYS: DF0:
DF0:C/Assign >NIL: REXX: RAM:\nDF0:C/AddDataTypes REFRESH QUIET
"""
code, text, base = run(ROOT / "build/020/typer.exe", ["shell", "wb.txt", "LoadWB"], a.cpu, a.kick, a.fast,
                       timeout=a.timeout, name=a.name, files={"wb.txt": a.script}, setup=setup, extra=a.option)
print(f"exit code {code}\n{text}", end="")


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


for f in sorted(hd.glob("*.scr")):
    size, rest = f.read_bytes().split(b"\n", 1)
    w, h = map(int, size.split())
    rows = b"".join(b"\0" + rest[768 + y * w:768 + (y + 1) * w] for y in range(h) for _ in range(2 if w > 400 and h < 300 else 1))
    f.with_suffix(".png").write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, len(rows) // (w + 1), 8, 3, 0, 0, 0))
        + chunk(b"PLTE", rest[:768]) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
    print(f.with_suffix(".png"))
for f in sorted(hd.glob("*.raw")):
    png(f, f.with_suffix(".png"))
    print(f.with_suffix(".png"))
sys.exit(code != 0)
