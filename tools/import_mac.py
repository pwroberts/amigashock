#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Convert the Mac source of the core libraries to a form that builds here.

Usage: import_mac.py destination

This made the first version of src/, which has been edited by hand since. To see
those edits, import again somewhere else and compare:

    python3 tools/import_mac.py build/mac && diff -ru build/mac src

Only mechanical changes are made: line ends, UTF-8, lower-case file names, and the
PowerPC test. The Mac source has a C branch for the PowerPC and a 68k assembly
branch; PORTABLE_C selects the C one.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent / "ShockMac"
MAC = ROOT / "Libraries"
LIBS = ["FIX", "LG", "DSTRUCT", "RES", "RND", "2D", "3D", "FIXPP", "EDMS", "H"]
SKIP = re.compile(r"\(orig\)|Proj$|\.(s|asm|inc)$|test\.c$|initmac2d|old edms|div64", re.I)
EXT = {".cc": ".cpp"}

# The whole game, apart from what draws to the Mac's own screen with PowerPC code.
NOGAME = """frutils hflip""".split()
# Libraries that only the game needs.
GAMELIBS = {"UI": "ch", "INPUT": "ch", "PALETTE": "ch", "SND": "ch", "VOX": "ch"}


def convert(path, out):
    text = path.read_bytes().decode("mac_roman").replace("\r\n", "\n").replace("\r", "\n")
    text = re.sub(r"defined ?\(powerc\) *\|\| *defined ?\(__powerc\)", "defined(PORTABLE_C)", text)
    text = re.sub(r'(#\s*include\s*[<"])([^>"]+)', lambda m: m[1] + m[2].lower(), text)
    text = text.replace('"\\p', '"')        # Pascal strings
    # Token pasting next to an operator, which only the Mac compiler accepted.
    text = re.sub(r"(?<=[^\w\s/#])##(?=\w)|(?<=\w)##(?=[^\w\s#])", "", text)
    out = out.with_suffix(EXT.get(out.suffix, out.suffix))
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text)


dest = Path(sys.argv[1])
for lib in LIBS:
    top = MAC / lib if lib == "H" else MAC / lib / "Source"
    for path in sorted(top.rglob("*")):
        rel = path.relative_to(top)
        if not path.is_file() or any(p.startswith(".") for p in rel.parts) or SKIP.search(path.name):
            continue
        convert(path, dest / lib.lower() / str(rel).lower().replace("flat 8", "flat8"))

for path in sorted((ROOT / "Game Src").rglob("*")):
    name = path.name.lower()
    if not path.is_file() or name.startswith("."):
        continue
    if name.endswith(".h"):
        convert(path, dest / "game/h" / name)
    elif name.endswith(".c") and name[:-2] not in NOGAME:
        convert(path, dest / "game" / name)
for lib, kinds in GAMELIBS.items():
    for path in sorted((MAC / lib / "Source").rglob("*")):
        name = path.name.lower()
        if path.is_file() and not name.startswith(".") and name[-2:-1] == "." and name[-1] in kinds:
            convert(path, dest / "gamelib" / lib.lower() / name)
