System Shock for Amiga 68k
==========================

A native port of System Shock (Looking Glass, 1994) to 68k Amigas, made
with Claude, and based on the Mac source released by Night Dive Studios.

There are other existing Amiga ports for PowerPC and AROS x86, but this
one targets (high-end) 68K and AGA Amigas.

Important things to know:

- **You need your own copy of the original game to play** - the game data
  is not included in the Mac source release. Either the 1994 PC CD-ROM
  version or the 2015 Enhanced Edition from Steam (not the 2023 full
  remake) will work.
- **You need a 68060 (or an emulator) to run the game _well_**. It's
  probably quite playable on a 68040, but I don't have one, so I haven't
  tested it - the fastest real Amiga I have is a 50MHz 68030, where it's
  _barely_ playable (~3-7 fps) with reduced graphics detail. It will *run*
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
from start to end yet. **Music is not yet implemented.**

SYSTEM REQUIREMENTS

Bare minimum:

- 50MHz 68030, AGA, Kickstart 3.0, 4 MB Fast RAM
  - The game will *run* on an A1200 with 4MB Fast RAM, but it will be
    unplayably slow. (Bear in mind that the PC version needs a fast 486
    and recommends a Pentium!)
- 30 MB hard drive space, or 90 MB with the audiologs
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
   e.g. lha x SystemShock-0.19.lha Work:
2. Copy everything from the CD-ROM's CDROM\DATA directory into the drawer
   SystemShock/data.
   If you want to save space, you can leave out:
   - SV*: never used.
   - LO*: the cutscenes, which are then skipped. In English, only the
     three LOW* files are used (14 MB).
   - FRN* and GER*: the French and German speech. Those languages then
     show logs and messages as text only.
   - CITALOG.RES and CITBARK.RES (62 MB): English speech
3. Copy everything from the CD-ROM's HD\DATA directory to the same place,
   overwriting existing files.

If the game stops with "Could not open string resource", the data files
aren't in SystemShock/data.
Only the PC CD version's data has been tested. The original floppy version
is not supported.
Saved games from the PC CD version (SAVGAM0?.DAT) can be loaded: put them
in the same directory as the program.

STARTING

Double-click SystemShock, or SystemShock060 if you have a 68060.

Keyboard and mouse controls are the same as the original PC version. Alt-X
quits.

SPEED

There's a frame rate counter at the top left. To make the game run faster:
- Run in windowed view, not fullscreen (button on the left column of the
  game UI)
- Reduce graphics detail: Options (Esc) -> Video -> Detail: Min and/or 3D
  pixels: wide
- Options (Esc) -> Options has two additional new graphics detail options:
  "Plain walls" turns off textures on walls, floors and ceilings at a set
  distance. "Draw dist." limits the draw distance.
- If you're running Workbench in a scan-doubled (31kHz) screen mode, force
  System Shock to 15kHz mode if your monitor supports it (see below)

With at least 14 MB of fast RAM free, the game loads sounds and all
pictures of a level's creatures ahead, so that it doesn't stop for the
disk while you play. That makes the start of a game a little longer.

SCREEN MODES

System Shock will try to open a 200-line (60Hz) screen, using either a
15kHz mode or a scan-doubled 31kHz mode depending on what Workbench is
using. "force_pal_mode 1" in shock.cfg will force a 256-line / 50 Hz
screen. "force_15khz_mode 1" will force a 15kHz screen, which will improve
performance if Workbench is running in 31kHz mode, but it's off by default
in case you're using a monitor that doesn't support 15kHz modes.

On a CD32, System Shock uses the Akiko chip for chunky-to-planar
conversion if it benchmarks faster than software C2P. You can put
"use_akiko 0" in shock.cfg to disable it.

LICENSE

GNU General Public License, version 3 or later: see COPYING.txt.
SOURCE.txt says where the source is.
