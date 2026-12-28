#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Where the game's time goes on an emulated Amiga, by function.

  tools/profile.py [--on 68020] [--speed real] [--png] script [...]     the script has "profile start" and "profile NAME"

  tools/profile.py --file turning.prof [EXE]        decodes one that a real Amiga made; EXE is that version, with symbols

The options are those of tools/play.py. FS-UAE is close to a real 68020, and only that.
"""
import bisect
import struct
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
args = sys.argv[1:]
if args[:1] == ["--file"]:
    files = [Path(args[1])]
    exe = Path(args[2]) if len(args) > 2 else ROOT / "build/020/shock.exe"
else:
    if "--on" not in args:
        args = ["--on", "68020"] + args
    if "--speed" not in args:
        args = ["--speed", "real"] + args
    cpu = args[args.index("--on") + 1]
    hd = ROOT / f"build/run/play-{cpu}/hd"
    subprocess.run([sys.executable, ROOT / "tools/play.py", *args])
    exe = ROOT / f"build/{'060' if cpu == '68060' else '020'}/shock.exe"
    files = sorted(hd.glob("*.prof"))
nm = next((ROOT / "toolchain").glob("*/bin/m68k-amigaos-nm"))
syms = sorted((int(l.split()[0], 16), l.split()[2]) for l in
              subprocess.run([nm, exe], capture_output=True, text=True).stdout.splitlines()
              if len(l.split()) == 3 and l.split()[1] in "tT" and not l.split()[2].startswith((".", "__sdata", "__etext")))
start = dict((n, a) for a, n in syms)["_start"]
end = max(a for a, _ in syms) + 4096
keys = [a for a, _ in syms]
for f in files:
    d = f.read_bytes()
    where = struct.unpack(f">{len(d) // 4}I", d)
    c = Counter()
    for a in where:
        a = (a + start) & 0xffffffff
        c[syms[bisect.bisect(keys, a) - 1][1] if a < end else "(system)"] += 1
    print(f"== {f.stem}: {len(where)} samples, {len(where) / 50:.1f} s")
    for n, k in c.most_common(45):
        print(f"{100 * k / len(where):5.1f}% {n}")
