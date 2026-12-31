#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fail if a program contains integer instructions that a 68060 traps on.

Usage: check060.py objdump program

Looks for 64-bit multiply and divide, movep, cas2, chk2 and cmp2. For what GCC compiled
it reads GCC's assembly, which has to be next to each object file: GCC puts tables and
strings among the code, and in a disassembly those can look like any instruction. The
rest, libraries and our own assembly, is disassembled. program.map says which is which.
"""
import re
import subprocess
import sys
from pathlib import Path

# GCC writes the 64-bit forms with a register pair, "muls.l d1,d2:d0", and objdump with
# two registers, "mulsl d1,d2,d0". "divsl.l" is the 32-bit divide with a remainder,
# which the 68060 has.
BAD_ASM = re.compile(r"^\s*((mul|div)[su]\.l\s[^|]*%?d[0-7]:%?d[0-7]|(movep|cas2|chk2|cmp2)\b)")
BAD = re.compile(r"\t((mul|div)[su]l [^\t]*,d[0-7],d[0-7]\b|(movep|cas2|chk2|cmp2)[bwl] )")

ROOT = Path(__file__).resolve().parents[1]
objdump, program = sys.argv[1:3]
build = "/".join(Path(program).resolve().parts[-3:-1])       # as the map has it, "build/060"
bad, ours, sources = [], [], set()

# " .text  0x000000d8  0x20 build/060/smoke/body.cpp.o", or "...libcore.a(fix.o)".
found = re.findall(r"^ \.text\S*\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S.*)$", Path(program + ".map").read_text(), re.M)
# The tables for C++ exceptions and of what to call at the start and the end are among the code as well, and aren't code.
tables = [range(int(a, 16), int(a, 16) + int(n, 16)) for a, n in
          re.findall(r"^ \.(?:eh_frame|list_\w+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) \S", Path(program + ".map").read_text(), re.M)]
for start, size, name in found:
    if not name.startswith(build) or name.endswith(".s.o"):
        continue
    ours.append(range(int(start, 16), int(start, 16) + int(size, 16)))
    member = re.fullmatch(r"\S+\.a\((.+)\.o\)", name)
    # An archive doesn't say which folder its files are from: check all with the name.
    files = list((ROOT / build / "libs").rglob(member[1] + ".s")) if member else [ROOT / (name[:-2] + ".s")]
    if not files or not all(f.exists() for f in files):
        sys.exit(f"{program}: no assembly for {name}")
    sources.update(files)
if not ours:
    sys.exit(f"{program}: nothing of ours in the map, check is not valid")
for path in sorted(sources):
    bad += [f"{path.relative_to(ROOT)}:{n}: {l.strip()}" for n, l in enumerate(path.read_text(errors="replace").splitlines(), 1)
            if BAD_ASM.match(l)]

# Without a CPU, objdump assumes a 68000 and shows these instructions as data.
text = subprocess.run([objdump, "-d", "-m", "m68k:68040", program], check=True,
                      capture_output=True, text=True).stdout
lines = [l for l in text.splitlines() if "\t" in l]
if len(lines) < 100:
    sys.exit(f"{program}: no code disassembled, check is not valid")
for line in lines:
    if BAD.search(line) and not any(int(line.split(":")[0], 16) in r for r in ours + tables):
        bad.append(line)

if bad:
    print("\n".join(bad[:20]))
    sys.exit(f"{program}: {len(bad)} instructions that trap on a 68060")
print(f"{program}: {len(sources)} compiled files and the libraries, nothing that traps on a 68060")
