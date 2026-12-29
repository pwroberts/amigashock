#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Plays the tour of all levels (tools/make_tour.py) and tells what went wrong.

  tools/tour.py [--on host|68030|68060 ...] [--level N ...] [--keep] [--png] [--jobs N]

Each level is a run of its own. With more than one --on, output and pictures have to be the same everywhere. --keep has
the Mac compare every kept view with a new one. Everything stays in build/run/tour-*.
"""
import argparse
import os
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from types import SimpleNamespace

from libs_test import png
from make_tour import LEVELS, tour
from paths import ROOT
from play import play

os.environ.setdefault("SHOCK_HIDDEN", "1")      # so many windows would be in the way


def run(job):
    where, level, a = job
    base = ROOT / f"build/run/tour-{level}"
    base.mkdir(parents=True, exist_ok=True)
    script = base / f"script-{where}.txt"
    text = tour([level])
    if a.keep and where == "host":
        text = "keep 2\n" + text
    script.write_text(text)
    o = SimpleNamespace(script=script, textures=None, wide=False, saves=base, save="", on=None, logs=False, timeout=a.timeout,
                        fast=8, speed="max" if where != "host" else None, name=f"tour-{level}/{where}")
    for once_more in (False, True):             # README, "Game tests": the emulator's shared folder sometimes hangs
        code, out, folder = play(where, o)
        if code is not None:
            break
        print(f"level {level} on {where}: stopped" + ("" if once_more else ", once more"), flush=True)
    return code, out, folder


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--on", action="append", choices=["host", "68030", "68060"])
    p.add_argument("--level", action="append", type=int)
    p.add_argument("--keep", action="store_true")
    p.add_argument("--png", action="store_true")
    p.add_argument("--jobs", type=int, default=4, help="so many at the same time")
    p.add_argument("--timeout", type=float, default=240)
    a = p.parse_args()
    places = a.on or ["host"]
    levels = [(v[0], v[1]) for v in LEVELS if not a.level or v[0] in a.level]
    jobs = [(w, n, a) for n, _ in levels for w in places]
    with ThreadPoolExecutor(a.jobs) as pool:
        results = dict(zip([j[:2] for j in jobs], pool.map(run, jobs)))
    bad = scenes = 0
    for n, name in levels:
        said, first = [], None
        for w in places:
            code, out, folder = results[w, n]
            scenes += len(re.findall(r"^scene \S+: ok", out, re.M))
            if code != 0 or "tour: 3 scenes, 0 failed" not in out or "KEPT VIEW IS WRONG" in out:
                said.append(f"{w} FAILED (exit code {code})")
                said += [l for l in out.splitlines() if re.search(r"FAILED|^script:|WRONG", l)]
            same = [l for l in out.splitlines() if not l.startswith("time ") and "kept views" not in l]
            if first is None:
                first = same
            elif same != first:
                k = next((i for i, (x, y) in enumerate(zip(same, first)) if x != y), min(len(same), len(first)))
                said.append(f"{w} DIFFERS from {places[0]}: " + " / ".join(s[k] if k < len(s) else "-" for s in (same, first)))
            if a.png:
                for raw in folder.glob("*.raw"):
                    png(raw, raw.with_suffix(".png"))
        bad += bool(said)
        print(f"level {n}, {name}: " + ("ok" if not said else "\n   ".join(said)))
    print(f"{scenes} scenes went well on {', '.join(places)}; {bad} of {len(levels)} levels with problems")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
