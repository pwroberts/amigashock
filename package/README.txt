System Shock for Amiga 68k
==========================

A native port of System Shock (Looking Glass, 1994) to 68k Amigas, made
with Claude, and based on the Mac source released by Night Dive Studios.

There are other existing Amiga ports for PowerPC and AROS x86, but this
one targets (high-end) 68K Amigas with AGA or a graphics card (RTG).

Source code and new versions: https://github.com/pwroberts/amigashock

Important things to know:

- You need your own copy of the original game to play - the game data
  is not included in the Mac source release. Either the 1994 PC CD-ROM
  version or the 2015 Enhanced Edition from Steam (not the 2023 full
  remake) will work.
- You need a 68060 (or an emulator) to run the game reasonably well. It's
  probably playable on a 68040, but I don't have one, so I haven't
  tested it - the fastest real Amiga I have is a 50MHz 68030, where it's
  barely playable (~2-7 fps) with reduced graphics detail. It will launch
  on an unaccelerated A1200 with 4MB Fast RAM, but it will be a slideshow.
  AGA or RTG is required, although RTG has only been tested in an
  emulator. OCS and ECS are not supported.
- This isn't an "enhanced edition" with modern controls, etc. - the intent
  is more like "what if 68K Amigas had hung on a bit longer and Looking
  Glass had released an Amiga port of Shock in 1995?" If you want creature
  comforts like modern mouselook, play the Enhanced Edition on Steam :-)
  Where controls or game balance diverged between PC and Mac versions, we
  tried to follow the PC version, because that will always be the
  canonical version for me :-)
- This is an unofficial project, not made or supported by Night Dive
  Studios.

STATE

Consider this a beta version. The whole game is there, with all levels,
cyberspace, sound effects, cutscenes, spoken logs and saved games
(compatible with the PC CD-ROM version), but no-one has played it through
from start to end yet. The music is new, and has been tried on a
real CD32 and in an emulator.

SYSTEM REQUIREMENTS

Bare minimum:

- 50MHz 68030, AGA or RTG, Kickstart 3.0+, 4 MB Fast RAM
  - The game will launch on an A1200 with 4MB Fast RAM, but it will be
    unplayably slow. (Bear in mind that the PC version specifies a 486
    minimum and really needs a Pentium to play well!)
- 25 MB hard drive space
- The PC CD-ROM version or the Enhanced Edition of System Shock, for the
  game data

Playable-ish:

- 25MHz 68040 (probably... TBC)

Recommended:

- 50MHz 68060, 16MB Fast RAM (or PiStorm)
- ~100 MB hard drive space for the English cutscenes and audiologs
  (or about 315 MB if you just copy everything)

Tested so far on:

- Emulated A1200 w/4MB Fast RAM - runs, not playable
- CD32 with TF330 (50MHz 68030, 64MB Fast RAM) - runs, barely playable
  on low detail
- Emulated >100MHz 68060 system - runs well

INSTALLING

1. Unpack the archive where you like using your favorite archive tool,
   e.g. lha x SystemShock-{version}.lha Work:
2. Copy the game data into the drawer SystemShock/data. Where to find
   the game data depends on your version:

   PC CD-ROM: copy everything from the CD-ROM's CDROM\DATA directory, then
   everything from its HD\DATA directory to the same place, overwriting
   existing files.

   Enhanced Edition (Steam): make a copy of sshock.kpf, rename it to
   sshock.zip and unpack it. Copy everything from res\pc\cdrom\data, then
   everything from res\pc\hd\data, overwriting existing files.

   System Shock: Classic (Steam): copy everything from SSHOCK\DATA.

If you want to save space, you can leave out:

- SV*: never used.
- LO*: the cutscenes, which are then skipped. In English, only the three
  LOW* files are used (14 MB).
- FRNALOG.RES, FRNBARK.RES, GERALOG.RES and GERBARK.RES: the French and
  German speech. Those languages then show logs and messages as text only.
  Keep FRNSTRNG.RES and GERSTRNG.RES: French and German need them.
- CITALOG.RES and CITBARK.RES (62 MB): English speech

3. For music, copy the original's SOUND directory into the same drawer, so
   that there is a drawer SystemShock/data/SOUND:

   PC CD-ROM version: copy HD\SOUND directory into SystemShock/data
   Enhanced Edition: copy res\pc\hd\sound directory into SystemShock/data
   System Shock: Classic: copy SSHOCK\SOUND directory in SystemShock/data

   The first time the game starts, it will convert the original music into
   an Amiga-compatible 4-channel format. It may take several minutes on a
   slower CPU.
   
   After the music has been converted, you can delete data/SOUND.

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

With at least 14 MB of fast RAM free, the game preloads sounds and
critter sprites at the start of a level, reducing hitches for disk access
during play. That makes starting/loading take a little longer.

SpeedTest measures how fast the game runs on your Amiga: it starts a new
game and turns around in several places by itself, with different graphics
settings. Use SpeedTest060 if you have a 68060. It takes some minutes, and
your saved games and settings aren't touched. The results are in speed.txt
(speed060.txt) and turning.prof - I'd love to see them, especially from a
68040 or 68060!

MUSIC

The music follows what happens in the game, like the original's. It plays
on all four of the Amiga's sound channels, and gives them up for sound
effects and speech when needed. Ctrl-M turns it off and on, and its volume
is in Options (Esc) -> Audio. The game turns the Amiga's low-pass filter
off while it runs.

SCREEN MODES

System Shock will try to open a 200-line (60Hz) screen, using either a
15kHz mode or a scan-doubled 31kHz mode depending on what Workbench is
using. (On a PAL Amiga, 60Hz needs the NTSC monitor in Devs:Monitors or
DblNTSC for 31kHz - otherwise, you'll get a 50Hz screen.)

"force_pal_mode 1" in shock.cfg will force a 256-line / 50Hz screen.
The game still renders 200 lines, with black below.

"force_15khz_mode 1" will force a 15kHz screen, which gives you the
full-color mouse pointer (31kHz modes only allow three colors). It's off
by default in case you're using a monitor that doesn't support 15kHz
modes.

On a CD32, System Shock uses the Akiko chip for chunky-to-planar
conversion if it benchmarks faster than software C2P. You can put
"use_akiko 0" in shock.cfg to disable it.

GRAPHICS CARDS (RTG) - EXPERIMENTAL

Note: RTG support has only been tested in an emulator so far.

If Workbench is on an RTG screen, the game will open a screen there too
- otherwise it opens an AGA screen. It prefers 320x200 in 256 colors, or
a larger mode that it can fill with whole-number scaling, such as 640x400.

Possible values for "use_rtg" option in shock.cfg:
* 0: Disable RTG
* 1: Use RTG if Workbench is on an RTG screen (default)
* 2: Always use RTG if available

"rtg_width 640" allows only modes that are 640 pixels wide, in case your
monitor doesn't like the mode the game chose.

LICENSE

GNU General Public License, version 3 or later: see COPYING.txt.
SOURCE.txt says where the source is.
