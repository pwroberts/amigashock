#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Puts .raw pictures side by side in one .png: tools/sheet.py OUT.png PICTURE.raw..."""
import struct
import sys
import zlib

shots = [open(p, "rb").read() for p in sys.argv[2:]]
rows = b""
for r in range(0, len(shots), 3):
    for y in range(200):
        rows += b"\0"
        for k in range(r, r + 3):
            b = shots[k] if k < len(shots) else bytes(64768)
            rows += b"".join(b[3 * v:3 * v + 3] for v in b[768 + y * 320:1088 + y * 320])
high = len(rows) // 2881


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


open(sys.argv[1], "wb").write(
    b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 960, high, 8, 2, 0, 0, 0))
    + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
