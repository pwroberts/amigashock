#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Packs the game for the Amiga.

  tools/package.py                build/package/SystemShock-VERSION.lha, to publish: only the programs and texts
  tools/package.py --draft        the same from changes that aren't committed, as SystemShock-VERSION-draft.lha
  tools/package.py --private      PRIVATE-*.lha with the game's data, saved games and the speed test, for a
                                  machine of your own. Never publish these.
  tools/package.py --tour         SystemShock-Tour.lha, the tour of all levels (make_tour.py) with an icon
  tools/package.py --shots        PRIVATE-Screenshots.lha, the program that takes the README's pictures (make_shots.py). It has
                                  saved games, and so the levels, in it: never publish it.

SOURCE.txt in the archive to publish says from which commit it was made. The archive gets only the files
listed here, and they are searched for game data (nodata.py).
"""
import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import nodata
from make_tour import tour
from paths import DATA, LOGS_FROM, ROOT
from play import LOGS, MOVIES, data_files

REPO = "https://github.com/pwroberts/amigashock"
OUT = ROOT / "build/package"
STAGE = OUT / "stage"
SRC = ROOT / "package"
BIN = ROOT / "toolchain/m68k-amigaos-gcc-16.2/bin"
VERSION, DATE = re.search(r"SystemShock (\S+) \((\S+)\)", (ROOT / "src/amiga/startup.c").read_text()).groups()
PUBLIC = ["SystemShock.info"] + ["SystemShock/" + n for n in [
    "SystemShock", "SystemShock.info", "SystemShock060", "SystemShock060.info", "README.txt", "README.txt.info",
    "COPYING.txt", "SOURCE.txt", "data/COPY-DATA-HERE.txt", "MakeMusic", "MakeMusic.info", "SpeedTest", "SpeedTest.info",
    "SpeedTest060", "SpeedTest060.info", "timing/makemusic", "timing/bench", "timing/speed.txt", "timing/turning.txt"]]
DISK, DRAWER, TOOL, PROJECT = 1, 2, 3, 4
NOWHERE = 0x80000000
# A script's window isn't the active one: typing there holds back what the script writes, and so the script, until Return.
# The window stays until its close gadget is clicked.
CONSOLE, QUIET = "CON:0/30/600/120/", "/INACTIVE/CLOSE/WAIT"
W, H = 60, 30                                      # about square on a hires screen


def picture(svg):
    """The two bit planes of a drawing, in the colors of a Workbench without settings."""
    png, bmp = OUT / f"icon-{os.getpid()}.png", OUT / f"icon-{os.getpid()}.bmp"
    subprocess.run(["rsvg-convert", "-w", str(W), "-h", str(H), svg, "-o", png], check=True)
    subprocess.run(["sips", "-s", "format", "bmp", png, "--out", bmp], check=True, capture_output=True)
    d = bmp.read_bytes()
    png.unlink()
    bmp.unlink()
    start, = struct.unpack_from("<I", d, 10)
    w, h, _, bits = struct.unpack_from("<iihh", d, 18)
    row = (w * bits // 8 + 3) // 4 * 4
    colors = [(170, 170, 170), (0, 0, 0), (255, 255, 255), (102, 136, 187)]
    planes = [bytearray(), bytearray()]
    for y in range(abs(h)):
        at = start + (abs(h) - 1 - y if h > 0 else y) * row
        line = []
        for x in range(w):
            b, g, r = d[at + x * bits // 8:][:3]
            line.append(min(range(4), key=lambda c: sum((p - q) ** 2 for p, q in zip(colors[c], (r, g, b)))))
        for p in range(2):
            v = 0
            for x in range((w + 15) // 16 * 16):
                v = v << 1 | (line[x] >> p & 1 if x < w else 0)
            planes[p] += v.to_bytes((w + 15) // 16 * 2, "big")
    return bytes(planes[0] + planes[1])


def text(s):
    b = s.encode("latin-1") + b"\0"
    return struct.pack(">I", len(b)) + b


def icon(path, kind, svg, at, tool=None, tooltypes=(), stack=0, window=None):
    """The format is struct DiskObject of workbench.h with what it points to behind it. In the
    place of a pointer, anything but 0 says that the thing is there."""
    gadget = struct.pack(">I4h3H5IHI", 0, 0, 0, W, H, 4, 3, 1, 1, 0, 0, 0, 0, 0, 1)
    out = struct.pack(">HH", 0xe310, 1) + gadget
    out += struct.pack(">BB7I", kind, 0, bool(tool), bool(tooltypes), at[0], at[1], bool(window), 0, stack)
    if window:
        out += struct.pack(">4hBBII5I2h2HH", *window, 255, 255, 0, 0x0240027f, 0, 0, 0, 0, 0,
                           90, 40, 65535, 65535, 1) + struct.pack(">ii", 0, 0)
    out += struct.pack(">5hIBBI", 0, 0, W, H, 2, 1, 3, 0, 0) + picture(svg)
    if tool:
        out += text(tool)
    if tooltypes:
        out += struct.pack(">I", 4 * (len(tooltypes) + 1)) + b"".join(map(text, tooltypes))
    if window:
        out += struct.pack(">IH", 0, 0)            # as Workbench 2 and later: only icons, by the default
    Path(path).write_bytes(out)


def pack(name, files):
    archive = OUT / name
    archive.unlink(missing_ok=True)
    # -lh5- and the oldest header are what every LhA for the Amiga can unpack.
    subprocess.run([BIN / "lha", "cgo5q0", archive] + files, cwd=STAGE, check=True, capture_output=True)
    check = OUT / "check"
    shutil.rmtree(check, ignore_errors=True)
    check.mkdir()
    subprocess.run([BIN / "lha", "xq", archive], cwd=check, check=True, capture_output=True)
    n = 0
    for p in STAGE.rglob("*"):
        r = p.relative_to(STAGE)
        if p.is_file() and any(r.parts[:len(Path(f).parts)] == Path(f).parts for f in files):
            assert (check / r).read_bytes() == p.read_bytes(), r
            n += 1
    assert n == sum(p.is_file() for p in check.rglob("*"))
    print(f"{archive}: {n} files, {archive.stat().st_size / 1e6:.1f} MB")


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True).stdout.strip()


def program(build, name):
    exe = ROOT / f"build/{build}/shock.exe"
    shutil.copy(exe, OUT / f"shock-{VERSION}-{build}-with-symbols.exe")        # for tools/profile.py
    shutil.copy(exe, STAGE / "SystemShock" / name)
    subprocess.run([BIN / "m68k-amigaos-strip", STAGE / "SystemShock" / name], check=True)
    icon(STAGE / f"SystemShock/{name}.info", TOOL, SRC / "icon.svg", (30 if build == "020" else 230, 12), stack=16384)


def start():
    subprocess.run(["make", "-s", "-j6", "build/020/shock.exe", "build/060/shock.exe", "build/bench/bench020.exe",
                    "build/bench/makemusic.exe"],
                   cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    shutil.rmtree(STAGE, ignore_errors=True)
    game = STAGE / "SystemShock"
    (game / "data").mkdir(parents=True)
    program("020", "SystemShock")
    program("060", "SystemShock060")
    (game / "README.txt").write_text((SRC / "README.txt").read_text().replace("{version}", VERSION))
    icon(STAGE / "SystemShock.info", DRAWER, SRC / "icon.svg", (NOWHERE, NOWHERE), window=(60, 40, 360, 110))
    icon(game / "README.txt.info", PROJECT, SRC / "doc.svg", (130, 12), tool="SYS:Utilities/MultiView", stack=8192)
    (game / "timing").mkdir()
    for n in ["bench020", "makemusic"]:
        shutil.copy(ROOT / f"build/bench/{n}.exe", game / "timing" / n.replace("020", ""))
        subprocess.run([BIN / "m68k-amigaos-strip", game / "timing" / n.replace("020", "")], check=True)
    speed = (SRC / "SpeedTest").read_text()
    (game / "SpeedTest").write_text(speed)
    (game / "SpeedTest060").write_text(speed.replace("SystemShock ", "SystemShock060 ").replace("speed.txt", "speed060.txt")
                                       .replace("timing/speed060.txt", "timing/speed.txt").replace("speed-old", "speed060-old"))
    shutil.copyfile(SRC / "MakeMusic", game / "MakeMusic")
    for n, drawing, at in [("MakeMusic", "music.svg", (330, 12)), ("SpeedTest", "speed.svg", (30, 60)),
                           ("SpeedTest060", "speed.svg", (230, 60))]:
        icon(game / f"{n}.info", PROJECT, SRC / drawing, at, tool="C:IconX",
             tooltypes=["WINDOW=" + CONSOLE + n + QUIET], stack=32768 if n == "MakeMusic" else 16384)
    return game


def public(draft):
    changes = git("status", "--porcelain")
    if changes and not draft:
        raise SystemExit("There are changes that aren't committed, so no commit has this source:\n" + changes)
    game = start()
    shutil.copyfile(ROOT / "COPYING.txt", game / "COPYING.txt")
    shutil.copyfile(SRC / "COPY-DATA-HERE.txt", game / "data/COPY-DATA-HERE.txt")
    for n in ["speed.txt", "turning.txt"]:              # not those of package/, which start from saved games
        shutil.copyfile(SRC / "public" / n, game / "timing" / n)
    sums = "".join(f"  {hashlib.sha256((game / n).read_bytes()).hexdigest()}  {n}\n" 
                   for n in ["SystemShock", "SystemShock060", "timing/makemusic", "timing/bench"])
    (game / "SOURCE.txt").write_text((SRC / "SOURCE.txt").read_text().format(
        version=VERSION, date=DATE, repo=REPO, sums=sums,
        commit=git("rev-parse", "HEAD") + (" WITH CHANGES THAT AREN'T COMMITTED" if changes else "")))
    files = sorted(str(p.relative_to(STAGE)) for p in STAGE.rglob("*") if p.is_file())
    assert files == sorted(PUBLIC), set(files) ^ set(PUBLIC)
    bad = nodata.find(STAGE / f for f in files)
    if bad:
        raise SystemExit(f"game data: {bad}")
    pack(f"SystemShock-{VERSION}{'-draft' if draft else ''}.lha", ["SystemShock", "SystemShock.info"])
    print("no game data in it\n" + sums, end="")


def private():
    game = start()
    for p in data_files():
        shutil.copyfile(p, game / "data" / p.name.lower())
    for p in sorted(DATA.glob("SAVGAM0?.DAT")):
        shutil.copyfile(p, game / p.name.lower())
    for n in ["00", "02", "03", "04", "06"]:
        shutil.copyfile(DATA / f"SAVGAM{n}.DAT", game / f"timing/savgam{n}.dat")
    for n in ["speed.txt", "turning.txt"]:
        shutil.copyfile(SRC / n, game / "timing" / n)
    shutil.copyfile(SRC / "C2PTest", game / "C2PTest")
    icon(game / "C2PTest.info", PROJECT, SRC / "speed.svg", (130, 60), tool="C:IconX",
         tooltypes=["WINDOW=" + CONSOLE + "C2PTest" + QUIET], stack=16384)
    pack("PRIVATE-SystemShock.lha", ["SystemShock", "SystemShock.info"])
    # Only what changes between versions, so that no saved games are overwritten.
    pack("PRIVATE-Update.lha", [f"SystemShock/{n}" for n in ["SystemShock", "SystemShock060", "README.txt", "SpeedTest", "SpeedTest060", "MakeMusic", "C2PTest",
                                                              "timing/bench", "timing/makemusic", "timing/speed.txt", "timing/turning.txt"]])
    for n in LOGS:
        shutil.copyfile(LOGS_FROM / n, game / "data" / n.lower())
    pack("PRIVATE-Logs.lha", [f"SystemShock/data/{n.lower()}" for n in LOGS])
    for n in MOVIES:
        shutil.copyfile(LOGS_FROM / n, game / "data" / n.lower())
    pack("PRIVATE-Cutscenes.lha", [f"SystemShock/data/{n.lower()}" for n in MOVIES])


def pack_shots():
    subprocess.run([sys.executable, ROOT / "tools/make_shots.py"], check=True)
    subprocess.run(["make", "-s", "-j6", "build/020/shock.exe"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    shutil.rmtree(STAGE, ignore_errors=True)
    game = STAGE / "SystemShock"
    (game / "shots").mkdir(parents=True)
    for q in [*(ROOT / "build/shots").glob("savgam0?.dat"), ROOT / "build/shots/shots.txt"]:
        shutil.copyfile(q, game / "shots" / q.name)
    shutil.copyfile(SRC / "Screenshots", game / "Screenshots")
    shutil.copy(ROOT / "build/020/shock.exe", game / "SystemShockShots")
    subprocess.run([BIN / "m68k-amigaos-strip", game / "SystemShockShots"], check=True)
    icon(game / "Screenshots.info", PROJECT, SRC / "shots.svg", (430, 12), tool="C:IconX",
         tooltypes=["WINDOW=" + CONSOLE + "Screenshots" + QUIET], stack=16384)
    pack("PRIVATE-Screenshots.lha", [f"SystemShock/{n}" for n in ["SystemShockShots", "Screenshots", "Screenshots.info", "shots"]])


def pack_tour():
    """The tour has a program of its own, the same as the game but for its name, so that it works with any version that is there."""
    subprocess.run(["make", "-s", "-j6", "build/020/shock.exe"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    shutil.rmtree(STAGE, ignore_errors=True)
    game = STAGE / "SystemShock"
    (game / "timing").mkdir(parents=True)
    (game / "timing/tour.txt").write_text(tour(rate=0))
    shutil.copyfile(SRC / "Tour", game / "Tour")
    shutil.copy(ROOT / "build/020/shock.exe", game / "SystemShockTour")
    subprocess.run([BIN / "m68k-amigaos-strip", game / "SystemShockTour"], check=True)
    icon(game / "Tour.info", PROJECT, SRC / "tour.svg", (330, 12), tool="C:IconX",
         tooltypes=["WINDOW=" + CONSOLE + "Tour" + QUIET], stack=16384)
    bad = nodata.find(p for p in game.rglob("*") if p.is_file())
    if bad:
        raise SystemExit(f"game data: {bad}")
    pack("SystemShock-Tour.lha", [f"SystemShock/{n}" for n in ["SystemShockTour", "Tour", "Tour.info", "timing/tour.txt"]])


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--draft", action="store_true")
    p.add_argument("--private", action="store_true")
    p.add_argument("--tour", action="store_true")
    p.add_argument("--shots", action="store_true")
    a = p.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    pack_shots() if a.shots else pack_tour() if a.tour else private() if a.private else public(a.draft)
