#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Finds places for the scenes of the tour (tools/make_tour.py) in the game's own maps, and tries them on the Mac.

  tools/tour_scout.py [LEVEL ...]

Needs build/host/shock. For each level it writes build/run/scout-LEVEL with the candidates, what became of them and
sheets of pictures: views.png, walks.png, fights.png. Which of them the tour uses is chosen by looking at those.
"""
import math
import os
import re
import shutil
import subprocess
import sys
from collections import deque
from concurrent.futures import ThreadPoolExecutor

from paths import DATA, ROOT

SHOCK = ROOT / "build/host/shock"
STEPS = [(0, 1), (1, 0), (0, -1), (-1, 0)]            # north, east, south, west: heading 0, 64, 128, 192
SLOPES = {6: 0, 7: 1, 8: 2, 9: 3}                      # that side is higher
PER_LEVEL = 12


def shock(out, script, seconds=60):
    out.mkdir(parents=True, exist_ok=True)
    (out / "script.txt").write_text(script)
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")
    p = subprocess.run(["perl", "-e", f"alarm {seconds}; exec @ARGV", SHOCK, "-data", DATA, "-script", "script.txt"],
                       cwd=out, env=env, capture_output=True, text=True, errors="replace")
    (out / "output.txt").write_text(p.stdout + p.stderr)
    return p.returncode, p.stdout


class Level:
    def __init__(self, n):
        self.n = n
        self.tiles, self.objs = {}, []
        _, text = shock(ROOT / f"build/run/scout-{n}", f"rate 10\nrun 3\nnew\nrun 3\nlevel {n} 16384 16384 16384\nsurvey\nquit\n")
        for line in text.splitlines():
            w = line.split()
            if w[:1] == ["tile"]:
                kind, floor, ceiling, slope, mirror = map(int, w[3:])
                if kind in SLOPES and mirror == 3:          # only the ceiling slopes, down to there
                    kind, ceiling = 1, ceiling - slope
                self.tiles[int(w[1]), int(w[2])] = (kind, floor, ceiling, slope)
            elif w[:1] == ["obj"]:
                self.objs.append((int(w[1]), int(w[2], 16), int(w[3]) >> 8, int(w[4]) >> 8, " ".join(w[8:])))
            elif w[:1] == ["survey"]:
                self.cyber = w[4] == "1"
        self.blocked = {(x, y) for _, kind, x, y, _ in self.objs if kind >> 16 in (7, 10, 14)}
        self.critters = [(i, kind, x, y, name) for i, kind, x, y, name in self.objs
                         if kind >> 16 == 14 and kind != 0xe0006 and (x, y) in self.tiles]

    def edge(self, at, side):
        kind, floor, _, slope = self.tiles[at]
        if kind in SLOPES:
            up = SLOPES[kind]
            return floor + slope if side == up else floor if side == (up + 2) % 4 else None
        return floor if kind == 1 else None

    def passes(self, a, side):
        b = a[0] + STEPS[side][0], a[1] + STEPS[side][1]
        if b not in self.tiles or a not in self.tiles:
            return False
        if self.cyber:
            lo, hi = max(self.tiles[a][1], self.tiles[b][1]), min(self.tiles[a][2], self.tiles[b][2])
            return hi - lo >= 6 and self.tiles[a][0] == self.tiles[b][0] == 1
        ha, hb = self.edge(a, side), self.edge(b, (side + 2) % 4)
        return ha is not None and hb is not None and abs(ha - hb) <= 1 and min(
            self.tiles[a][2], self.tiles[b][2]) - max(ha, hb) >= 7

    def sees(self, a, b):
        """Open tiles all the way, floors nearly the same."""
        n = max(abs(a[0] - b[0]), abs(a[1] - b[1]), 1) * 4
        for i in range(n + 1):
            t = tuple(math.floor(p + .5 + (q - p) * i / n) for p, q in zip(a, b))
            if t not in self.tiles or self.tiles[t][0] != 1 or abs(self.tiles[t][1] - self.tiles[a][1]) > 2 \
                    or (t not in (a, b) and any(k >> 16 == 10 and (x, y) == t for _, k, x, y, _ in self.objs)):
                return False
        return True

    def look(self, at, h):
        """How much there is to see from a tile in a direction: open space far away, and things in it."""
        kind, floor, ceiling, _ = self.tiles[at]
        eye, seen = (floor + ceiling) / 2 if self.cyber else floor + 5, set()
        for i in range(-10, 11):
            a = (h + i * 2.8) / 256 * 2 * math.pi
            for d in range(1, 80):
                t = math.floor(at[0] + .5 + math.sin(a) * d / 4), math.floor(at[1] + .5 + math.cos(a) * d / 4)
                if t not in self.tiles or not self.tiles[t][1] <= eye <= self.tiles[t][2]:
                    break
                seen.add(t)
        things = {k for _, k, x, y, _ in self.objs if (x, y) in seen and k >> 16 in (7, 8, 9, 10, 11, 14)}
        heights = {self.tiles[t][1:3] for t in seen}
        return len(seen) + 4 * len(things) + 2 * len(heights)


def spread(choices, n, apart):
    """The best ones that are not close to each other."""
    out = []
    for score, at, rest in sorted(choices, key=lambda c: (-c[0], c[1])):
        if all(abs(at[0] - o[0][0]) + abs(at[1] - o[0][1]) >= apart for o in out):
            out.append((at, rest))
            if len(out) == n:
                break
    return out


def views(lv):
    return spread([(lv.look(t, h), t, h) for t in lv.tiles if lv.tiles[t][0] == 1 and t not in lv.blocked
                   and lv.tiles[t][2] - lv.tiles[t][1] >= 7 for h in range(0, 256, 32)], PER_LEVEL, 7)


def corners(lv, path):
    out = [path[0]]
    for a, b, c in zip(path, path[1:], path[2:]):
        if (b[0] - a[0], b[1] - a[1]) != (c[0] - b[0], c[1] - b[1]):
            out.append(b)
    return out + [path[-1]]


def walks(lv):
    found = []
    for start in sorted(lv.tiles):
        if start in lv.blocked or lv.tiles[start][0] != 1 or (start[0] + start[1]) % 3:
            continue
        came, todo = {start: None}, deque([start])
        while todo:
            t = todo.popleft()
            for side in range(4):
                b = t[0] + STEPS[side][0], t[1] + STEPS[side][1]
                if b not in came and b not in lv.blocked and lv.passes(t, side):
                    came[b] = t
                    todo.append(b)
        for end in came:
            path = [end]
            while came[path[-1]]:
                path.append(came[path[-1]])
            if 9 <= len(path) <= 13:
                turns = corners(lv, path[::-1])
                sloped = sum(lv.tiles[t][0] != 1 for t in path)
                if 3 <= len(turns) <= 5:
                    first = turns[0], turns[1]
                    h = [0, 64, 128, 192][STEPS.index(tuple((b > a) - (b < a) for a, b in zip(*first)))]
                    found.append((lv.look(start, h) + 15 * min(sloped, 3), start, (h, turns[1:])))
    return spread(found, PER_LEVEL, 5)


def fights(lv):
    found, kinds = [], {}
    for i, kind, x, y, name in lv.critters:
        for t in lv.tiles:
            d = math.dist(t, (x, y))
            if 2.5 <= d <= 5 and t not in lv.blocked and (lv.sees(t, (x, y)) if not lv.cyber else lv.tiles[t][0] == 1):
                h = round(math.atan2(x - t[0], y - t[1]) / 2 / math.pi * 256) % 256
                found.append((kind, 30 - 5 * abs(d - 4) + lv.look(t, h) / 4, t, (h, name)))
    out = []
    for kind in sorted({f[0] for f in found}):          # every kind of creature there is
        out += spread([f[1:] for f in found if f[0] == kind], 3, 4)
    return out[:18]


WEAPONS = ["minipistol", "skorpion", "sparq", "assault", "flechette", "magpulse", "rapier", "riotgun", "blaster", "plasma", "ionbeam",
           "railgun", "magnum", "stungun"]


def scripts(lv):
    start = f"rate 10\nrun 3\nnew\nsafe 1\nrun 2\n"
    for i, (t, h) in enumerate(views(lv)):
        yield f"view-{i:02}", start + f"go {lv.n} {t[0]} {t[1]} {h}\nrun 25\nshot a\nsay from {t} {h}\nquit\n"
    word = "fly" if lv.cyber else "walk"
    for i, (t, (h, turns)) in enumerate(walks(lv)):
        way = "".join(f"{word} {x} {y}\n" for x, y in turns)
        yield f"walk-{i:02}", start + f"go {lv.n} {t[0]} {t[1]} {h}\nrun 20\nshot a\n{way}shot b\nsay from {t} {h} {turns}\nquit\n"
    for i, (t, (h, name)) in enumerate(fights(lv)):
        w = "pulser" if lv.cyber else WEAPONS[(i + lv.n) % len(WEAPONS)]
        yield f"fight-{i:02}", (start + f"arm {w}\ngo {lv.n} {t[0]} {t[1]} {h}\nrun 12\nshot a\nfight 120\nshot b\n"
                                f"run 6\nsay from {t} {h} {w} {name}\nquit\n")


def sheet(raws, path, across):
    """One picture of many, each made from a .raw of the script's shot."""
    data = b""
    for r in raws:
        b = r.read_bytes() if r.exists() else bytes(768 + 64000)
        pal = [b[i:i + 3] for i in range(0, 768, 3)]
        data += b"".join(pal[c] for c in b[768:])
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "320x200", "-r", "1",
                    "-i", "-", "-vf", f"tile={across}x{math.ceil(len(raws) / across)}:padding=4", "-frames:v", "1", path],
                   input=data, check=True)


