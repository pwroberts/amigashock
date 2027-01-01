#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Films the tour of all levels (tools/make_tour.py) on an emulated Amiga, with its title cards, its sound and its music.

  tools/film.py [--cpu 68060] [--level N ...] [--out FILE.mp4]

The game writes each picture that it shows, with the Amiga's time (the script command film), and the emulator's own sound goes
to a file instead of a loudspeaker. The two are put together by when the pictures arrive here. It runs in real time, as fast as
the emulator is, which says nothing about a real Amiga. Needs ffmpeg, about 1.5 GB, and the music's files
(build/host/makemusic build/music). The film shows the game's own art, so
don't add it to the repository.
"""
import argparse
import os
import re
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

from amiga_run import run
from make_tour import tour
from paths import ROOT
from play import MUSIC, data_files

OUT = ROOT / "build/film"
HEAD, PAL, BITS = 8, 768, 64000
RATE = 50                                    # pictures per second of the film
# Each pixel is exactly 5 by 6, which is the 4:3 of the monitors of the time.
LOOK = ("scale=1600:1200:flags=neighbor+accurate_rnd+full_chroma_int:out_color_matrix=bt709:out_range=tv,setsar=1,"
        "setparams=color_primaries=bt709:color_trc=bt709")
CODE = ["-c:v", "libx264", "-crf", "21", "-preset", "medium", "-tune", "animation", "-pix_fmt", "yuv420p", "-colorspace", "bt709",
        "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv", "-c:a", "aac", "-b:a", "160k",
        "-movflags", "+faststart"]


def records(path):
    """(kind, milliseconds, position of the palette) of all that was shown."""
    size, at, out = path.stat().st_size, 0, []
    with open(path, "rb") as f:
        while at + HEAD + PAL <= size:
            f.seek(at)
            kind, ms = struct.unpack(">c3xI", f.read(HEAD))
            assert kind in b"FP", at
            if kind == b"F" and at + HEAD + PAL + BITS > size:
                break
            out.append((kind, ms, at + HEAD))
            at += HEAD + PAL + (BITS if kind == b"F" else 0)
    return out


def watch(path, seen, stop):
    """Notes when the file grows."""
    last = 0
    while not stop.is_set():
        try:
            size = path.stat().st_size
        except OSError:
            size = 0
        if size != last:
            seen.append((time.time(), size))
            last = size
        time.sleep(0.002)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--cpu", choices=["68030", "68060"], default="68060")
    p.add_argument("--level", action="append", type=int)
    p.add_argument("--out", type=Path, default=OUT / "tour.mp4")
    a = p.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    film, sound = ROOT / "build/run/film/hd/film.bin", OUT / "sound.wav"
    film.unlink(missing_ok=True)
    sound.unlink(missing_ok=True)
    (OUT / "script.txt").write_text("film film.bin\n" + tour(a.level, rate=0).replace("\nquit\n", "\nfilm\nquit\n"))
    (OUT / "shock.cfg").write_text("fps 0\n")
    (OUT / "openal.conf").write_text(f"[general]\ndrivers = wave\n[wave]\nfile = {sound}\n")
    os.environ["ALSOFT_CONF"] = str(OUT / "openal.conf")
    files = {f"data/{q.name.lower()}": q for q in [*data_files(), *MUSIC.glob("*.mus")]}
    files.update({"script.txt": OUT / "script.txt", "shock.cfg": OUT / "shock.cfg"})
    seen, heard, stop = [], [], threading.Event()
    threads = [threading.Thread(target=watch, args=v) for v in ((film, seen, stop), (sound, heard, stop))]
    for t in threads:
        t.start()
    began = time.time()
    code, text, _ = run(ROOT / f"build/{'060' if a.cpu == '68060' else '020'}/shock.exe", ["-script", "script.txt"], a.cpu, "3.1", 8,
                        timeout=600, name="film", files=files, extra=["volume=100", "floppy_drive_volume=0"])
    stop.set()
    for t in threads:
        t.join()
    print("\n".join(l for l in text.splitlines() if re.search(r"tour:|FAILED|^script:|GAME", l)))
    if code != 0:
        raise SystemExit(f"the game ended with {code}; nothing was made")

    shown = records(film)
    # The time here of each picture: when the file had it whole. The smallest delay is the true one.
    ends = [q + PAL + (BITS if k == b"F" else 0) for k, _, q in shown]
    pairs, i = [], 0
    for when, size in seen:
        while i + 1 < len(ends) and ends[i + 1] <= size:
            i += 1
        if ends[i] <= size:
            pairs.append((shown[i][1] / 1000, when))
    parts = [min(w - t for t, w in part) for part in (pairs[:len(pairs) // 8], pairs[-len(pairs) // 8:])]
    # The sound's: it begins some time after the file is there, and then keeps the time of this clock.
    second = int(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=bit_rate", "-of", "csv=p=0", sound],
                                check=True, capture_output=True, text=True).stdout) / 8
    length = sound.stat().st_size / second
    born = min(w - size / second for w, size in heard[len(heard) // 8:])
    level = float(re.search(r"max_volume: (\S+) dB", subprocess.run(["ffmpeg", "-i", sound, "-af", "volumedetect", "-vn", "-f", "null", "-"],
                                                                     capture_output=True, text=True).stderr)[1])
    first, last = shown[0][1] / 1000, shown[-1][1] / 1000
    skip = parts[0] + first - born
    print(f"{len(shown)} pictures in {last - first:.1f} s; clocks drift by {(parts[1] - parts[0]) * 1000:.0f} ms; the sound is "
          f"{length:.1f} s long, began {born - began:.2f} s after the start, and the film {skip:.2f} s later")

    LAST = 5                                 # the summary at the end stays for so many seconds
    tempo = (last - first) / (last - first + parts[1] - parts[0])
    ff = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "320x200", "-r", str(RATE), "-i", "-",
                           "-ss", f"{skip:.3f}", "-i", sound, "-map", "0:v", "-map", "1:a", "-vf", LOOK,
                           "-af", f"aresample=48000,atempo={1 / tempo:.6f},volume={-1 - level:.1f}dB,apad", *CODE, "-shortest", a.out], stdin=subprocess.PIPE)
    i, bits, frame = 0, bytes(BITS), None
    with open(film, "rb") as f:
        for n in range(int((last - first + LAST) * RATE)):
            now, new = first * 1000 + n * 1000 / RATE, frame is None
            while i < len(shown) and shown[i][1] <= now:
                f.seek(shown[i][2])
                pal = f.read(PAL)
                if shown[i][0] == b"F":
                    bits = f.read(BITS)
                i, new = i + 1, True
            if new:
                channels = [bits.translate(pal[c::3]) for c in range(3)]
                frame = bytearray(3 * BITS)
                for c in range(3):
                    frame[c::3] = channels[c]
            ff.stdin.write(frame)
    ff.stdin.close()
    if ff.wait():
        raise SystemExit("ffmpeg failed")
    print(a.out, f"{a.out.stat().st_size / 1e6:.0f} MB")


if __name__ == "__main__":
    sys.exit(main())
