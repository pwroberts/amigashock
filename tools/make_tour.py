#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes the tour of all levels: build/tour.txt, a script for the game (src/game/port/script.c and tour.c).

  tools/make_tour.py

The one for an Amiga, in real time, is in SystemShock-Tour.lha (tools/package.py). On each level it looks around, walks and fights, starting from a new game: it needs no saved games, and has nothing of
the game's in it but places. tools/tour_scout.py finds such places. tools/tour.py runs the tour and compares.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FULL, WINDOW = "down ctrl\npress f\nup ctrl\n", "down ctrl\npress d\nup ctrl\n"

# Where each of them starts: x, y, heading (0 north, 64 east, 128 south, 192 west).
# Then for a walk the corners, and for a fight the weapon and who is there.
LEVELS = [
    (0, "Reactor", (35, 24, 64), ((31, 29, 192), [(29, 29), (29, 28), (25, 28), (25, 29)]),
     ((34, 35, 10), "magpulse", "Security robot")),
    (1, "Medical", (38, 10, 192), ((32, 10, 64), [(35, 10), (35, 12), (33, 12), (33, 13)]),
     ((17, 18, 0), "minipistol", "Humanoid mutant")),
    (2, "Research", (32, 11, 224), ((38, 28, 0), [(38, 35), (39, 35)]), ((36, 18, 141), "sparq", "Maintenance robot")),
    (3, "Maintenance", (37, 26, 224), ((36, 33, 0), [(36, 36), (32, 36), (32, 37)]),
     ((37, 17, 192), "assault", "Security robot")),
    (4, "Storage", (7, 24, 96), ((8, 28, 64), [(12, 28), (12, 31), (11, 31)]),
     ((30, 44, 118), "riotgun", "Cyborg warrior")),
    (5, "Flight deck", (36, 44, 192), ((34, 44, 192), [(28, 44), (28, 43), (23, 43)]),
     ((15, 30, 192), "blaster", "Security robot")),
    (6, "Executive", (57, 47, 224), ((18, 18, 128), [(18, 13), (22, 13)]), ((13, 28, 10), "magnum", "Serv-bots")),
    (7, "Systems engineering", (40, 20, 64), ((55, 32, 192), [(52, 32), (52, 35), (49, 35)]),
     ((36, 25, 192), "skorpion", "Exec-bots")),
    (8, "Security", (16, 41, 0), ((16, 41, 64), [(18, 41), (18, 40), (24, 40), (24, 39)]),
     ((4, 46, 51), "ionbeam", "Cyborg enforcer")),
    (9, "Bridge", (12, 24, 0), ((34, 41, 192), [(30, 41), (30, 42), (27, 42)]),
     ((20, 36, 160), "plasma", "Mutated cyborg")),
    (11, "Grove (map 11)", (27, 38, 96), ((30, 24, 64), [(32, 24), (32, 28), (33, 28), (33, 29)]),
     ((39, 34, 128), "railgun", "Gorilla-tiger mutant")),
    (12, "Grove (map 12)", (32, 35, 64), ((31, 23, 192), [(29, 23), (29, 25), (27, 25), (27, 27)]),
     ((40, 33, 64), "flechette", "Plant mutant")),
    (13, "Beta grove", (38, 39, 128), ((31, 38, 64), [(36, 38), (36, 35), (37, 35), (37, 33)]),
     ((29, 26, 51), "riotgun", "Plant mutant")),
    (10, "Cyberspace (map 10)", (20, 47, 96), ((58, 47, 128), [(58, 44), (57, 44), (57, 40)]),
     ((58, 10, 13), "pulser", "Cyberguard")),
    (14, "Cyberspace (map 14)", (58, 58, 192), ((48, 12, 0), [(48, 19), (49, 19)]), ((44, 46, 0), "pulser", "Cyberdogs")),
    (15, "Cyberspace (map 15)", (34, 60, 96), ((39, 15, 64), [(46, 15), (46, 14)]), ((27, 5, 202), "pulser", "Cyberdogs")),
]
CYBER = (10, 14, 15)

