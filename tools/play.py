#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Play the game by a script (see src/game/port/script.c), here or on an emulated Amiga.

  tools/play.py [--on host|68020|68030|68040|68060 ...] [--fast MB] [--speed real|max]
                [--textures 64|128] [--wide] [--save SAVGAM00.DAT]
                [--saves DIRECTORY] [--logs] [--png] script

With more than one --on, their output and pictures have to be the same. Everything the
game writes stays in build/run/play-*.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from amiga_run import run
from libs_test import png
from paths import DATA, LOGS_FROM as CD, ROOT


MUSIC = ROOT / "build/music"               # made by build/host/makemusic; the script needs "music 1"
LOGS = ["CITALOG.RES", "CITBARK.RES"]
MOVIES = ["LOWINTR.RES", "LOWDETH.RES", "LOWEND.RES"]


def data_files():
    for p in sorted(DATA.iterdir()):
        if p.suffix.upper() in (".RES", ".DAT", ".BIN") and not p.name.upper().startswith(("SAVGAM", "CURRSAVE")) \
                and p.name.upper() not in LOGS + MOVIES:
            yield p


def play(where, a):
    script = Path(a.script)
    extras = (LOGS if a.logs else []) + (MOVIES if getattr(a, "movies", False) else [])
    prefs = f"textures {a.textures // 64}\n" if a.textures else ""
    if a.wide:
        prefs += "wide_pixels 1\n"
    saves = {p.name.lower(): p for p in Path(a.saves).glob("SAVGAM*.DAT")}
    args = ["-script", "script.txt"] + ([a.save.lower()] if a.save else [])
    name = getattr(a, "name", None) or \
        f"play-{where}" + (f"-{os.getpid()}" if where == "host" and len(a.on or []) > 1 else "")
    if where == "host":
        out = ROOT / "build/run" / name
        out.mkdir(parents=True, exist_ok=True)
        for old in out.iterdir():
            if old.is_file():
                old.unlink()
        for n in extras:
            (out / n.lower()).symlink_to(CD / n)
        data = DATA
        if extras and a.save == "":         # DATA has saved games, which the menu would find
            data = out / "data"
            data.mkdir(exist_ok=True)
            for p in data_files():
                (data / p.name.lower()).unlink(missing_ok=True)
                (data / p.name.lower()).symlink_to(p)
        for n, p in saves.items():
            (out / n).write_bytes(p.read_bytes())
        for p in MUSIC.glob("*.mus") if getattr(a, "music", False) else []:
            (out / p.name).symlink_to(p)
        (out / "script.txt").write_bytes(script.read_bytes())
        (out / "shock.cfg").write_text(prefs)
        env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")
        r = subprocess.run([ROOT / "build/host/shock", "-data", data] + args, cwd=out, env=env,
                           capture_output=True, text=True, timeout=a.timeout)
        if r.returncode:
            print(r.stderr[:3000])
        return r.returncode, r.stdout, out
    hd = ROOT / "build/run" / name / "hd"
    if hd.exists():                     # what the last game wrote
        for old in hd.iterdir():
            if old.is_file():
                old.unlink()
    for n in LOGS + MOVIES:
        if n not in extras and (hd / "data" / n.lower()).exists():
            (hd / "data" / n.lower()).unlink()
    with tempfile.NamedTemporaryFile("w", suffix=".cfg") as cfg:
        cfg.write(prefs)
        cfg.flush()
        files = {f"data/{p.name.lower()}": p for p in data_files()}
        files.update({f"data/{n.lower()}": CD / n for n in extras})
        files.update(saves)
        if getattr(a, "music", False):
            files.update({f"data/{p.name}": p for p in MUSIC.glob("*.mus")})
        files.update({"script.txt": script, "shock.cfg": cfg.name})
        binary = ROOT / f"build/{'060' if where == '68060' else '020'}/shock.exe"
        extra = ["uae_cpu_speed=" + a.speed] if a.speed else []
        code, text, base = run(binary, args, where, fast=a.fast, timeout=a.timeout, name=name,
                               extra=extra, files=files)
    return code, text, base / "hd"


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--on", action="append", choices=["host", "68020", "68030", "68040", "68060"])
    p.add_argument("--fast", type=int, default=8)
    p.add_argument("--speed", choices=["real", "max"])
    p.add_argument("--textures", type=int, choices=[64, 128])
    p.add_argument("--wide", action="store_true", help="the low-detail view with wide pixels")
    p.add_argument("--save", default="SAVGAM00.DAT", help="'' for none")
    p.add_argument("--saves", default=DATA, help="the directory with the saved games")
    p.add_argument("--logs", action="store_true", help="with the spoken logs")
    p.add_argument("--movies", action="store_true", help="with the cutscenes")
    p.add_argument("--music", action="store_true", help="with the music's files")
    p.add_argument("--png", action="store_true", help="turn the pictures into .png files")
    p.add_argument("--timeout", type=float, default=300)
    p.add_argument("script")
    a = p.parse_args()
    places = a.on or ["host"]
    with ThreadPoolExecutor(2) as pool:
        results = list(pool.map(lambda w: play(w, a), places))
    ok = True
    by_clock = "\nseconds " in Path(a.script).read_text()     # then the number of frames differs
    same = [[l for l in r[1].splitlines() if not l.startswith("time ")
             and not (by_clock and "kept views" in l)] for r in results]
    for where, (code, text, out) in zip(places, results):
        print(f"== {where}: exit code {code}\n{text}", end="")
        ok &= code == 0
        if a.png:
            for raw in out.glob("*.raw"):
                png(raw, raw.with_suffix(".png"))
                print(raw.with_suffix(".png"))
    if len(places) > 1:
        print("the same everywhere" if all(s == same[0] for s in same) else "DIFFERENT")
        ok &= all(s == same[0] for s in same)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
