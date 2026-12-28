#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compares the Mac CD's game resources with the PC's after our byte-order conversion.

  mac_compare.py [--data PC_DATA_FOLDER] [-v]

Needs build/maccd (see mac_cd.py and mac_installer.py). The conversion is the one in libs_test.py,
which the library tests hold src/res to, byte for byte.
"""
import argparse, collections, struct
from pathlib import Path
import mac_rsrc
from libs_test import big_endian, read_resources
from paths import DATA

CD = Path(__file__).resolve().parent.parent / 'build/maccd'
KINDS = {'s???': 0, 'sSTR': 1, 'sIMG': 2, 'sFNT': 3, 'sANM': 4, 'sPAL': 5, 'sO3D': 15, 'snd ': 7}


def items(b, big=True):
    e = '>' if big else '<'
    n, = struct.unpack_from(e + 'H', b)
    off = struct.unpack_from('%s%dI' % (e, n + 1), b, 2)
    return [bytes(b[p:q]) for p, q in zip(off, off[1:])]


def unpack_rsd(b, order):
    """Pixels of a run-length packed image; its long counts are 16 bits, in the machine's order."""
    out, p = bytearray(), 0
    while p < len(b):
        c = b[p]
        p += 1
        if c == 0:
            out += b[p + 1:p + 2] * b[p]
            p += 2
        elif c < 0x80:
            out += b[p:p + c]
            p += c
        elif c > 0x80:
            out += bytes(c & 0x7f)
        else:
            n, = struct.unpack_from(order + 'H', b, p)
            p += 2
            if n == 0:
                break
            if n < 0x8000:
                out += bytes(n)
            elif n < 0xc000:
                out += b[p:p + n - 0x8000]
                p += n - 0x8000
            else:
                out += b[p:p + 1] * (n - 0xc000)
                p += 1
    return bytes(out)


def explain(kind, compound, mac, raw, want):
    """Why a resource differs from our conversion, if the reason is a known one."""
    if kind == 15:
        n, = struct.unpack_from('<H', raw)
        off = struct.unpack_from('<%dI' % (n + 1), raw, 2)
        if items(mac) == [raw[p:q] for p, q in zip(off, off[1:])]:
            return '3D objects still in PC order'
    if kind == 7:
        pos, pcm = struct.unpack_from('<H', raw, 20)[0], b''
        while pos < len(raw) and raw[pos]:
            size = int.from_bytes(raw[pos + 1:pos + 4], 'little')
            pcm += raw[pos + 4 + (2 if raw[pos] == 1 else 0):pos + 4 + size]
            pos += 4 + size
        size, = struct.unpack_from('>I', mac, 24)
        if mac[42:42 + size] == pcm:
            return 'same samples, Mac header'
    if kind == 2 and compound:
        pairs = [(x, y) for x, y in zip(items(mac), items(want)) if x != y]
        if all(len(x) >= 28 and len(y) >= 28 for x, y in pairs):
            if all(x[:28] == y[:28] and x[4] == 4 and unpack_rsd(x[28:], '>') == unpack_rsd(y[28:], '<')
                   for x, y in pairs):
                return 'same pixels, packing in Mac order'
            size = lambda b: struct.unpack_from('>2H', b, 8)
            if all(size(x)[0] >= 1.5 * size(y)[0] and size(x)[1] >= 2 * size(y)[1] for x, y in pairs):
                return 'redrawn for 640x480'
    return None


def mac_files():
    for folder in (CD / 'System Shock Data', CD / 'installed/System Shock/Data'):
        for p in sorted(folder.iterdir()):
            if p.name.endswith('.rsrc.rsrc'):
                yield p.name[:-10], mac_rsrc.load(p)


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--data', type=Path, default=DATA)
    a.add_argument('-v', action='store_true')
    a = a.parse_args()
    pc = {}
    for f in sorted(a.data.iterdir()):
        if f.suffix.upper() == '.RES' and f.name.upper()[:-4] not in ('FRNSTRNG', 'GERSTRNG', 'MFDFRN', 'MFDGER'):
            pc[f.name[:-4].lower()] = {i: (k, c, d) for i, k, c, d in read_resources(f)}
    allpc = {i: (n, *v) for n, r in pc.items() for i, v in r.items()}
    seen = set()
    for name, R in mac_files():
        count, notes = collections.Counter(), []
        for (t, id), (data, label, attr) in sorted(R.items(), key=lambda x: x[0][1]):
            seen.add(id)
            if id not in allpc:
                count['only Mac'] += 1
                notes.append('%x %s %d bytes: only on the Mac' % (id, t, len(data)))
                continue
            where, kind, comp, raw = allpc[id]
            want = big_endian(kind, comp, raw)
            if data == want:
                count['same'] += 1
                continue
            reason = explain(kind, comp, data, raw, want)
            if reason:
                count[reason] += 1
                continue
            if len(data) == len(want) and not comp:
                d = [i for i in range(len(data)) if data[i] != want[i]]
                count['differs'] += 1
                notes.append('%x %s kind %d: %d of %d bytes differ, first at %d' % (id, t, kind, len(d), len(data), d[0]))
                continue
            why = '%x %s kind %d: %d bytes, PC %d' % (id, t, kind, len(data), len(want))
            if comp:
                try:
                    m, p = items(data), items(want)
                    diff = [i for i, (x, y) in enumerate(zip(m, p)) if x != y]
                    why += '; items %d, PC %d; differ: %s' % (len(m), len(p), diff[:12])
                    if diff:
                        x, y = m[diff[0]], p[diff[0]]
                        k = next((i for i, (s, u) in enumerate(zip(x, y)) if s != u), -1)
                        why += ' | item %d: %d/%d bytes, first at %d: %s / %s' % (
                            diff[0], len(x), len(y), k, x[:32].hex(), y[:32].hex())
                except struct.error:
                    why += '; not a reference table'
            count['differs'] += 1
            notes.append(why)
        missing = [i for i in pc.get(name, {}) if i not in {k[1] for k in R}]
        print('%-9s %s%s' % (name, dict(count), '; PC ids not here: ' + ' '.join('%x' % i for i in missing) if missing else ''))
        for n in notes if a.v else notes[:8]:
            print('    ' + n[:260])
    print('PC resources not on the Mac:')
    for n, r in pc.items():
        left = [i for i in r if i not in seen]
        if left:
            print('  %-9s %d of %d: %s' % (n, len(left), len(r), ' '.join('%x' % i for i in left[:12])))


if __name__ == '__main__':
    main()