# What the player has on each level: about what one would have found by then, going through them in the order
# 1, 2, 0, 3, 4, 5, 6, the groves, 7, 8, 9. By the objects in the game's own maps, their versions included.
# The numbers are cartridges for a weapon, versions for hardware and software, and else how many there are.
# The first weapon is in the hand to look around, the second one to walk.
THINGS = dict(
    minipistol=0x0, dartgun=0x1, magnum=0x2, assault=0x3, riotgun=0x4, flechette=0x100, skorpion=0x101, magpulse=0x200,
    railgun=0x201, pipe=0x300, rapier=0x301, sparq=0x400, blaster=0x401, ionbeam=0x402, stungun=0x500, plasma=0x501,
    teflon=0x10001, tranq=0x10101, slug=0x10201, penetrator=0x10301, splinter=0x10401, bigslag=0x10501,
    frag=0x30000, emp=0x30001, gas=0x30002, concussion=0x30003, mine=0x30004, nitro=0x30100, earth=0x30101,
    staminup=0x40000, sight=0x40001, berserk=0x40002, medipatch=0x40003, reflex=0x40004, genius=0x40005, detox=0x40006,
    infrared=0x50000, target=0x50001, sensaround=0x50002, bio=0x50100, nav=0x50101, shield=0x50102, reader=0x50103,
    lantern=0x50104, enviro=0x50106, booster=0x50107, jumpjet=0x50108, analyzer=0x50109,
    drill=0x60000, pulser=0x60004, cybershield=0x60100, turbo=0x60200, fakeid=0x60201, decoy=0x60202, recall=0x60203,
    probe=0x80300, bigbattery=0x80301, aidkit=0x80303, battery=0x80305)
