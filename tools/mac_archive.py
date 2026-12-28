#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks our conversion of saved games and maps against the Mac CD's own ARCHIVE.

  mac_archive.py [-v]

The Mac's archive.data (a new game: 16 levels) holds the same structs as the PC's ARCHIVE.DAT, but in the Mac's
byte order and alignment, which is also the Amiga's. So: convert the PC's with the field lists that
src/game/port/pcsave.c uses, and compare. The one known difference is the size of the event queue in the map header: 64 on the PC, 128 on the
Mac. Needs build/maccd (see mac_cd.py and mac_installer.py).
"""
import argparse, collections, re 
from pathlib import Path
import mac_rsrc
from libs_test import read_resources
from paths import DATA, ROOT

ARCHIVE = ROOT / 'build/maccd/System Shock Data/archive.data.rsrc'
SOURCE = ROOT / 'src/game/port/pcsave.c'
CLASSES = 'Gun Ammo Physics Grenade Drug Hardware Software Bigstuff Smallstuff Fixture Door Animating Trap Container Critter'.split()
PC_SIZE = dict(b=1, s=2, i=4, e=1, p=4, z=0)


def lzw(d):
    """unlzw without knowing the size: the end code tells."""
    out, table, prev, bit = bytearray(), [], None, 0
    while True:
        i = bit >> 3
        code = int.from_bytes(d[i:i + 3].ljust(3, b'\0'), 'big') >> (10 - (bit & 7)) & 0x3fff
        bit += 14
        if code == 0x3fff or bit > len(d) * 8 + 14:
            return bytes(out)
        if code == 0x3ffe:
            table, prev = [], None
            continue
        s = bytes([code]) if code < 256 else table[code - 256] if code - 256 < len(table) else prev + prev[:1]
        if prev is not None and len(table) < 0x3ffe - 256:
            table.append(prev + s[:1])
        out += s
        prev = s


def fields(text):
    for n, t in re.findall(r'(\d*)([a-z])', text):
        yield from [t] * int(n or 1)


def convert(d, text, once=''):
    """Big-endian structs with 2-byte alignment; returns data and a mask with 0 for padding and pointers."""
    out, mask, pos = bytearray(), bytearray(), 0
    for part, repeat in ((once, False), (text, True)):
        fs = list(fields(part))
        while fs and pos < len(d):
            for t in fs:
                n = PC_SIZE[t]
                if t in 'sip' and len(out) & 1:
                    out.append(0); mask.append(0)
                out += d[pos:pos + n][::-1] if t in 'si' else bytes(4) if t == 'p' else d[pos:pos + n]
                mask += bytes([t != 'p']) * n
                pos += n
            if len(out) & 1 and any(t in 'sip' for t in fs):
                out.append(0); mask.append(0)
            if not repeat:
                break
    return bytes(out), bytes(mask)


def layouts():
    """number of the resource within a level: (name, field list, field list of what comes first, from pcsave.c?)"""
    s = SOURCE.read_text()
    one = lambda what: re.search(what + r'.*?"([^"]+)"', s, re.S).group(1)
    L = {2: ('map version', None), 3: ('object version', None),
         4: ('map header', one(r'id \+ FULLMAP')), 5: ('map', one(r'id \+ MAP_ELEMENTS')),
         7: ('textures', one(r'id \+ TEXTURES')), 8: ('objects', one(r'id \+ OBJECTS')),
         9: ('object refs', one(r'id \+ OBJ_REFS')), 42: ('animated textures', one(r'id \+ ANIM_TEXTURES'))}
    for i, f in enumerate(re.findall(r'CLASS\(\w+, \w+, "([^"]+)"\)', s)):
        L[10 + i] = (CLASSES[i], f)
        L[25 + i] = (CLASSES[i] + ' default', f)
    head, amap = re.search(r'offsetof\(LevelData, auto_maps\), "([^"]+)".*?"([^"]+)"', s, re.S).groups()
    L[45] = ('level data', amap, head)
    # Not loaded by pcsave.c yet; these are proposals.
    L.update({6: ('schedule (empty)', None), 43: ('cameras', 's'), 44: ('camera surrogates', 's'),
              46: ('map notes', 'b'), 47: ('map notes magic', None), 48: ('player physics', None),
              49: ('paths', '4s20b'), 50: ('used paths', 's'), 51: ('animations', 'sbs2is'),
              52: ('animation count', 's'), 53: ('height semaphores', 'b')})
    return L


def main():
    a = argparse.ArgumentParser()
    a.add_argument('-v', action='store_true')
    a = a.parse_args()
    mac = {i: lzw(d) if l[:1] in 'zx' else d for (_, i), (d, l, _) in mac_rsrc.load(ARCHIVE).items()}
    pc = {i: d for i, _, _, d in read_resources(DATA / 'ARCHIVE.DAT')}
    print('%d resources on the Mac, %d on the PC, %d ids in common' % (len(mac), len(pc), len(set(mac) & set(pc))))
    L, bad = layouts(), 0
    for n in sorted(L):
        name, text, *head = L[n]
        ids = [i for i in sorted(mac) if i >= 4002 and i % 100 == n]
        res, notes = collections.Counter(), []
        for i in ids:
            m, p = mac[i], pc[i]
            if text is None:
                res['same as on the PC, not converted' if m == p else 'differs'] += 1
                continue
            w, mask = convert(p, text, *head)
            if len(w) != len(m):
                res['SIZE'] += 1
                notes.append('%d: size %d, ours %d' % (i, len(m), len(w)))
                continue
            d = [k for k in range(len(m)) if m[k] != w[k] and mask[k]]
            res['same' if not d else 'DIFFERS'] += 1
            if d:
                k = max(0, d[0] - 8) & ~1
                notes.append('%d: %d of %d bytes, first at %d: Mac %s ours %s' % (
                    i, len(d), len(m), d[0], m[k:k + 24].hex(), w[k:k + 24].hex()))
        bad += res['SIZE'] + res['DIFFERS']
        print('%2d %-20s %-18s %s' % (n, name, text or '', dict(res)))
        for x in notes if a.v else notes[:3]:
            print('     ' + x)
    print('%d resources differ' % bad)


if __name__ == '__main__':
    main()
