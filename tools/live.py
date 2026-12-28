#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Play the game on an emulated Amiga with a keyboard and mouse that go through its
operating system (tests/typer), in real time, started from a Shell or as from an icon.

  tools/live.py [--from shell|workbench|workbench+] [--cpu 68030] [--kick 3.1] [--fast 8] [--logs]
                [--args "savgam00.dat"] script

The pictures end up in build/run/live-*/hd, also as .png.
"""
import argparse
import sys

from amiga_run import run
from libs_test import png
from paths import DATA, LOGS_FROM as CD, ROOT
from play import LOGS, data_files

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument("--from", dest="how", choices=["shell", "workbench", "workbench+"], default="shell")
p.add_argument("--cpu", default="68030")
p.add_argument("--kick", default="3.1")
p.add_argument("--fast", type=int, default=8)
p.add_argument("--logs", action="store_true")
p.add_argument("--without", default="", help="a data file to leave out")
p.add_argument("--args", default="")
p.add_argument("--timeout", type=float, default=110)
p.add_argument("--option", action="append", default=[])
p.add_argument("script")
a = p.parse_args()
name = f"live-{a.how}-{a.cpu}-{a.kick}-{a.fast}"
hd = ROOT / "build/run" / name / "hd"
for old in list(hd.glob("*")) + list(hd.glob("data/*")):
    if old.is_file() and (old.parent == hd or old.name.upper() in LOGS or old.name == a.without):
        old.unlink()
files = {f"data/{p.name.lower()}": p for p in data_files() if p.name.lower() != a.without}
files.update({p.name.lower(): p for p in DATA.glob("SAVGAM*.DAT")})
if a.logs:
    files.update({f"data/{n.lower()}": CD / n for n in LOGS})
files["play.txt"] = a.script
build = ROOT / "build" / ("060" if a.cpu == "68060" else "020")
files["shock"] = build / "shock.exe"
code, text, base = run(build / "typer.exe", [a.how, "play.txt", "shock"] + a.args.split(), a.cpu, a.kick,
                       a.fast, timeout=a.timeout, name=name, files=files, extra=a.option)
print(f"exit code {code}\n{text}", end="")
if (hd / "program.txt").exists():
    print("the game said:", (hd / "program.txt").read_text(encoding="latin-1"))
for raw in sorted(hd.glob("*.raw")):
    png(raw, raw.with_suffix(".png"))
    print(raw.with_suffix(".png"))
sys.exit(code != 0)
