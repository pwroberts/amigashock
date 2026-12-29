#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Looks for one mistake of GCC 16.2 (m68k) in its assembly: the low half of a 64-bit number lost.

  tools/check_signmask.py build/020 build/060

For a signed 64-bit "/ 2", "/ 4" and so on it needs a mask from the sign, "smi dX, extb.l dX". Sometimes it takes for dX
the register that still holds the low half of the number. So this reports every such mask that is written over a
result nobody has read. Way around it: divide 32-bit numbers.
"""
import re
import sys
from pathlib import Path


def lost(path):
    code = []
    for i, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
        line = line.strip()
        if line and not re.match(r"[\w.$]+:$|\.(stab|loc|align|even|cfi)|#", line):
            code.append((i, line))
        elif re.match(r"L\d+:$", line):
            code.append((i, "label"))
    for k, (i, line) in enumerate(code):
        m = re.match(r"smi (d\d)$", line)
        if not m or k + 1 == len(code) or not re.match(rf"ext(b\.l|\.w) {m[1]}$", code[k + 1][1]):
            continue
        reg = m[1]
        for _, before in reversed(code[max(0, k - 12):k]):
            if before == "label" or re.match(r"j|b(ra|sr|[a-z]{2}) |rts|db", before):
                break
            if not re.search(rf"\b{reg}\b", before):
                continue
            # The low half of a 64-bit sum: its carry was used, the number itself wasn't.
            if re.match(rf"(add|sub)q?\.l [^,]+(,[^,]+\))?,{reg}$|neg\.l {reg}$", before):
                yield i
            break


def main():
    files = bad = 0
    for folder in sys.argv[1:]:
        for path in sorted(Path(folder).rglob("*.s")):
            files += 1
            for line in lost(path):
                bad += 1
                print(f"{path}:{line}: the sign mask is written over the low half")
    print(f"{files} files, {bad} lost numbers")
    return bool(bad or not files)


if __name__ == "__main__":
    sys.exit(main())
