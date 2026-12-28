#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reads a classic Mac (HFS) disk image, such as the System Shock Mac CD.

  mac_cd.py list IMAGE
  mac_cd.py extract IMAGE FOLDER   (data forks as NAME, resource forks as NAME.rsrc)

Never changes the image. The extracted files are game data: don't publish them.
"""
import os, struct, sys


class Volume:
    def __init__(self, path):
        self.f = open(path, 'rb')
        m = self.read(1024, 162)
        if m[:2] != b'BD':
            raise SystemExit('no HFS volume at the start of ' + path)
        self.blocks, self.bsize = struct.unpack('>HI', m[18:24])
        self.first = struct.unpack('>H', m[28:30])[0] * 512
        self.files_count, self.dirs_count = struct.unpack('>II', m[84:92])
        self.name = m[37:37 + m[36]].decode('mac_roman')
        xsize, = struct.unpack('>I', m[130:134])
        csize, = struct.unpack('>I', m[146:150])
        self.overflow = {}
        for key, data in self.leaves(self.fork(3, 0, exts(m[134:146]), xsize)):
            kind, fid, start = struct.unpack('>BIH', key[1:8])
            self.overflow[(fid, kind, start)] = exts(data[:12])
        self.dirs, self.files = {1: (0, '')}, []
        for key, data in self.leaves(self.fork(4, 0, exts(m[150:162]), csize)):
            parent, = struct.unpack('>I', key[2:6])
            name = key[7:7 + key[6]].decode('mac_roman')
            if data[0] == 1:
                self.dirs[struct.unpack('>I', data[6:10])[0]] = (parent, name)
            elif data[0] == 2:
                fid, = struct.unpack('>I', data[20:24])
                dsize, = struct.unpack('>I', data[26:30])
                rsize, = struct.unpack('>I', data[36:40])
                self.files.append(dict(
                    parent=parent, name=name, id=fid, type=data[4:8], creator=data[8:12],
                    dsize=dsize, rsize=rsize, modified=struct.unpack('>I', data[48:52])[0],
                    dext=exts(data[74:86]), rext=exts(data[86:98])))

    def read(self, off, n):
        self.f.seek(off)
        d = self.f.read(n)
        if len(d) != n:
            raise SystemExit('image ends early, at %d' % off)
        return d

    def fork(self, fid, kind, first, size):
        out, blocks, need = [], 0, (size + self.bsize - 1) // self.bsize
        ext = first
        while True:
            for start, count in ext:
                out.append(self.read(self.first + start * self.bsize, count * self.bsize))
                blocks += count
            if blocks >= need:
                return b''.join(out)[:size]
            ext = self.overflow.get((fid, kind, blocks))
            if not ext:
                raise SystemExit('file %d: extent at block %d missing' % (fid, blocks))

    def leaves(self, tree):
        if not tree:
            return
        node, = struct.unpack('>I', tree[24:28])
        while node:
            n = tree[node * 512:node * 512 + 512]
            nxt, _, kind, _, count = struct.unpack('>IIbBH', n[:12])
            assert kind == -1
            for i in range(count):
                a, = struct.unpack('>H', n[510 - 2 * i:512 - 2 * i])
                b, = struct.unpack('>H', n[508 - 2 * i:510 - 2 * i])
                rec = n[a:b]
                klen = rec[0]
                yield rec[:klen + 1], rec[(klen + 2) & ~1:]
            node = nxt

    def path(self, f):
        parts, p = [f['name']], f['parent']
        while p > 2:
            p, name = self.dirs[p]
            parts.insert(0, name)
        return parts

    def data(self, f):
        return self.fork(f['id'], 0, f['dext'], f['dsize'])

    def rsrc(self, f):
        return self.fork(f['id'], 0xff, f['rext'], f['rsize'])


def exts(b):
    v = struct.unpack('>6H', b[:12])
    return [(v[i], v[i + 1]) for i in (0, 2, 4) if v[i + 1]]


def safe(part):
    part = ''.join(c if c.isprintable() and c not in '/:' else '_' for c in part)
    return part if part.strip('.') else '_'


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ('list', 'extract'):
        raise SystemExit(__doc__)
    v = Volume(sys.argv[2])
    print('%s: %d files, %d folders (volume says %d, %d)' % (
        v.name, len(v.files), len(v.dirs) - 2, v.files_count, v.dirs_count))
    for f in sorted(v.files, key=lambda f: v.path(f)):
        p = v.path(f)
        print('%-4s %-4s %10d %10d  %s' % (f['type'].decode('mac_roman'), f['creator'].decode('mac_roman'),
                                          f['dsize'], f['rsize'], '/'.join(p)))
        if sys.argv[1] == 'extract':
            out = os.path.join(sys.argv[3], *map(safe, p))
            os.makedirs(os.path.dirname(out), exist_ok=True)
            if f['dsize'] or not f['rsize']:
                open(out, 'wb').write(v.data(f))
            if f['rsize']:
                open(out + '.rsrc', 'wb').write(v.rsrc(f))


if __name__ == '__main__':
    main()
