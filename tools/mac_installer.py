#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Unpacks a "Smaller Installer" (Bill Goodman, 1995) made for the Mac, such as "SS Installer" on the System Shock CD.

  mac_installer.py list INSTALLER
  mac_installer.py extract INSTALLER FOLDER   (data forks as NAME, resource forks as NAME.rsrc)

The data fork is a Compact Pro archive with its directory at the front. Nothing in the installer is run.
Every file's checksum is checked. The extracted files are game data: don't publish them.
"""
import os, struct, sys, zlib
from concurrent.futures import ProcessPoolExecutor
from mac_cd import safe

BLOCK = 0x1fff0


def directory(d):
    crc, count, comment = struct.unpack('>IHB', d[:7])
    pos, files = 7 + comment, []

    def entries(n, folder):
        nonlocal pos
        while n > 0:
            size, isdir = d[pos] & 0x7f, d[pos] & 0x80
            name = d[pos + 1:pos + 1 + size].decode('mac_roman')
            pos += 1 + size
            n -= 1
            if isdir:
                sub, = struct.unpack('>H', d[pos:pos + 2])
                pos += 2
                entries(sub, folder + [name])
                n -= sub
            else:
                v = struct.unpack('>BI4s4sIIHIHIIII', d[pos:pos + 45])
                pos += 45
                files.append(dict(path=folder + [name], offset=v[1], type=v[2], creator=v[3], modified=v[5],
                                  crc=v[7], flags=v[8], rsize=v[9], dsize=v[10], rcomp=v[11], dcomp=v[12]))
    entries(count, [])
    if zlib.crc32(d[4:pos], 0) ^ 0xffffffff != crc:
        print('note: directory checksum differs')
    return files


def table(d, pos, size):
    """Canonical prefix code, as a lookup by (length, code)."""
    n = d[pos]
    if n * 2 > size:
        raise ValueError('bad code table')
    lens = [x for b in d[pos + 1:pos + 1 + n] for x in (b >> 4, b & 15)]
    look, code = [None] * 32768, 0
    for length in range(1, 16):
        for sym, l in enumerate(lens):
            if l == length:
                span = 1 << (15 - length)
                if code + span > 32768:
                    raise ValueError('bad code')
                look[code:code + span] = [(sym, length)] * span
                code += span
    return look, pos + 1 + n


def lzh(d):
    out, pos, bits, nbits, end = bytearray(), 0, 0, 0, len(d)
    while pos < end:
        lit, pos = table(d, pos, 256)
        lng, pos = table(d, pos, 64)
        off, pos = table(d, pos, 128)
        start, used, bits, nbits = pos, 0, 0, 0
        while used < BLOCK:
            while nbits < 48:
                bits = (bits << 8) | (d[pos] if pos < end else 0)
                pos += 1
                nbits += 8
            if nbits <= 8 * (pos - end):         # only padding left
                return out
            nbits -= 1
            if (bits >> nbits) & 1:
                sym, l = lit[(bits >> (nbits - 15)) & 32767] or (0, 99)
                if l == 99:
                    return out
                nbits -= l
                out.append(sym)
                used += 2
            else:
                e = lng[(bits >> (nbits - 15)) & 32767]
                if not e:
                    return out
                length = e[0]
                nbits -= e[1]
                e = off[(bits >> (nbits - 15)) & 32767]
                if not e:
                    return out
                nbits -= e[1]
                nbits -= 6
                dist = ((e[0] << 6) | ((bits >> nbits) & 63)) or 8192
                used += 3
                for _ in range(length):
                    out.append(out[-dist] if dist <= len(out) else 0)
            bits &= (1 << nbits) - 1
        pos -= nbits // 8                   # unused whole bytes go back
        pos += 3 if (pos - start) & 1 else 2
    return out


def unrle(d, size):
    out, i, saved, half, n = bytearray(), 0, 0, False, len(d)
    while len(out) < size:
        if half:
            b, half = 0x81, False
        else:
            if i >= n:
                break
            b = d[i]
            i += 1
        if b != 0x81:
            out.append(b)
            saved = b
            continue
        if i >= n:
            out.append(b)
            break
        b = d[i]
        i += 1
        if b == 0x82:
            b = d[i] if i < n else 0
            i += 1
            if b:
                out += bytes([saved]) * (b - 1)
            else:
                out += b'\x81\x82'
                saved = 0x82
        elif b == 0x81:
            out.append(0x81)
            saved, half = 0x81, True
        else:
            out += bytes([0x81, b])
            saved = b
    return bytes(out[:size])


def unpack(d, size, packed):
    return unrle(lzh(d) if packed else d, size)


def extract(f, packed, folder):
    if f['flags'] & 1:
        raise ValueError('encrypted: ' + f['path'][-1])
    r = unpack(packed[:f['rcomp']], f['rsize'], f['flags'] & 2)
    a = unpack(packed[f['rcomp']:], f['dsize'], f['flags'] & 4)
    out = os.path.join(folder, *map(safe, f['path']))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    if a or not r:
        open(out, 'wb').write(a)
    if r:
        open(out + '.rsrc', 'wb').write(r)
    return 'ok ' if zlib.crc32(a, zlib.crc32(r)) ^ 0xffffffff == f['crc'] else 'BAD'


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ('list', 'extract'):
        raise SystemExit(__doc__)
    d, bad = open(sys.argv[2], 'rb').read(), 0
    files = directory(d)
    states = [''] * len(files)
    if sys.argv[1] == 'extract':
        packed = [d[f['offset']:f['offset'] + f['rcomp'] + f['dcomp']] for f in files]
        with ProcessPoolExecutor(4) as pool:
            states = pool.map(extract, files, packed, [sys.argv[3]] * len(files))
    for f, state in zip(files, states):
        bad += state == 'BAD'
        print('%s %-4s %-4s %9d %9d  %s' % (state, f['type'].decode('mac_roman'), f['creator'].decode('mac_roman'),
                                           f['dsize'], f['rsize'], '/'.join(f['path'])), flush=True)
    if bad:
        raise SystemExit('%d files failed their checksum' % bad)


if __name__ == '__main__':
    main()