def main():
    levels = [int(a) for a in sys.argv[1:]] or list(range(16))
    with ThreadPoolExecutor(8) as pool:
        for old in levels:
            shutil.rmtree(ROOT / f"build/run/scout-{old}", ignore_errors=True)
        maps = list(pool.map(Level, levels))
        jobs = [(lv.n, name, text) for lv in maps for name, text in scripts(lv)]
        results = list(pool.map(lambda j: shock(ROOT / f"build/run/scout-{j[0]}/{j[1]}", j[2]), jobs))
    for lv in maps:
        base, lines = ROOT / f"build/run/scout-{lv.n}", []
        for (n, name, _), (code, text) in zip(jobs, results):
            if n == lv.n:
                said = [l for l in text.splitlines() if re.match(r"from|fight:|walk:|fly:|script:|go:", l)]
                lines.append(f"{name} {'ok' if code == 0 else f'FAILED {code}'}  " + " | ".join(said))
        (base / "results.txt").write_text("\n".join(lines) + "\n")
        for what, shots, across in (("view", "a", 4), ("walk", "ab", 4), ("fight", "ab", 6)):
            raws = [d / f"{s}.raw" for d in sorted(base.glob(what + "-*")) for s in shots]
            if raws:
                sheet(raws, base / f"{what}s.png", across)
        good = {w: sum(l.startswith(w) and " ok " in l for l in lines) for w in ("view", "walk", "fight")}
        print(f"level {lv.n}: " + ", ".join(f"{k} {v} of {sum(l.startswith(k) for l in lines)}" for k, v in good.items()))


if __name__ == "__main__":
    main()
