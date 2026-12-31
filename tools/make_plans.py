#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes src/makemusic/plans.h: what MakeMusic found out about the game's music, so that an Amiga needn't.

  tools/make_plans.py [DIRECTORY with the game's music, else build/music]

It has numbers about the files, and nothing that is in them: how loud, slow and long the instruments are, how much the
samples of a theme have to be cut down to fit, which drum sample stands in for which, and which samples can be made in a quicker way. Without the files it is of no use,
and MakeMusic works without it too, slowly. To be run again whenever src/makemusic/convert.c decides something differently.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "src/makemusic/plans.h"
music = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build/music"

if not OUT.exists():
    raise SystemExit(f"{OUT} has to be there to build the program that makes it")
subprocess.run(["make", "-s", "build/host/makemusic"], cwd=ROOT, check=True)
with tempfile.TemporaryDirectory() as d:
    for p in music.iterdir():
        if p.suffix.upper() in (".XMI", ".BIN", ".OPL"):
            (Path(d) / p.name).write_bytes(p.read_bytes())
    text = subprocess.run([ROOT / "build/host/makemusic", "-f", "-p", d], check=True, capture_output=True, text=True).stdout
check, plans, ways, instruments, drums = None, [], [], {}, {}
for line in text.splitlines():
    what, *n = line.split() or [""]
    if what == "instruments":
        check = int(n[0].rstrip("."))
    elif what == "plan":
        plans.append([int(x) for x in n])
    elif what == "ways":
        ways.append(n[0])
    elif what == "instrument":
        instruments[int(n[0])] = (int(n[1]), int(n[2].rstrip(".")))
    elif what == "drum":
        drums[int(n[0])] = int(n[1].rstrip("."))


def rows(items, each):
    return "".join("   " + " ".join(items[i:i + each]) + "\n" for i in range(0, len(items), each))


out = "/* SPDX-License-Identifier: GPL-3.0-or-later */\n/* Written by tools/make_plans.py, which says what it is for. */\n#ifndef PLANS_H\n#define PLANS_H\n\n"
out += f"#define MEASURED_CHECK {check}u\n\n/* loud: in 1/16 dB. rise: tenths of a second until it is loud. */\n"
out += "static const struct { unsigned char prog; short loud; unsigned char rise; } measured[] = {\n"
out += rows([f"{{ {p}, {a}, {b} }}," for p, (a, b) in sorted(instruments.items())], 7) + "};\n\n"
out += "/* ring: ticks until it can't be heard. */\nstatic const struct { unsigned char drum; short ring; } measured_drums[] = {\n"
out += rows([f"{{ {d}, {r} }}," for d, r in sorted(drums.items())], 10) + "};\n\n"
for i, (c, steps, *use) in enumerate(plans):
    out += f"static const short use_{i}[] = {{\n" + rows([f"{u}," for u in use] or ["-1,"], 24) + "};\n"
out += "\n/* steps: how often less() was needed. use: for each hit of the drums the one whose sample it gets.\n   key_way: how to make each of the other samples, see ways[]. */\n"
out += "static const struct plan { unsigned check; short steps, kits; const short *use; short keys; const char *key_way; } plans[] = {\n"
out += "".join(f"   {{ {c}u, {steps}, {len(use)}, use_{i}, {len(ways[i])},\n     \"{ways[i]}\" }},\n" for i, (c, steps, *use) in enumerate(plans)) + "};\n\n#endif\n"
OUT.write_text(out)
print(f"{OUT}: {len(plans)} tunes, {len(instruments)} instruments, {len(drums)} drums, {len(out)} bytes")
