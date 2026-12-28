#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks that files contain no game data, before they are published.

  tools/nodata.py [FILE or FOLDER...]       without any: everything that git has or would add, but ShockMac/

Looks for any 32 bytes of the game's files, as they are, unpacked, and converted for the Amiga. Needs the
game's data (paths.py). ShockMac/ is as Night Dive released it: its test projects do have a few of the
game's textures and 3D objects.
"""
import subprocess
import sys
from pathlib import Path

from libs_test import big_endian, read_resources
from paths import DATA, ROOT

N = 32
# Text of a puzzle that is in the source as well as in the data, also in Night Dive's.
KNOWN = {"src/game/mfdgames.c"}


def pieces():
    known = {}

    def add(b, name):
        for i in range(0, len(b) - N + 1, N):
            if len(set(b[i:i + N])) > 10:        # not just a pattern
                known.setdefault(bytes(b[i:i + N]), name)
    for p in sorted(DATA.iterdir()):
        if p.suffix.upper() not in (".RES", ".DAT", ".BIN"):
            continue
        with open(p, "rb") as f:
            b = f.read(4_000_000 if p.name.upper()[3:] in ("ALOG.RES", "BARK.RES") else -1)     # speech
        add(b, p.name)
        if b.startswith(b"LG Res File") and len(b) == p.stat().st_size:
            for id, kind, compound, data in read_resources(p):
                add(data, f"{p.name}, resource {id:x}")
                if kind in (2, 3, 15):
                    add(big_endian(kind, compound, data), f"{p.name}, resource {id:x}")
    if len(known) < 100_000:
        raise SystemExit(f"{DATA} doesn't have the game's data, so nothing can be checked")
    return known


def find(files):
    """Returns [(file, how many pieces, where the first is from)]."""
    known, bad = pieces(), []
    for p in files:
        b, i, n, first = p.read_bytes(), 0, 0, None
        while i <= len(b) - N:
            name = known.get(b[i:i + N])
            n += name is not None
            first = first or name
            i += N if name else 1
        if n:
            bad.append((p, n, first))
    return bad


def main():
    if sys.argv[1:]:
        files = [q for a in map(Path, sys.argv[1:]) for q in ([a] if a.is_file() else sorted(a.rglob("*"))) if q.is_file()]
    else:
        out = subprocess.run(["git", "ls-files", "-z", "-co", "--exclude-standard"], cwd=ROOT, check=True, capture_output=True)
        files = [ROOT / f for f in out.stdout.decode().split("\0") if f and not f.startswith("ShockMac")
                 and f not in KNOWN and (ROOT / f).is_file()]
    bad = find(files)
    for p, n, first in bad:
        print(f"{p}: {n} pieces, the first from {first}")
    print(f"{len(files)} files checked, {len(bad)} with game data")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