KIT = {
    1: "pipe 0 minipistol 2 sparq 0 dartgun 2 teflon 1 tranq 1 frag 3 emp 1 gas 1 staminup 2 berserk 1 medipatch 3 "
       "bio 1 nav 1 reader 1 sensaround 1 aidkit 1 battery 1",
    2: "minipistol 4 sparq 0 pipe 0 dartgun 3 magnum 1 teflon 3 tranq 3 frag 5 emp 3 gas 3 mine 2 staminup 3 sight 1 berserk 2 "
       "medipatch 4 detox 1 bio 1 nav 1 reader 1 sensaround 1 analyzer 1 target 1 shield 1 aidkit 1 battery 2 probe 1",
    0: "sparq 0 minipistol 3 pipe 0 dartgun 2 magnum 2 magpulse 2 stungun 0 teflon 5 tranq 3 frag 4 emp 4 gas 3 mine 3 nitro 2 "
       "staminup 3 sight 2 berserk 2 medipatch 5 reflex 1 genius 1 detox 3 bio 2 nav 1 reader 1 sensaround 1 analyzer 1 "
       "target 1 shield 1 booster 1 aidkit 2 battery 2 probe 1",
    3: "magnum 4 minipistol 3 rapier 0 sparq 0 assault 4 magpulse 3 flechette 3 teflon 4 slug 1 penetrator 1 splinter 1 "
       "frag 4 emp 5 gas 3 concussion 3 mine 3 nitro 3 staminup 2 sight 3 berserk 2 medipatch 5 reflex 1 genius 1 detox 3 "
       "bio 2 nav 2 reader 1 sensaround 2 analyzer 1 target 1 shield 1 lantern 1 enviro 2 booster 1 aidkit 2 battery 3 probe 1",
    4: "assault 5 magnum 6 rapier 0 sparq 0 riotgun 3 magpulse 5 flechette 4 slug 2 penetrator 1 splinter 2 "
       "frag 6 emp 5 gas 4 concussion 4 mine 5 nitro 4 staminup 3 sight 3 berserk 2 medipatch 7 reflex 2 genius 1 detox 4 "
       "bio 2 nav 2 reader 1 sensaround 2 analyzer 1 target 2 shield 1 lantern 1 enviro 2 booster 2 jumpjet 1 "
       "aidkit 3 battery 3 bigbattery 1 probe 1",
    5: "magnum 7 assault 5 rapier 0 blaster 0 riotgun 4 magpulse 6 flechette 5 slug 3 penetrator 1 splinter 3 "
       "frag 5 emp 6 gas 3 concussion 5 mine 6 nitro 4 staminup 3 sight 3 berserk 2 medipatch 8 reflex 2 genius 2 detox 4 "
       "bio 2 nav 2 reader 1 sensaround 2 analyzer 1 target 2 shield 2 lantern 2 enviro 2 booster 2 jumpjet 1 "
       "aidkit 3 battery 3 bigbattery 2 probe 1",
    6: "assault 5 blaster 0 rapier 0 magnum 8 riotgun 4 railgun 1 flechette 6 slug 4 penetrator 1 splinter 3 "
       "frag 5 emp 6 gas 3 concussion 6 mine 6 nitro 5 earth 1 staminup 4 sight 3 berserk 2 medipatch 9 reflex 2 genius 2 detox 5 "
       "infrared 1 bio 2 nav 2 reader 1 sensaround 2 analyzer 1 target 3 shield 2 lantern 2 enviro 2 booster 2 jumpjet 1 "
       "aidkit 4 battery 3 bigbattery 2 probe 1",
    13: "blaster 0 assault 5 rapier 0 magnum 8 riotgun 5 railgun 1 flechette 8 slug 4 penetrator 1 splinter 4 "
        "frag 6 emp 7 gas 3 concussion 6 mine 5 nitro 5 earth 2 staminup 4 sight 3 berserk 2 medipatch 8 reflex 2 genius 2 detox 5 "
        "infrared 1 bio 2 nav 3 reader 1 sensaround 2 analyzer 1 target 3 shield 2 lantern 2 enviro 2 booster 2 jumpjet 2 "
        "aidkit 4 battery 3 bigbattery 2 probe 1",
    11: "magnum 7 blaster 0 rapier 0 assault 4 riotgun 5 railgun 1 flechette 8 slug 4 penetrator 1 splinter 4 "
        "frag 6 emp 7 gas 4 concussion 6 mine 5 nitro 5 earth 2 staminup 4 sight 4 berserk 3 medipatch 9 reflex 2 genius 3 detox 5 "
        "infrared 1 bio 2 nav 3 reader 1 sensaround 2 analyzer 1 target 3 shield 2 lantern 2 enviro 2 booster 2 jumpjet 2 "
        "aidkit 3 battery 3 bigbattery 2 probe 1",
    12: "assault 4 ionbeam 0 rapier 0 magnum 7 riotgun 6 railgun 1 flechette 7 slug 4 penetrator 1 splinter 4 "
        "frag 5 emp 7 gas 4 concussion 5 mine 5 nitro 5 earth 2 staminup 5 sight 4 berserk 4 medipatch 9 reflex 3 genius 3 detox 6 "
        "infrared 1 bio 2 nav 3 reader 1 sensaround 2 analyzer 1 target 4 shield 2 lantern 2 enviro 2 booster 2 jumpjet 2 "
        "aidkit 3 battery 2 bigbattery 2 probe 1",
    7: "ionbeam 0 magnum 7 rapier 0 assault 4 skorpion 3 railgun 2 magpulse 8 slug 5 penetrator 1 bigslag 2 "
       "frag 4 emp 7 gas 3 concussion 7 mine 7 nitro 6 earth 3 staminup 5 sight 4 berserk 3 medipatch 10 reflex 3 genius 3 detox 8 "
       "infrared 1 bio 2 nav 3 reader 1 sensaround 2 analyzer 1 target 4 shield 3 lantern 2 enviro 3 booster 2 jumpjet 3 "
       "aidkit 4 battery 3 bigbattery 3 probe 2",
    8: "skorpion 5 assault 4 rapier 0 ionbeam 0 magnum 6 railgun 4 magpulse 9 slug 7 penetrator 2 bigslag 4 "
       "frag 4 emp 8 gas 3 concussion 8 mine 8 nitro 5 earth 3 staminup 6 sight 4 berserk 4 medipatch 10 reflex 4 genius 4 detox 7 "
       "infrared 1 bio 2 nav 3 reader 1 sensaround 2 analyzer 1 target 4 shield 3 lantern 3 enviro 3 booster 2 jumpjet 3 "
       "aidkit 5 battery 5 bigbattery 3 probe 1",
    9: "railgun 7 skorpion 6 rapier 0 plasma 0 ionbeam 0 assault 4 magpulse 9 penetrator 4 bigslag 6 "
       "frag 3 emp 8 gas 2 concussion 9 mine 7 nitro 4 earth 4 staminup 6 sight 4 berserk 4 medipatch 12 reflex 5 genius 4 detox 6 "
       "infrared 1 bio 2 nav 3 reader 1 sensaround 3 analyzer 1 target 4 shield 4 lantern 3 enviro 3 booster 2 jumpjet 3 "
       "aidkit 6 battery 5 bigbattery 2 probe 1",
    10: "pulser 2 drill 2 cybershield 1 turbo 2 decoy 1 recall 1",
    14: "pulser 4 drill 3 cybershield 3 turbo 3 fakeid 1 decoy 2 recall 2",
    15: "pulser 5 drill 4 cybershield 4 turbo 3 fakeid 1 decoy 2 recall 2",
}


