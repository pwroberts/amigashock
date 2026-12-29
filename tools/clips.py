#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Films the scenes of the tour (tools/make_tour.py) as videos: build/clips/LEVEL-WHAT.mp4, and all in one.

  tools/clips.py [--level N ...] [--jobs N]

The Mac build plays them, from the same code as on the Amiga and with its picture and sounds, but always at 28 pictures per
second: a real Amiga is slower. They show the game's own art, so don't add them to the repository. Needs ffmpeg.
"""
import argparse
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

from paths import DATA, ROOT
from make_tour import LEVELS, tour

OUT = ROOT / "build/clips"
# Each pixel is exactly 5 by 6, which is the 4:3 of the monitors of the time: sharp, with no scaling between pixels.
LOOK = "scale=1600:1200:flags=neighbor:out_color_matrix=bt709:out_range=tv,setsar=1"
CODE = ["-c:v", "libx264", "-crf", "8", "-preset", "fast", "-pix_fmt", "yuv420p",
        "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv", "-c:a", "aac", "-b:a", "256k",
        "-ar", "44100", "-movflags", "+faststart"]


def film(level):
    raw = OUT / f"raw-{level}"
    shutil.rmtree(raw, ignore_errors=True)
    raw.mkdir(parents=True)
    (raw / "script.txt").write_text(tour([level]))
    (raw / "shock.cfg").write_text("fps 0\n")         # it would show 0.0
    r = subprocess.run([ROOT / "build/host/shock", "-data", DATA, "-script", "script.txt"], cwd=raw, capture_output=True,
                       text=True, timeout=240, env=dict(os.environ, SHOCK_FILM=str(raw), ASAN_OPTIONS="detect_leaks=0"))
    done = []
    for what in ("look", "move", "fight"):
        name = f"{level}-{what}"
        if r.returncode == 0:
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "320x200", "-r", "28",
                            "-i", raw / f"{name}.rgb", "-f", "s16le", "-ar", "22400", "-ac", "2", "-i", raw / f"{name}.pcm",
                            "-vf", LOOK, *CODE, "-shortest", OUT / f"{name}.mp4"], check=True)
            done.append(f"{name}.mp4")
    shutil.rmtree(raw)
    if r.returncode != 0:
        print(f"level {level}: the game ended with {r.returncode}\n{(r.stdout + r.stderr)[-600:]}")
    return done


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--level", action="append", type=int)
    p.add_argument("--jobs", type=int, default=4)
    a = p.parse_args()
    levels = [v[0] for v in LEVELS if not a.level or v[0] in a.level]
    OUT.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(a.jobs) as pool:
        clips = [c for done in pool.map(film, levels) for c in done]
    (OUT / "all.txt").write_text("".join(f"file {c}\n" for c in clips))
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "concat", "-i", OUT / "all.txt", "-c", "copy", "-movflags", "+faststart",
                    OUT / "all.mp4"], check=True)
    print(f"{len(clips)} clips in {OUT}")
    return len(clips) != 3 * len(levels)


if __name__ == "__main__":
    sys.exit(main())
