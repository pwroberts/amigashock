System Shock for Amiga 68k
==========================

A native port of System Shock (Looking Glass, 1994) to 68k Amigas, made
with Claude, and based on the Mac source released by Night Dive Studios.

There are other existing Amiga ports for PowerPC and AROS x86, but this
one targets (high-end) 68K and AGA Amigas.

Important things to know:

- You need your own copy of the original game to play - the game data
  is not included in the Mac source release. Either the 1994 PC CD-ROM
  version or the 2015 Enhanced Edition from Steam (not the 2023 full
  remake) will work.
- You need a 68060 (or an emulator) to run the game well. It's
  probably quite playable on a 68040, but I don't have one, so I haven't
  tested it - the fastest real Amiga I have is a 50MHz 68030, where it's
  barely playable (~3-7 fps) with reduced graphics detail. It will run
  on an unaccelerated A1200 with 4MB Fast RAM, but it will be a slideshow.
  AGA is required - OCS/ECS and RTG are not currently supported.
- This isn't an "enhanced edition" with modern controls, etc. - the intent
  is more like "what if 68K Amigas had hung on a bit longer and Looking
  Glass had released an Amiga port of Shock in 1995?" If you want creature
  comforts like modern mouselook, play the Enhanced Edition on Steam :-)
  Where controls or game balance differ between the Mac and PC versions,
  we tried to follow the PC version.
- This is an unofficial project, not made or supported by Night Dive
  Studios.

STATE

Consider this a beta version. The whole game is there, with all levels,
cyberspace, sound effects, cutscenes, spoken logs and saved games
(compatible with the PC CD-ROM version), but no-one has played it through
from start to end yet. Music is not yet implemented.

SYSTEM REQUIREMENTS

Bare minimum:

- 50MHz 68030, AGA, Kickstart 3.0, 4 MB Fast RAM
  - The game will run on an A1200 with 4MB Fast RAM, but it will be
    unplayably slow. (Bear in mind that the PC version needs a fast 486
    and recommends a Pentium!)
- 25 MB hard drive space, or about 100 MB with the English cutscenes and
  audiologs (about 315 MB if you copy everything)
- The PC CD-ROM version or the Enhanced Edition of System Shock, for the
  game data

Playable:

- 25MHz 68040 (probably... TBC)

Recommended:

- 50MHz 68060, 16MB Fast RAM

Tested so far on:

- CD32 with TF330 (50MHz 68030, 64MB Fast RAM) - barely playable on low
  detail
- Emulated A1200 w/4MB Fast RAM - runs, not playable
- Emulated 68060 system - nice!

INSTALLING

1. Unpack the archive where you like using your favorite archive tool,
   e.g. lha x SystemShock-{version}.lha Work:
2. Copy the game data into the drawer SystemShock/data. Where it is
   depends on your version:

   PC CD-ROM: copy everything from the CD-ROM's CDROM\DATA directory, then
   everything from its HD\DATA directory to the same place, overwriting
   existing files.

   Enhanced Edition (Steam): make a copy of sshock.kpf, rename it to
   sshock.zip and unpack it. Copy the files in res\pc\cdrom\data, then
   those in res\pc\hd\data to the same place, overwriting existing files.

   System Shock: Classic (Steam): copy the files in SSHOCK\DATA.

If you want to save space, you can leave out:

- SV*: never used.
- LO*: the cutscenes, which are then skipped. In English, only the three
  LOW* files are used (14 MB).
- FRNALOG.RES, FRNBARK.RES, GERALOG.RES and GERBARK.RES: the French and
  German speech. Those languages then show logs and messages as text only.
  Keep FRNSTRNG.RES and GERSTRNG.RES: French and German need them.
- CITALOG.RES and CITBARK.RES (62 MB): English speech

If the game stops with "Could not open string resource", the data files
aren't in SystemShock/data.
The PC CD and both Steam versions have been tested. The original floppy
version is not supported.
Saved games from the PC CD version (SAVGAM0?.DAT) can be loaded: put them
in the same directory as the program.

STARTING

Double-click SystemShock, or SystemShock060 if you have a 68060.

Keyboard and mouse controls are the same as the original PC version. Alt-X
quits.

The game can also be played in French or German: Options (Esc) -> Options
-> Language.

SPEED

There's a frame rate counter at the top left. To hide it, turn off
"Show fps" in Options (Esc) -> Video. To make the game run faster:

- Run in windowed view, not fullscreen (button on the left column of the
  game UI)
- Reduce graphics detail: Options (Esc) -> Video -> Detail: Min and/or 3D
  pixels: wide
- Options (Esc) -> Options has two additional new graphics detail options:
  "Plain walls" turns off textures on walls, floors and ceilings at a set
  distance. "Draw dist." limits the draw distance.

With at least 14 MB of fast RAM free, the game loads sounds and all
pictures of a level's creatures ahead, so that it doesn't stop for the
disk while you play. That makes the start of a game a little longer.

SCREEN MODES

System Shock will try to open a 200-line (60Hz) screen, using either a
15kHz mode or a scan-doubled 31kHz mode depending on what Workbench is
using. On a PAL Amiga, this needs the NTSC monitor in Devs:Monitors, or
DblNTSC for 31kHz. Without it, you get a 50Hz screen.

"force_pal_mode 1" in shock.cfg will force a 50Hz screen. The picture is
still 200 lines high, with black below it.

"force_15khz_mode 1" will force a 15kHz screen, which gives you the
full-color mouse pointer (31kHz modes only allow three colors). It's off
by default in case you're using a monitor that doesn't support 15kHz
modes.

On a CD32, System Shock uses the Akiko chip for chunky-to-planar
conversion if it benchmarks faster than software C2P. You can put
"use_akiko 0" in shock.cfg to disable it.

LICENSE

GNU General Public License, version 3 or later: see COPYING.txt.
SOURCE.txt says where the source is.