def kit(level):
    words = KIT[level].split()
    return "fresh\n" + "".join(f"give {THINGS[a]:x} {b}\n" for a, b in zip(words[::2], words[1::2]))


def tour(levels=None, rate=10):
    """levels: only these. rate: 0 for the real time, on a real Amiga."""
    out = [f"# Written by tools/make_tour.py.\nrate {rate}\nrun 3\n"]
    levels = [v for v in LEVELS if levels is None or v[0] in levels]
    levels_of_cyber = [v[0] for v in levels if v[0] in CYBER]
    n = 0
    for level, name, view, (walk, corners), (fight, weapon, who) in levels:
        cyber = level in CYBER

        words = KIT[level].split()
        light = "arm lantern\n" if "lantern" in words else ""

        def scene(what, title, at, arm):
            nonlocal n
            n += 1
            head = f"scene {level}-{what} {n} of {3 * len(levels)}| |{name}|{title}\n"
            # Another new game for cyberspace; for each level it would only mean more loading.
            first = "new\nsafe 1\nrun 2\n" if n == 1 or (cyber and level == levels_of_cyber[0] and what == "look") else ""
            size = "" if cyber else FULL if what == "look" else WINDOW
            return (head + first + f"go {level} {at[0]} {at[1]} {at[2]}\n" + kit(level) + f"arm {arm}\n{light}{size}run 4\nroll\n"
                    + f"run {8 if what == 'fight' else 14}\n")

        out.append(scene("look", "Looking around", view, words[0])
                   + "".join(f"sweep {(view[2] + h) % 256} {t}\n" for h, t in ((32, 56), (-32, 112), (0, 56))) + f"shot {level}-look\nrun 14\n")
        word = "fly" if cyber else "dash"
        out.append(scene("move", "Flying" if cyber else "Walking", walk, words[0 if cyber else 2])
                   + "".join(f"{word} {x} {y}\n" for x, y in corners) + f"run 8\nshot {level}-move\nrun 14\n")
        out.append(scene("fight", f"Fighting: {who}", fight, weapon)
                   + f"fight 224\nshot {level}-fight\nrun 42\n")
    if rate == 0:                               # with music, if its files are there: first the menu's
        out[0] += "music 1\nrun 140\n"
        # pictures are only for comparing
        out = [re.sub(r"^shot .*\n", "", o, flags=re.M) for o in out]
    return "".join(out) + "summary\n" + ("hold 6\n" if rate == 0 else "") + "quit\n"


if __name__ == "__main__":
    (ROOT / "build/tour.txt").write_text(tour(rate=0))
