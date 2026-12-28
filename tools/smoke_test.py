#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run both smoke-test builds on several emulated Amigas at the same time."""
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

from amiga_run import run
from paths import ROOT

CONFIGS = [  # build, CPU, Kickstart, fast RAM in MB, should it pass?
    ("020", "68020", "3.0", 4, True),
    ("020", "68030", "3.0", 8, True),
    ("020", "68030", "3.1", 8, True),
    ("020", "68040", "3.1", 8, True),
    ("060", "68060", "3.0", 8, True),
    ("060", "68060", "3.1", 8, True),
    ("020", "68060", "3.1", 8, False),  # must crash: shows that traps are caught
]


def one(cfg):
    build, cpu, kick, fast, want = cfg
    code, text, base = run(ROOT / f"build/{build}/smoke.exe", cpu=cpu, kick=kick,
                           fast=fast, name=f"smoke{build}-{cpu}-{kick}",
                           timeout=60 if want else 30)
    passed = code == 0 and "SMOKE TEST PASSED" in text
    good = passed if want else code is None
    label = f"build {build} on {cpu}, Kickstart {kick}, {fast} MB fast"
    result = "passed" if passed else "crashed" if code is None else "failed"
    print(f"{'ok ' if good else 'BAD'} {label}: {result}{'' if want else ' (expected)'}", flush=True)
    if not good:
        print(text or f"no output, see {base}/emulator.log", flush=True)
    return good


# The checker must reject the 020 build, or its verdict on the 060 build means nothing.
objdump = ROOT / "toolchain/m68k-amigaos-gcc-16.2/bin/m68k-amigaos-objdump"
r = subprocess.run([sys.executable, ROOT / "tools/check060.py", objdump, ROOT / "build/020/smoke.exe"],
                   capture_output=True, text=True)
caught = r.returncode != 0 and "mulsl" in r.stdout
print("ok  check060.py catches the 020 build" if caught else "BAD check060.py missed the 020 build")
with ThreadPoolExecutor(4) as pool:
    results = list(pool.map(one, CONFIGS))
sys.exit(0 if caught and all(results) else 1)
