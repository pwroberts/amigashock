#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Plays random games of tools/monkey.py on the Mac twice, with and without keeping the view (keep_view),
and compares everything that they print and every picture: skipping the drawing must change nothing else.

  tools/monkey_same.py [--first N] [--count N] [--frames N]
"""
import argparse
import os
import random
import re
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor

from monkey import script
from paths import DATA, ROOT


def play(seed, frames, keep):
    r = random.Random(seed)
    out = ROOT / f"build/run/same-{seed}-{keep}"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    (out / "shock.cfg").write_text("fps 0\n")
    save = r.randrange(8)
    shutil.copyfile(DATA / f"SAVGAM0{save}.DAT", out / f"savgam0{save}.dat")
    lines, text, n = [l for l in script(r, frames).split("\n") if not l.startswith(("keep ", "load", "save"))], [f"keep {keep}"], 0
    for l in lines:
        text.append(l)
        if l.startswith("run ") and r.random() < .3:
            n += 1
            text += [f"run {r.randint(5, 30)}", "where", f"shot s{n}"]       # stands still for a while
    (out / "script.txt").write_text("\n".join(text))
    p = subprocess.run(["perl", "-e", "alarm 100; exec @ARGV", ROOT / "build/host/shock", "-data", DATA,
                        "-script", "script.txt", f"savgam0{save}.dat"], cwd=out, capture_output=True, text=True,
                       errors="replace", env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0", SHOCK_SPRITE=str(seed % 2) if seed % 2 else ""))
    kept = re.search(r"(\d+) kept views shown", p.stdout)
    return p.returncode, [l for l in p.stdout.split("\n") if "kept views" not in l], int(kept[1]) if kept else 0


def both(seed):
    a, b = play(seed, args.frames, 0), play(seed, args.frames, 1)
    if a[:2] == b[:2]:
        return seed, None, b[2], len(a[1])
    i = next((i for i, (x, y) in enumerate(zip(a[1], b[1])) if x != y), -1)
    return seed, (a[0], b[0], i, a[1][i], b[1][i]), b[2], len(a[1])


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--first", type=int, default=1)
    p.add_argument("--count", type=int, default=16)
    p.add_argument("--frames", type=int, default=1500)
    args = p.parse_args()
    with ThreadPoolExecutor(6) as pool:
        r = list(pool.map(both, range(args.first, args.first + args.count)))
    for seed, d, kept, n in r:
        if d:
            print(seed, *d)
    print(f"{sum(d is not None for _, d, _, _ in r)} of {len(r)} differ; {sum(x[2] for x in r)} views skipped, {sum(x[3] for x in r)} lines compared")
