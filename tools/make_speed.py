#!/usr/bin/env python3
"""Writes the scripts of SpeedTest: package/speed.txt and package/turning.txt start from saved games, so only the archive with
the game's data can have them. package/public/ has the same tests at the same places in a new game: nothing in them is the
game's."""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "package"
GAMES = {"00": "Saved game 0, level 1", "02": "Saved game 2, level 1", "03": "Saved game 3, level 1, elevator lobby",
         "04": "Saved game 4, level 2", "06": "Saved game 6, level 4"}
# Where those are, as for "go" (src/game/port/tour.c): level, x, y, heading.
PLACES = {"00": ("Level 1, a corridor", (1, 17, 18, 14)), "02": ("Level 1, further north", (1, 19, 31, 67)),
          "03": ("Level 1, elevator lobby", (1, 15, 35, 254)), "04": ("Level 2", (2, 12, 31, 51)), "06": ("Level 4", (4, 16, 47, 123))}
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


def test(n, count, view, title, game, public, after=()):
    where = PLACES[game][0] if public else GAMES[game]
    begin = ["go %d %d %d %d" % PLACES[game][1]] if public else [f"load timing/savgam{game}.dat"]
    if public and n in (1, count):
        begin = ["new", "safe 1", "run 2"] + begin
    lines = [f"title Test {n} of {count}| |{view.capitalize()}|{title}| |{where}", *begin,
             "run 1",           # after the first load, a key before the first frame gets lost
             "down ctrl", f"press {KEY[view]}", "up ctrl", *(["detail 3"] if public else []), *after, "run 5"]
    return "\n".join(lines) + "\n"


def write(out, public):
    count = sum(len(r[5]) for r in ROUNDS) + 1
    n = 0
    text = ("# Written by tools/make_speed.py. Turns around in several places, in several ways. Each has its name on\n"
            "# the screen while it loads.\ntextures 128\nwide 0\nplain 0\nfar 0\n")
    for view, name, title, before, after, games, what in ROUNDS:
        text += f"say -- {view}: {name}\n" + "".join(b + "\n" for b in before)
        for g in games:
            n += 1
            text += test(n, count, view, title, g, public, after) + (f"say {PLACES[g][0]}\n" if public else f"say savgam{g}\n") + what
    out.mkdir(exist_ok=True)
    (out / "speed.txt").write_text(text + "wide 0\nplain 0\nfar 0\nquit\n")
    (out / "turning.txt").write_text(
        "# Written by tools/make_speed.py. Where the time goes while turning.\ntextures 128\n"
        + test(count, count, "window", "Where the time goes", "03", public)
        + "down right\nrun 5\nprofile start\ntime\nrun 60\ntime\nprofile turning\ncheck 1\nrun 4\ncheck 0\nquit\n")


write(OUT, False)
write(OUT / "public", True)
