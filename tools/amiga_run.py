#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run one Amiga program in FS-UAE, unattended, and return its output and exit code.

  tools/amiga_run.py [--cpu 68030] [--kick 3.1] [--fast 8] program [args...]

Boots from a folder on the Mac, runs SetPatch from the Workbench disk (without it
Kickstart 3.x leaves AGA switched off), starts the program from a Shell, waits for it to end and closes the emulator. The program's folder is
PROGDIR:, kept in build/run/<name>, so files it writes can be read afterwards.
"""
import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

from paths import FSUAE, KICK, ROOT, WORKBENCH

CPUS = {"68020": "68EC020", "68030": "68EC030", "68040": "68EC040", "68060": "68EC060"}


def run(program, args=(), cpu="68030", kick="3.1", fast=8, stack=65536,
        timeout=120, name=None, extra=(), files=None, setup="", volume="System"):
    """Returns (exit code or None on timeout, output text, run folder).

    files: extra files for the program's folder, {name there: path on the Mac}.
    setup: commands to do before the program.
    volume: name of the folder's volume, for when another drive has a System: too."""
    program = Path(program)
    name = name or f"{program.stem}-{cpu}-{kick}"
    base = ROOT / "build" / "run" / name
    hd = base / "hd"
    (hd / "S").mkdir(parents=True, exist_ok=True)
    out, rc = hd / "stdout.txt", hd / "rc.txt"
    for old in (out, rc):
        old.unlink(missing_ok=True)
    shutil.copy(program, hd / "program")
    for dest, src in (files or {}).items():
        (hd / dest).parent.mkdir(parents=True, exist_ok=True)
        if not (hd / dest).exists() or (hd / dest).read_bytes() != Path(src).read_bytes():
            shutil.copyfile(src, hd / dest)
    (hd / "S" / "Startup-Sequence").write_text(
        f"FailAt 2000000000\nDF0:C/SetPatch QUIET\n{setup}Stack {stack}\n"
        f"{volume}:program >{volume}:stdout.txt {' '.join(args)}\n"
        f"Echo >{volume}:rc.txt $RC\n", encoding="latin-1")

    options = {
        "base_dir": base / "fsuae",
        "amiga_model": "A1200",
        "kickstart_file": KICK[kick],
        "cpu": CPUS[cpu],
        "fast_memory": fast * 1024,
        "floppy_drive_count": 1,
        "floppy_drive_0": WORKBENCH[kick],
        "floppy_drive_speed": 0,  # as fast as possible
        "writable_floppy_images": 0,
        "hard_drive_0": hd,
        "hard_drive_0_label": volume,
        "hard_drive_0_priority": 6,  # boot from it, not from the floppy
        "automatic_input_grab": 0,
        "fullscreen": 0,
        "volume": 0,
        # Trap on instructions a real 68060 lacks, instead of quietly running them.
        "uae_cpu_no_unimplemented": "true",
        # for many runs in a row: SHOCK_HIDDEN=1 shows no window at all
        **({"window_hidden": 1} if os.environ.get("SHOCK_HIDDEN") else {}),
        **dict(e.split("=", 1) for e in extra),
    }
    (base / "fsuae").mkdir(exist_ok=True)
    with open(base / "emulator.log", "w") as log:
        proc = subprocess.Popen(
            [FSUAE, "-ApplePersistenceIgnoreState", "YES"] + [f"--{k}={v}" for k, v in options.items()],
            stdout=log, stderr=subprocess.STDOUT, cwd=base,
            env=dict(os.environ, SDL_MAC_BACKGROUND_APP="1"))   # opens behind, never takes the focus
        code = None
        try:
            end = time.time() + timeout
            while time.time() < end and proc.poll() is None:
                text = rc.read_text(encoding="latin-1") if rc.exists() else ""
                if text.endswith("\n"):
                    code = int(text)
                    break
                time.sleep(0.25)
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
    text = out.read_text(encoding="latin-1") if out.exists() else ""
    return code, text, base


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--cpu", choices=CPUS, default="68030")
    p.add_argument("--kick", choices=KICK, default="3.1")
    p.add_argument("--fast", type=int, default=8, help="fast RAM in MB (0, 1, 2, 4 or 8)")
    p.add_argument("--stack", type=int, default=65536)
    p.add_argument("--timeout", type=float, default=120, help="seconds")
    p.add_argument("--option", action="append", default=[], metavar="NAME=VALUE",
                   help="extra FS-UAE option")
    p.add_argument("program")
    p.add_argument("args", nargs=argparse.REMAINDER)
    a = p.parse_args()
    code, text, base = run(a.program, a.args, a.cpu, a.kick, a.fast, a.stack,
                           a.timeout, extra=a.option)
    print(text, end="")
    if code is None:
        sys.exit(f"no exit code: the program crashed, hung or never started; "
                 f"see {base}/emulator.log")
    sys.exit(code)
