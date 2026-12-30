#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes eight saved games, one for each picture in the README, and a script that takes the pictures from them.

  tools/make_shots.py          build/shots/savgam00.dat to savgam07.dat, by the Mac build, and build/shots/shots.txt
  tools/make_shots.py --on 68030 --on 68060 --on host
                               also takes the pictures there, compares them, and leaves them in build/run/shots-*/

tools/package.py --shots packs both for an Amiga, with an icon that starts it.

The script goes by the frame and not by the clock, so the pictures are the same on every machine. Saved games contain the
levels, so don't publish them. The ninth picture, of the map, is taken from the saved game of Storage.

The game doesn't save in cyberspace, and can't load such a game. Those two stand at a terminal that leads there, and the
script goes on from it.
"""
import argparse
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor

from amiga_run import run
from make_tour import CYBER, FULL, KIT, LEVELS, WINDOW, kit
from paths import DATA, ROOT
from play import data_files

OUT = ROOT / "build/shots"
# level, look or fight, file, name of the saved game, and for how many frames to look or fight before the picture
SHOTS = [
    (2, "look", "science", "Research", 12),
    (2, "fight", "repair-bot", "Research: robots", 40),
    (4, "fight", "cyborgs", "Storage: cyborgs", 40),
    (13, "look", "grove", "Beta grove", 12),
    (11, "fight", "grove-fight", "Grove: tiger", 60),
    (9, "fight", "bridge-fight", "Bridge: cyborgs", 40),
    (14, "look", "cyberspace", "Cyberspace 1", 4),
    (14, "fight", "cyberspace-fight", "Cyberspace 2", 40),
]
# In front of a terminal to map 14, for each of the pictures there: level, tile and heading.
AWAY = "48 12 0"
TERMINALS = {"look": (2, 46, 19, 128), "fight": (6, 32, 45, 0)}


def place(level, what):
    _, _, view, _, (fight, weapon, _) = next(v for v in LEVELS if v[0] == level)
    return "%d %d %d %d" % ((level,) + (view if what == "look" else fight)), KIT[level].split()[0] if what == "look" else weapon


def make():
    """The script that makes the saved games."""
    out = "rate 10\nrun 3\nnew\nsafe 1\nrun 2\n"
    for n, (level, what, _, name, _) in enumerate(SHOTS):
        at, weapon = place(level, what)
        if level in CYBER:
            real = TERMINALS[what]
            out += "go %d %d %d %d\n" % real + kit(real[0]) + kit(level).replace("fresh\n", "") + f"arm {KIT[real[0]].split()[0]}\n"
            level = real[0]
        else:
            out += f"go {at}\n" + kit(level) + f"arm {weapon}\n"
        out += (("arm lantern\n" if "lantern" in KIT[level].split() else "") + WINDOW + ("seen\n" if level == 4 else "")
                + f"run 6\nstore savgam0{n}.dat {name}\n")
    return out + "quit\n"


def shots(folder="Pictures/"):
    """The script that takes the pictures."""
    out = "rate 10\nrun 3\nsafe 1\n"
    for n, (level, what, file, name, frames) in enumerate(SHOTS):
        out += f"title Picture {n + 1} of {len(SHOTS) + 1}| |{name}\nload shots/savgam0{n}.dat\nhints 0\nrun 2\n"
        if level in CYBER:
            at, weapon = place(level, what)
            out += f"go {at}\narm {weapon}\n" + ("run 1\n" + WINDOW if what == "fight" else "")
        else:
            out += FULL if what == "look" else WINDOW
        # In long frames until the messages are gone, which would take a slow Amiga a minute.
        # In cyberspace, somewhere else: the creatures would come and go meanwhile.
        away = level in CYBER and what == "look"
        out += f"go {level} {AWAY}\n" if away else ""
        out += f"rate 50\nrun 34\nrate 10\n" + (f"go {at}\n" if away else "") + f"run {frames}\n" if what == "look" else f"run 4\nfight {frames}\nrun 3\n"
        out += f"picture {folder}{file}.iff\n"
        if level == 4:
            south_west = "".join(f"mouse {at} {b}\nrun {9 if b else 1}\n" for at in ("275 157", "256 146") for b in (0, 1, 0))
            out += (f"down ctrl\npress a\nup ctrl\nrun 5\n{south_west}mouse 275 188 0\nrun 3\npicture {folder}map.iff\n"
                    "down ctrl\npress a\nup ctrl\nrun 4\n")
    return out + "quit\n"


def take(where):
    """Takes the pictures. Returns their checksums as the game told them."""
    names = {f"shots/{q.name}": q for q in [*OUT.glob("savgam0?.dat"), OUT / "shots.txt"]}
    names["shock.cfg"] = OUT / "no-fps.cfg"
    names["Pictures/none"] = OUT / "no-fps.cfg"                   # so that the drawer is there
    args = ["-script", "shots/shots.txt"]
    if where == "host":
        there = ROOT / "build/run/shots-host/hd"
        shutil.rmtree(there, ignore_errors=True)
        for name, q in names.items():
            (there / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(q, there / name)
        r = subprocess.run([ROOT / "build/host/shock", "-data", DATA] + args, cwd=there, capture_output=True, text=True, timeout=200)
        code, text = r.returncode, r.stdout
    else:
        names.update({f"data/{q.name.lower()}": q for q in data_files()})
        code, text, base = run(ROOT / f"build/{'060' if where == '68060' else '020'}/shock.exe", args, where, name=f"shots-{where}",
                               timeout=500, files=names)
        there = base / "hd"
    print(f"{where}: exit code {code}, {len(list((there / 'Pictures').glob('*.iff')))} pictures in {there / 'Pictures'}")
    return code == 0, [l for l in text.splitlines() if not l.startswith("time ")]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--on", action="append", default=[], choices=["host", "68030", "68060"])
    a = p.parse_args()
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    (OUT / "make.txt").write_text(make())
    (OUT / "no-fps.cfg").write_text("fps 0\n")
    r = subprocess.run([ROOT / "build/host/shock", "-data", DATA, "-script", "make.txt"], cwd=OUT, capture_output=True, text=True,
                       timeout=120)
    (OUT / "shots.txt").write_text(shots())
    if r.returncode or len(list(OUT.glob("savgam0?.dat"))) != len(SHOTS):
        print(r.stdout + r.stderr[-1500:])
        return 1
    with ThreadPoolExecutor(3) as pool:
        results = list(pool.map(take, a.on))
    if results:
        same = all(q[1] == results[0][1] for q in results)
        print("\n".join(results[0][1]))
        print("the same everywhere" if same else "DIFFERENT")
        return not (same and all(q[0] for q in results))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
