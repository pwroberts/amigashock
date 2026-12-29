#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Play the test version on the Mac at random, to find crashes. It is built with
AddressSanitizer, which reports bad memory accesses.

  tools/monkey.py [--first SEED] [--count N] [--frames N]

Each seed is one game: a saved game and some random input. The scripts, the output and
the game's files are in build/run/monkey-SEED; tools/play.py plays a script again.
"""
import argparse
import os
import random
import re
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor

from make_tour import THINGS, kit
from paths import DATA, ROOT

MOVES = ["upkey"] * 6 + ["left", "right"] * 3 + ["downkey", "a", "d", "s", "w", "x", "z", "c", "q", "e",
                                                   "r", "v", "space", "j"]
KEYS = list("0123456789tgbfhklymniopu") + ["tab", "enter", "backspace", "esc", "space", "f1", "f2", "f3", "f4",
                                           "f5", "f6", "f7", "f8", "f9", "f10", "?", "pgup", "pgdn", "del", "[", "]"]


ITEMS = [v for v in THINGS.values() if v >= 0x30000]

def script(r, frames):
    out = ["rate " + str(r.choice([5, 10, 20, 40]))]
    out += ["keep 2"]          # a kept view is compared with a new one
    if r.random() < 0.5:       # with nearly everything one can have
        out += ["run 3"] + kit(8).split("\n")[:-1] + ["art", f"meet {r.randint(0, 13)} {r.randint(0, 40)}"]    # a level loads their pictures
    n = 0
    while n < frames:
        what = r.random()
        if r.random() < 0.05:    # what a level has, wherever that is: panels, levers, traps
            out += [f"{r.choice(['any', 'any', 'trap'])} {r.randint(0, 999)}", "run 4"]
            n += 4
        if r.random() < 0.05:    # an item: a grenade is then thrown, by a click into the view
            what = r.choice(ITEMS)
            out += [f"apply {what:x}", "run 1"]
            x, y = r.randint(90, 230), r.randint(30, 110)
            for b in (0, r.choice([1, 2]), 0):
                out += [f"mouse {x} {y} {b}", "run 2"]
            n += 7
        if r.random() < 0.01:    # a minigame, chosen from the menu, and clicks in it
            out += ["games", "run 2"]
            g = r.choice([0, 1, 2, 3, 4, 5, 7])
            for x, y in [(20 + 36 * (g % 2), 156 + g // 2 * 8)] + [(r.randint(10, 85), r.randint(138, 198)) for _ in range(40)]:
                b = r.choice([1, 1, 2])
                out += [f"mouse {x} {y} 0", "run 1", f"mouse {x} {y} {b}", "run 1", f"mouse {x} {y} 0", f"run {r.choice([1, 1, 2, 12])}"]
            n += 150
        if what < 0.35:
            k = r.choice(MOVES)
            shift = r.random() < 0.3
            t = r.randint(2, 40)
            out += ["down shift"] * shift + [f"down {k}", f"run {t}", f"up {k}"] + ["up shift"] * shift
            n += t
        elif what < 0.75:
            x, y, b = r.randint(0, 319), r.randint(0, 199), r.choice([1, 1, 1, 2])
            if r.random() < 0.6:
                x, y = r.randint(30, 290), r.randint(30, 130)
            out += [f"mouse {x} {y} 0", "run 1"]
            for _ in range(r.choice([1, 2, 2])):
                out += [f"mouse {x} {y} {b}", "run 1", f"mouse {x} {y} 0", "run 1"]
            if r.random() < 0.2:
                x, y = r.randint(0, 319), r.randint(0, 199)
                out += [f"mouse {x} {y} {b}", "run 2", f"mouse {x} {y} 0"]
            n += 6
        else:
            mod = r.choice([None, None, None, "shift", "alt", "ctrl"])
            k = r.choice(KEYS)
            if r.random() < 0.1:
                mod, k = "ctrl", "a"       # the map over the whole screen
            if mod == "alt" and k in ("x",):
                continue
            out += [f"down {mod}"] * bool(mod) + [f"press {k}"] + [f"up {mod}"] * bool(mod)
            t = r.randint(1, 4)
            out.append(f"run {t}")
            n += t
    return "\n".join(out + ["shot end", "where", "quit", ""])


def play(seed, frames):
    r = random.Random(seed)
    out = ROOT / f"build/run/monkey-{seed}"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    for p in DATA.glob("SAVGAM*.DAT"):
        shutil.copyfile(p, out / p.name.lower())
    (out / "shock.cfg").write_text(f"wide_pixels {seed % 2}\nplain_distance {seed % 7 * 2}\ndraw_distance {seed // 2 % 5 * 3}\n")
    save = r.choice([None] + list(range(8)) * 2)
    text = script(r, frames)
    if save is not None and r.random() < 0.6:
        lines = text.split("\n")
        for _ in range(r.randint(1, 4)):         # among the creatures of any level
            lines.insert(r.randint(2, len(lines) - 5), f"meet {r.randint(0, 15)} {r.randint(0, 40)}")
        text = "\n".join(lines)
    if save is None:
        text = ("run 5\npress downkey\nrun 2\npress enter\nrun 3\npress a\nrun 2\n"
                + "press downkey\nrun 2\n" * 4 + "press enter\nrun 5\npress space\nrun 3\n" + text)
    (out / "script.txt").write_text(text)
    args = ["-script", "script.txt"] + ([] if save is None else [f"savgam0{save}.dat"])
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0:handle_abort=1", SHOCK_ABORT="1")
    if seed % 3 == 0:
        env["SHOCK_SPRITE"] = "1"      # the view goes straight to the screen, as on an Amiga
    env["SHOCK_MEMORY"] = r.choice(["8192", "3000", "1500"])
    p = subprocess.run(["perl", "-e", "alarm 60; exec @ARGV", ROOT / "build/host/shock", "-data", DATA] + args,
                       cwd=out, env=env, capture_output=True, text=True, errors="replace")
    (out / "output.txt").write_text(p.stdout + p.stderr)
    if "KEPT VIEW IS WRONG" in p.stdout:
        return seed, "a kept view is not what would be drawn"
    if p.returncode == 0 and ("shot end" in p.stdout or "GAME DONE" in p.stdout):   # winning ends the game, after the credits
        return seed, None
    where = re.findall(r"#\d+ 0x\w+ in (\S+) (\S+:\d+)", p.stderr)[:4] or \
        [l.split()[3] for l in p.stderr.splitlines() if re.match(r"\d+ +shock ", l)][1:5]
    kind = re.search(r"AddressSanitizer: (\S+)", p.stderr)
    return seed, f"{p.returncode} {kind[1] if kind else ''} " + " < ".join(
        w if isinstance(w, str) else f"{w[0]} {w[1].split('/')[-1]}" for w in where)


if __name__ == "__main__":
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--first", type=int, default=1)
    a.add_argument("--count", type=int, default=16)
    a.add_argument("--frames", type=int, default=1500)
    a = a.parse_args()
    found = {}
    with ThreadPoolExecutor(6) as pool:
        for seed, bad in pool.map(lambda s: play(s, a.frames), range(a.first, a.first + a.count)):
            if bad:
                found.setdefault(bad, []).append(seed)
    for bad, seeds in found.items():
        print(seeds, bad)
    print(f"{sum(map(len, found.values()))} of {a.count} failed")
    raise SystemExit(bool(found))
