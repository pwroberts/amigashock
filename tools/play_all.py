#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Plays every script of tests/play on the Mac and on emulated A1200s, and compares.

  tools/play_all.py [NAME...]

Two emulated machines run at the same time: a 68030 with Kickstart 3.1 and a 68060. Then
tests/play/live.txt plays through the Amiga's own keyboard and mouse input, started from a
Shell and as from an icon, also with 4 MB of fast RAM and Kickstart 3.0. Last comes the tour of all levels (tools/tour.py).
"""
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

from paths import GRID_SAVES, LEVER_SAVES, ROOT

SCRIPTS = {"walk": "SAVGAM00.DAT", "newgame": "", "continue": "", "log": "SAVGAM06.DAT",
           "sound": "SAVGAM06.DAT", "panels": "SAVGAM06.DAT", "die": "SAVGAM06.DAT",
           "reload": "SAVGAM00.DAT", "names": "SAVGAM03.DAT",
           "video": "SAVGAM03.DAT", "grid": "SAVGAM00.DAT", "far": "SAVGAM02.DAT", "drag": "SAVGAM00.DAT", "keep": "SAVGAM04.DAT",
           "voice": "SAVGAM04.DAT", "map": "SAVGAM06.DAT", "games": "SAVGAM06.DAT", "items": "SAVGAM06.DAT", "options": "SAVGAM06.DAT", "loot": "", "lever": "SAVGAM07.DAT", "space": "SAVGAM04.DAT"}
LIVE = [["--cpu", "68030", "--args", "-fast savgam00.dat"],
        ["--cpu", "68060", "--from", "workbench", "--args", "-fast savgam00.dat"],
        ["--cpu", "68030", "--fast", "4", "--kick", "3.0", "--from", "workbench", "--args", "-fast savgam00.dat"]]
os.environ.setdefault("SHOCK_HIDDEN", "1")      # so many windows would be in the way
names = sys.argv[1:] or [*SCRIPTS, "live", "tour"]
failed = []
SAVES = {"grid": GRID_SAVES, "lever": LEVER_SAVES}      # made for these
for n, d in SAVES.items():
    if n in names and not (d / SCRIPTS[n]).exists():
        print(f"{n}: skipped, there is no {d / SCRIPTS[n]}")
        names.remove(n)


def job(what, args):
    r = subprocess.run([sys.executable] + args, cwd=ROOT, capture_output=True, text=True)
    # About 1 run in 100 stops for good, as FS-UAE's shared folder forgets to answer (README, "Tests").
    # It is tried once more, and said, so that a hang of the game itself doesn't go unseen.
    if r.returncode and "exit code None" in r.stdout:
        print(f"{what}: stopped, once more", flush=True)
        r = subprocess.run([sys.executable] + args, cwd=ROOT, capture_output=True, text=True)
    print(f"{what}: {'ok' if r.returncode == 0 else 'FAILED'}", flush=True)
    if r.returncode:
        print(r.stdout + r.stderr)
        failed.append(what)


def machine(cpu):
    for n in names:
        if n in SCRIPTS:
            job(f"{n} on {cpu}", ["tools/play.py", "--on", "host", "--on", cpu, "--save", SCRIPTS[n],
                                  "--timeout", "240"] + (["--logs"] if n in ("sound", "voice", "lever") else [])
                + (["--saves", str(SAVES[n])] if n in SAVES else [])
                + [f"tests/play/{n}.txt"])


def live(i):
    time.sleep(i)
    job("live " + " ".join(LIVE[i]), ["tools/live.py", *LIVE[i], "--timeout", "60", "tests/play/live.txt"])


with ThreadPoolExecutor(3) as pool:
    list(pool.map(machine, ["68030", "68060"]))
    if "live" in names:
        list(pool.map(live, range(len(LIVE))))
    if "tour" in names:
        job("tour of all levels", ["tools/tour.py", "--on", "host", "--on", "68030", "--on", "68060"])
sys.exit(f"{len(failed)} failed" if failed else 0)
