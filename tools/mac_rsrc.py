# SPDX-License-Identifier: GPL-3.0-or-later
"""Reads a Mac resource fork: load(path) gives {(type, id): (data, name, attributes)}."""
import struct


def load(path):
    d = open(path, 'rb').read()
    data, rmap, _, _ = struct.unpack('>4I', d[:16])
    types = rmap + struct.unpack('>H', d[rmap + 24:rmap + 26])[0]
    names = rmap + struct.unpack('>H', d[rmap + 26:rmap + 28])[0]
    out = {}
    for t in range((struct.unpack('>H', d[types:types + 2])[0] + 1) & 0xffff):
        kind, n, refs = struct.unpack('>4sHH', d[types + 2 + 8 * t:types + 10 + 8 * t])
        for i in range(n + 1):
            p = types + refs + 12 * i
            id, name, x = struct.unpack('>HHI', d[p:p + 8])
            q = data + (x & 0xffffff)
            size, = struct.unpack('>I', d[q:q + 4])
            label = '' if name == 0xffff else d[names + name + 1:names + name + 1 + d[names + name]].decode('mac_roman')
            out[(kind.decode('mac_roman'), id)] = (d[q + 4:q + 4 + size], label, x >> 24)
    return out
