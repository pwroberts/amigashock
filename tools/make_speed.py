#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes package/speed.txt and package/turning.txt, the scripts of SpeedTest."""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "package"
GAMES = {"00": "Saved game 0, level 1", "02": "Saved game 2, level 1", "03": "Saved game 3, level 1, elevator lobby",
         "04": "Saved game 4, level 2", "06": "Saved game 6, level 4"}
ALL, SOME = ["00", "02", "03", "04", "06"], ["00", "02", "03"]
KEY = {"full screen": "f", "window": "d"}           # with Ctrl
TURN = "down right\nrun 5\ntime\nrun 20\ntime\nup right\nrun 2\n"
STILL = "run 5\ntime\nrun 20\ntime\n"

# view, name, title, settings before loading, settings after it, saved games, what is timed
ROUNDS = [      # the first is as it was in every version, to compare with
    ("full screen", "normal", "Normal", [], [], ALL, TURN),
    ("window", "normal", "Normal", [], [], ALL, TURN),
    ("window", "standing still", "Standing still", [], [], ALL, STILL),
    ("window", "wide pixels", "Wide pixels", ["wide 1"], [], SOME, TURN),
    ("window", "wide pixels, least detail", "Wide pixels, least detail|(floors and ceilings warp)", [], ["detail 0"], SOME, TURN),
    ("window", "plain walls from 6 tiles", "Plain walls from 6 tiles", ["wide 0", "plain 6"], [], SOME, TURN),
    ("window", "draw distance 6 tiles", "Draw distance 6 tiles", ["plain 0", "far 6"], [], SOME, TURN),
    ("window", "plain walls from 4 tiles, draw distance 6 tiles", "Plain walls from 4 tiles,|draw distance 6 tiles",
     ["plain 4", "far 6"], [], SOME, TURN),
]


def test(n, count, view, title, game, after=()):
    lines = [f"title Test {n} of {count}| |{view.capitalize()}|{title}| |{GAMES[game]}", f"load timing/savgam{game}.dat",
             "run 1",           # after the first load, a key before the first frame gets lost
             "down ctrl", f"press {KEY[view]}", "up ctrl", *after, "run 5"]
    return "\n".join(lines) + "\n"


count = sum(len(r[5]) for r in ROUNDS) + 1
n = 0
out = ("# Written by tools/make_speed.py. Turns around in several places, in several ways. Each has its name on\n"
       "# the screen while it loads.\ntextures 128\nwide 0\nplain 0\nfar 0\n")
for view, name, title, before, after, games, what in ROUNDS:
    out += f"say -- {view}: {name}\n" + "".join(b + "\n" for b in before)
    for g in games:
        n += 1
        out += test(n, count, view, title, g, after) + f"say savgam{g}\n" + what
(OUT / "speed.txt").write_text(out + "wide 0\nplain 0\nfar 0\nquit\n")

(OUT / "turning.txt").write_text(
    "# Written by tools/make_speed.py. Where the time goes while turning.\ntextures 128\n"
    + test(count, count, "window", "Where the time goes", "03")
    + "down right\nrun 5\nprofile start\ntime\nrun 60\ntime\nprofile turning\ncheck 1\nrun 4\ncheck 0\nquit\n")
