System Shock for the Amiga, test version
========================================

An unofficial port of System Shock (Looking Glass, 1994), made from the source of the Mac version.
It is not made or supported by Night Dive Studios, who own System Shock.

YOU NEED

- A 68020 or better, AGA, Kickstart 3.0 and 4 MB of fast RAM.
- The PC CD version of System Shock. This archive has only the program, not the game's data.
- 30 MB on the hard disk, or 90 MB with the spoken logs.

INSTALLING

1. Unpack the archive where you like: lha x SystemShock-{version}.lha Work:
2. Copy the files of the CD's HD\DATA into the drawer SystemShock/data.
3. Copy the files of the CD's CDROM\DATA to the same place, over those that are there already. FRN*,
   GER*, LO* and SV* can stay out. So can CITALOG.RES and CITBARK.RES (62 MB): then logs and
   messages show their text instead of being spoken.

If the game stops with "Could not open string resource", the data files aren't in SystemShock/data.
Only the PC CD version's data has been tested. The first floppy version's is older, and not supported.
Saved games of the PC CD version (SAVGAM0?.DAT) can be played: put them next to the program.

STARTING

Double-click SystemShock, or SystemShock060 if you have a 68060. (The 68060 version has only been tried
on an emulator.) From a Shell, "SystemShock -fast" leaves out the title screens.

Keys and mouse are those of the PC version. Alt-X quits.

SPEED

The number at the top left is frames per second; "Show fps" in the video options turns it off.
If it is too slow: options (Esc), Video, "3D pixels: wide" and less detail. A smaller view helps too.

Options (Esc), Options has two more ways. "Plain walls" gives walls, floors and ceilings one plain
colour from 8, 6 or 4 tiles away. "Draw dist." shows nothing beyond 8, 6 or 4 tiles, and gets dark
before that. Both are off at first.

With 14 MB of fast RAM free, the game loads sounds and all pictures of a level's creatures ahead, so
that it doesn't stop for the disk while you play. That makes the start of a game a little longer.

THE SCREEN

It has 60 Hz, so that 200 lines fill the monitor. "force_pal_mode 1" in shock.cfg gives a 50 Hz
screen, with a black area below the picture. For 60 Hz on a PAL Amiga, the NTSC monitor (or DblNTSC,
for doubled lines) has to be in Devs:Monitors; without it, you get 50 Hz.

If your Workbench uses a 31 kHz mode (doubled lines), so does the game, and the mouse pointer has only
three colours. "force_15khz_mode 1" in shock.cfg always opens a 15 kHz screen, with the full pointer.

On a CD32, the Akiko chip helps to bring the picture to the screen. If the picture ever looks
scrambled, "use_akiko 0" in shock.cfg does without it.

NOT THERE YET

Music and the cutscenes.

LICENSE

GNU General Public License, version 3 or later: see COPYING.txt. SOURCE.txt says where the source is.
