#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""A profile by part of the source: tools/profile_groups.py FILE.prof EXE [folder|file]"""
import bisect
import struct
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
prof, exe, how = Path(sys.argv[1]), sys.argv[2], (sys.argv[3:] or ["folder"])[0]
nm = next((ROOT / "toolchain").glob("*/bin/m68k-amigaos-nm"))


def symbols(what):
    out = subprocess.run([nm, "-A", *what], capture_output=True, text=True).stdout
    for line in out.splitlines():
        where, rest = line.split(":", 1) if ":" in line else ("", line)
        w = rest.split()
        if len(w) == 3 and w[1] in "tT" and not w[2].startswith((".", "__sdata", "__etext")):
            yield where, int(w[0], 16), w[2]


home = {name: Path(where).relative_to(ROOT / "build/020") for where, _, name in
        symbols(sorted((ROOT / "build/020").rglob("*.o")))}
syms = sorted((a, n) for _, a, n in symbols([exe]))
keys = [a for a, _ in syms]
start = dict((n, a) for a, n in syms)["_start"]
data = prof.read_bytes()
where = [(a + start) & 0xffffffff for a in struct.unpack(f">{len(data) // 4}I", data)]
groups, inside = Counter(), {}
for a in where:
    n = syms[bisect.bisect(keys, a) - 1][1] if a < keys[-1] + 4096 else "(system)"
    p = home.get(n)
    g = "(C library, system)" if p is None else str(p.parent if how == "folder" else p)
    groups[g] += 1
    inside.setdefault(g, Counter())[n] += 1
for g, k in groups.most_common(30):
    print(f"{100 * k / len(where):5.1f}% {g}: " + ", ".join(f"{n} {100 * c / len(where):.1f}" for n, c in inside[g].most_common(9)))
