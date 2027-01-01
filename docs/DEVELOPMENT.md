# How the port works

## Build and test

```
make            # builds build/020/, build/060/ and build/host/ (the Mac)
make hosttest   # tests the libraries on the Mac and plays at random, under a minute
make test       # also boots emulated A1200s and checks the results, some minutes
```

The tests need the game's data, and those on emulated Amigas also FS-UAE, Kickstart ROMs and a Workbench disk of your own.
Copy `local.cfg.example` to `local.cfg` and say there where they are. Paths below are from the root of the repository.

Run any program on an emulated Amiga and get its output and exit code back:

```
python3 tools/amiga_run.py --cpu 68060 --kick 3.0 --fast 4 build/060/smoke.exe
```

Files the program writes to `PROGDIR:` end up in `build/run/<name>/hd`.

## Libraries

`src/` holds the game's core libraries from the Mac source, in plain C without assembly: `fix`, `lg`, `dstruct`,
`rnd`, `res`, `2d` and `3d`, with shared headers in `h`. They build into `build/<cpu>/libcore.a`.
The physics (`edms`, `fixpp`) is C++ and is linked into the game.

- `PORTABLE_C` selects the C branches that the Mac source had for the PowerPC.
- `src/port/port.h` is included before everything else. It has byte-order helpers and stands in for the Mac toolbox.
- **On the Mac, `long` is made an `int`**, because the source counts on 32-bit longs. A long that may hold a pointer
  is a `longptr`.
- To see all edits since the import: `python3 tools/import_mac.py build/mac && diff -ru build/mac src`, or ask git, as the
  import is a commit of its own.

What differs from the Mac source, apart from repairs for 64-bit and byte order:

- **`res` is new**, designed after the PC version. It reads the PC's resource files and converts byte order once, when a
  resource is loaded: ref tables, images, fonts and 3D objects. Sounds need nothing. **The game
  code converts animation scripts (type 4) and saved games and maps (type 48).**
- Resources that aren't locked stay in memory until it runs out; then the least recently used go first.
- `ResMake` doesn't copy its data, like on the PC and unlike on the Mac.
- `ResWrite` refuses types that need converting. The game only writes saved games.
- `2d/memdev.c` draws to a screen in plain memory, one byte per pixel, and keeps the palette. Showing that on AGA is
  done by `src/amiga`. The aspect ratio is fixed at 1:1, as on the Mac.
- 3D objects are converted when loaded (`3d/objconv.c`), so drawing doesn't copy or flip them.
- Lit floors follow the Mac's assembly where its C version rounded differently.
- Left from the Mac version, now as on the PC: space through windows is color 0 (`star.c`; 255 is yellow here), and the right
  button jumps while the left one is held (`view3d_rightbutton_handler`; seen by at least one `physics_run`).
- Bugs fixed: polygons clipped by `2d` had random shading in new corners; colored lines used uninitialized numbers;
  `quad_sqrt` and the arctangent went wrong for some small numbers; `array_grow` lost its free list; LZW wrote one
  byte too many; `g3_interpret_object` left lighting switched on after an overflow;
  `draw_poly_common` didn't set `_n_verts`, so the stars were gone when a window onto space filled the view.

## Library tests

`tests/libs` is one program for the Mac and the Amiga. `tools/libs_test.py` checks that

- both print the same, including checksums of 16 drawn screens (also saved as pictures in `build/pictures`);
- every resource in the game's files is what the script reads by itself, in the right byte order.

It needs the PC game's data, and copies files from it to `build/run`.
**Don't publish `build`: it contains game data.**

## The game

The whole game is there in plain C. It builds into `build/020/shock.exe` (68020 to
68040, tuned for the 68030) and `build/060/shock.exe`, and for the Mac into `build/host/shock`, which is for testing and
has no window.

    shock [-data directory] [-fast] [-script file] [saved game]

- It needs the PC CD version's `DATA` files in a directory `data` next to the program. Both Steam versions have the same files: `STEAM-DATA.md`. Saved games are the PC version's;
  the PC game also loads the ones that the port writes (checked with one).
- **Without `CITALOG.RES` and `CITBARK.RES`**, logs and messages show their text instead of being spoken.
- **Texture size** is in the video options: auto, 64 or 128. Auto takes 64x64 when memory is short. Settings are in
  `shock.cfg`.
- **3D pixels** is there too: "wide" draws the 3D view at half its width and widens it, before the text, the
  weapon and the pointer are drawn (`wide_start` in `frsetup.c`). For slow machines; off at first.
- **Show fps** is there as well: frames per second at the top left, on at first. It is drawn only while the picture is
  shown, so the pictures of tests don't have it.
- **The pointer is hardware**: two attached sprites with 15 colours (`src/amiga/pointer.c`), moved by a software interrupt
  the moment the mouse does (`rawinput.c`), so it doesn't wait for the 3D view. Clicks count where and when they
  happened. The game still decides the shape (`show_pointer` in `amigagame/platform.c`). Scripts, and machines where the
  sprites can't be had, get the pointer that the game draws itself.
- **Doubled screens (31 kHz, mode promotion, as with some setups of a CD32) leave time for only one sprite**: their bitplanes are read from
  0x18 on (DDFSTRT), over the slots of sprites 1 to 7, which then show as lines from top to bottom. There the pointer is
  Intuition's own sprite with three colours (`shape_own` in `pointer.c`), and the mouse follows Intuition's position.
  `force_15khz_mode 1` in `shock.cfg` asks for a 15 kHz screen. `lines` in `tests/typer` measures by sprite collisions on
  which lines the chipset really draws; needs `--option uae_collision_level=full`.
- **Graphics cards** (`src/amiga/rtg.c`) go through `cybergraphics.library`, which Picasso96 has too, and only if it is already
  running: nothing is loaded for it otherwise. `use_rtg` 1 follows the Workbench's screen, or takes the card if there is no AGA.
  The mode is the one that a whole multiple of 320 x 200 fills best, with 8 bits if there is any; with more, the picture is drawn
  again for each new palette. Two pictures, swapped with `ChangeScreenBuffer`, waiting for its safe message. The game draws
  the pointer. The script command `check` reads each shown picture back and compares it. Tried in FS-UAE with Picasso96 2.0
  (`uaegfx`), with and without AGA; no real card yet.
- **60 Hz by default** (`choose_mode` in `src/amiga/display.c`): NTSC, or DblNTSC if the Workbench's screen is doubled.
  `force_pal_mode 1` takes PAL or DblPAL, `force_15khz_mode 1` never a doubled one. If the monitor isn't in
  `Devs:Monitors`, it is the system's plain low resolution. A Workbench on the default monitor says nothing in its mode ID
  about being promoted, so its `MonitorSpec` is looked at.
- **Two pictures in chip RAM**: converting one that is being shown gave short lines in wrong colours, as the monitor caught
  groups of 32 pixels with only some of their bitplanes written. Each picture has its own copy of what it holds, so still
  only the differences are converted. There is only one if less than 400 KB of chip RAM is free. Up to 0.22 there was
  also only one with less than 4.5 MB of fast RAM free, so an A1200 with 4 MB showed each picture unfinished for about three frames. **Up to 0.8 there was
  always only one**: `AllocScreenBuffer` with `SB_SCREEN_BITMAP` fails for a screen with a bitmap of our own (`SA_BitMap`),
  and the game went on without a word. The script command `check` tells how many there are and compares the bitplanes.
- **A view that doesn't change is kept** (`src/game/port/keepview.c`, option `keep_view`): the camera, the settings, the map around
  what was drawn and the objects there are compared with one frame earlier. If all is the same, the picture is copied back.
  Whatever changes by itself (static, stars, random numbers) must call `view_moves()`. The script command `keep 2` draws
  anyway and prints `KEPT VIEW IS WRONG` if there is a difference; `tools/monkey.py` does that all the time.
- **Plain walls only while moving** was in 0.12 and 0.13: 30% less time per frame on the CD32, window, turning, from 2 tiles on.
  Removed, as the switch distracted, and flickered when the player came to rest in small steps.
- **What drawing does besides drawing** has to happen for a kept view too: refilling a voice's sound buffers, the places of marked objects on
  the screen (the beam's end), the fill mode. 0.10 forgot these. `tools/monkey_same.py` plays random games with and without `keep_view`
  and compares all they print and show; `tests/play/voice.txt` counts gaps in a voice by the real clock.
- **Drawing straight into the screen** (`direct_start` in `frsetup.c`) never happened up to 0.9, because the screen's bitmap has the type
  `BMT_DEVICE`. Only with the sprite pointer now; `SHOCK_SPRITE=1` on the Mac or `sprite 1` in a script does the same.
- **Joining tiles isn't worth it**: 46 to 76 strips fewer of 540 to 1,050 in a frame, about 1%, as the light differs from tile to tile.
- **Planar panels neither**: only groups of 32 pixels that changed are converted, and all panels together cost 4 to 5 ms in a window.
- `tools/make_speed.py` writes the scripts of SpeedTest. Its first round is full screen, the same in all versions; the others are in a window.
  The one to publish starts from a new game (`package/public`), the private one from saved games, so only results of the same one compare.
- **Loading ahead** (`src/game/port/preload.c`): with 8 MB free, the creatures and doors of a level come with the level; with
  14 MB also all sounds and panels, and creatures stay in memory between levels.
- **The pointer can't leave the 3D view while a button is held**, as on the PC. The Mac source had that commented out (`input.c`).
- It starts from Workbench or a Shell, and moves to a stack of its own size. Problems are shown in a requester.
- Sound goes through `audio.device`: four channels, of which a spoken log takes two while it plays.

Where things are:

- `src/game` and `src/gamelib` are the Mac source with repairs. `src/game/port` replaces what the Mac did its own way, with
  the PC version as the example: menus, options, settings, input, screens, loading and saving.
- `src/amigagame` and `src/amiga` are for the Amiga, `src/host` for the Mac.
- `src/game/port/gameport.h` is included before every file of the game.
- `src/game/port/pcdata.c` turns the PC's packed, little-endian structs into ours, following the lists of field types in
  `pcsave.c`.
- **The Mac source leaves some names undefined that the PC version was built with.** `ELEVATOR_PACKRAT` is one: without it,
  elevators don't move. If something from the PC game does nothing, look for an `#ifdef` around it.

### Music

The game's music is in short pieces that `src/game/airupt.c` and `musicai.c` choose from by what happens, with layers of half a piece over
them. It can't be published, so the player's own machine converts it: `src/makemusic` reads the Sound Blaster version
(`THM*.XMI`, `THM*.BIN`, `CIT.OPL`), computes samples of its FM instruments, fits every piece into four channels, and writes
`data/thm*.mus`. Those aren't MODs: the format is in `src/music/musfile.h`, with times of 1/120 s, so that no theme's rhythm gets bent.

- Working out what fits took most of the time, so `src/makemusic/plans.h` has the results as numbers: how loud and slow the instruments
  are, which drum sample stands in for which, how much to shorten, and which samples can be made in a quicker way. It has no notes and no
  samples, and is of no use without the files. `tools/make_plans.py` writes it, and has to be run again when `convert.c` decides something
  differently. For files it doesn't know (a checksum), everything is worked out as before; `makemusic -n` does that always, and has to give
  the same files.

- The game does that itself when it starts and there are files that aren't converted yet (`src/game/port/makemus.c`), with a progress bar
  and ESC to skip. `makemusic` is the same as a program of its own, for development: it isn't in the archive. `makeall.c` is what both share, `-convert` lets a script see it.
- Most of the time goes into imitating the FM chip and into the filter behind it. `loops.s` has those two loops, and `loops.c` the same in C:
  the results have to be the same to the last bit, on all machines, which is also why `mathfn.h` has functions of its own (those of the
  C library need `mathieeedoubtrans.library` besides). Notes that several samples need are kept, up to 1.5 MB, also for the next tune.
- A piece always keeps all of its notes. A layer, such as the one for a creature nearby, sounds only where a voice is idle for at least 10 ticks. At first it had
  the fourth voice to itself, and as there is nearly always a creature near, a part of the tune was missing most of the time.
- `src/music/musplay.c` plays them, the same on the Mac and the Amiga. `src/amigagame/music.c` is Paula's side, in a software interrupt of
  `timer.device`; `src/game/port/mactune.c` loads the themes and stands between it and the game.
- Who gets a channel: speech first (0 and 1, nothing takes them), then effects, then the music on what is left.
- The low-pass filter is off while the game runs, and as it was afterwards.
- In scripts there is no music, as it uses random numbers and would change what happens, unless they say `music 1` and run in real time.
  `tools/play.py --music` takes the files from `build/music`, where `build/host/makemusic build/music` makes them from the game's.

### Cutscenes

`src/game/port/cutscene.c` plays the CD's movies for 320x200: `LOWINTR.RES` (118 s; `LOFRINTR.RES` and `LOGEINTR.RES` in French and
German), `LOWDETH.RES` (17 s) and `LOWEND.RES` (54 s). Without a file, the game goes on to what comes after it. The format is described
at the top of that file. How `CDSHOCK.EXE` uses them, and the same here:

- The numbers are 0 death, 1 intro, 2 ending; levels use them too. Running out of time on the station shows the death.
- The intro starts by itself only if there is no saved game. With sound it has no subtitles; the others always have them.
- Escape or a mouse button ends all but the ending, which goes on to the credits.
- Not the same: the PC game prefers `SVGA*.RES` (600x300) and falls back to the floppy version's `START1`, `DEATH` and `WIN1`. Both aren't
  supported.

Pictures at six moments of the intro are the PC game's to the pixel (`lowres_cutscenes 1` in `CYB.CFG`, no sound).
`tools/play.py --movies` adds the files: `cutscene.txt` (with `--save '' --saves /nonexistent`), `cutdeath.txt`, and `cutsound.txt` by the real clock.
On an emulated 68030 at `--speed real`, the death showed all 90 pictures and the ending 554 of 565, and the sound never broke off.
It needs 400 to 500 KB of memory while it plays, and is skipped without.

### Speed

`tools/profile.py --save SAVGAM03.DAT tests/play/prof.txt` turns around in a saved game on an emulated stock 68020 with
fast RAM and lists where the time goes. Full screen there: 1.72 s per frame at first, 0.92 s
after the first round, 0.81 s after the second, 0.69 s with wide pixels.

**On a real CD32 (TF330: 50 MHz 68030, 64 MB fast RAM) version 0.2 took 0.20 to 0.45 s**, 0.33 s in the same place, and 0.18 to
0.39 s with wide pixels. 64x64 textures gained nothing. Program and data are all in fast RAM. A long from fast RAM takes 160 ns
in a row, so burst mode seems to be off. The conversion to bitplanes was 17% of the time, far more than the emulator says. `tests/bench/main.c` times memory and a few instructions, to compare with real
machines.

- Version 0.19: **Mikael Kalms' chunky to planar for the 68030** (`c2p1x1_8_c5_030_2`, public domain, `c2p_run` in `c2p.c`) in the
  place of our own. Whole screen, all new, FS-UAE with exact cycles (`uae_cpu_cycle_exact=true`, `uae_cpu_multiplier=14`, 50 MHz; its writes to
  chip RAM are faster than the CD32's): 23.9 ms, before 29.3. Kalms measured 1.22 frames of 20 ms for 256 lines on a Blizzard 1230-IV at
  50 MHz, so 19 ms for 200. Akiko's 22.5 ms are nearly all bus time (24 of 32 accesses go to chip RAM or Akiko). As they are this close,
  the game times both at the start (`akiko_faster`): `use_akiko` 0 never, 1 the faster one, 2 always.
- The same collection has one that leaves two of the five passes to the blitter (`tests/bench/kalms_c3b1.s`), the way ADoom goes on a 68030: 40% less
  time for the processor, but the picture is ready about 20 ms later. Only in the test (`bench c2p`, the icon C2PTest).
- **Akiko stays the fastest on the CD32** (15 kHz screen): Akiko 23.9 ms, Kalms' routine 32.1, with the blitter 20.0 but
  ready only after 54.0. In a window: Akiko 19.7, processor 25.7. The game chose Akiko by itself. Not the 19 ms of the Blizzard: the times are about
  what the instructions (13 to 14 ms) and the memory accesses (14 ms) take one after the other, as if nothing went on during a write to chip RAM.
  That makes about 27 ms the least for the processor alone here. The blitter one isn't in the game: 4 ms less for a picture 30 ms later.
- Version 0.8: **Akiko**, the CD32's own chip for bitplanes (`convert_akiko` in `c2p.c`; `use_akiko` in `shock.cfg`).
  On the CD32 it does a full screen in 22.5 ms, against 41 ms by the processor, and it is right with the data cache on.
  `c2p_find_akiko` checks it at the start. FS-UAE's Akiko (`uae_cd32c2p=true`,
  `uae_chipset_compatible=-`) gives wrong results, so there the game falls back to the processor: only a real CD32 tests it.
  Where nearly all pixels change, the search for differences is skipped for six frames.
- Version 0.8, options that change the picture, both off at first (`frterr.c`, `frpipe.c`): `plain_distance` draws walls,
  floors and ceilings in one colour from so many tiles on, `draw_distance` leaves out tiles beyond and fades to black in the
  three before. Emulated 68020, turning, save 2 and save 0: 1182 and 1165 ms without, 1063 and 1142 with plain from 6,
  1055 and 1159 with draw distance 8, 832 and 937 with plain from 4 and draw distance 6.
- On the CD32, 0.7 takes 3 to 8% less time per frame than 0.5.1 (turning). Of its time, 39% is spans, 16% the bitplanes.
- Version 0.7, with the same pictures to the last pixel: 7% less time per frame on the emulated stock 68020 (save 0: 1245 to
  1163 ms, save 3: 909 to 849 ms, turning, 128x128). On the CD32, a scan of a floor or wall took 38 microseconds besides its
  pixels, and there are about 900 in a frame: the code didn't fit the 256 bytes of instruction cache, and every long fetched
  costs 124 ns there. So `fl8_scan_floor` and `fl8_scan_wall_1d` (`span.c`) do whole surfaces in little code. The C versions
  in `fl8lf.c` and `fl8lw.c` are for the 68060 and the Mac, with the same results. Sprites are unpacked once
  (`rsdcvt.c`, 128 KB, with 5 MB free or more), and the 3D view is drawn straight into `shock_screen` (`direct_start` in
  `frsetup.c`) unless an effect needs it in one piece.
- `tools/profile_groups.py` adds a profile up by folder or file.
- Assembly: the lit wall and floor spans, and those of surfaces at an angle (`src/2d/flat8/span.c`), chunky to planar (`src/amiga/c2p.c`), 64-bit
  multiply and divide on the 020 build (`src/fix/fixops.h`). The C beside it gives the same pixels, and the tests compare.
- Only the parts of the screen that changed are converted. The loop has to fit the 256 bytes of a 68030's instruction
  cache, and does other work while a write to chip RAM is under way. The speed test times it against the one before
  (`tests/bench/c2p_old.c`), with and without burst mode.
- Spans run in stretches of constant light, unrolled. The object scan of the hidden pickup view goes by runs of one color.
- Overlay bitmaps are drawn four pixels at a time. `fix_inverse` replaces `fix_div` in the scanline setup.
- Tried without gain: `-Os`, no alignment, skipping the hidden view when no object is near (one nearly always is).
- The object under the crosshair was asked "can this be named?" for every pixel; now once per object.
- A letter with a shadow was drawn 9 times; now twice.
- GCC doesn't define `__mc68020__` with `-mtune=68030`: test for `__mc68000__` and `__mc68060__`.
- FS-UAE doesn't always set the V flag when `divs.l` overflows, so the code checks beforehand.

## Game tests

- `tools/play.py` runs a script of `tests/play` on the Mac and on emulated Amigas and compares the pictures and
  positions, which have to be identical. The commands are listed in `src/game/port/script.c`.
- **A run can stop for good without the game being wrong**: in about 1 of 100 runs FS-UAE's shared folder forgets to wake the
  program that asked for a file. Seen with a watcher inside the game: it waited for the DOS reply signal (0x100), and went on with
  the right pictures as soon as another process touched the folder. `play_all.py` tries such a run once more and says so.
  Checked again on 28 December 2026 by loading new games and levels over and over: 3 stops in 714 rounds from the shared folder, none in some
  2,700 rounds from `RAM:` with the same program. One run of the tour stood still for minutes and then went on by itself.
- Emulator windows open behind the others and never take the focus (`SDL_MAC_BACKGROUND_APP`); `SHOCK_HIDDEN=1` shows none.
- `tools/play_all.py` does that for all scripts, and then `tools/live.py`, which plays in real time through the Amiga's
  own keyboard and mouse input (`tests/typer`), from a Shell or Workbench. Its pictures include the sprites, read from the
  copper list. Moving the Mac's mouse over the emulator's window disturbs it.
- **They were made with one set of eight saved games**, which can't be published. Each has to be the same on the Mac and on the
  Amigas with any saves, but `panels`, `log` and `sound` press things at certain places, so with other saves they may test less.
  `grid` and `lever` need a save of their own (`local.cfg.example`), and are skipped without it.
- `tools/package.py` packs a release, and with `--private` also the game's data and saved games for a machine of your
  own (`package/` has the icons' drawings and the texts). SpeedTest writes `speed.txt` and `turning.prof`; decode that with
  `tools/profile.py --file` and the program with symbols that `package.py` keeps for each version in `build/package`.
  `tools/wb.py` unpacks an archive on an emulated Workbench 3.1 and clicks the icons (`tests/wb`).
- `tools/nodata.py` looks for pieces of the game's data in all that git would publish. Run it before pushing.
- **The tour of all levels** (`tools/make_tour.py`, `src/game/port/tour.c`): three scenes on each of the 16 levels, cyberspace included.
  In each it looks around, walks a few corners or fights, by keys and mouse, starting from new games, so it needs no saved games. A
  scene fails if the player doesn't get there or nothing is hit. `tools/tour.py --on host --on 68030 --on 68060` plays it at fixed
  steps and compares all (a minute); `--keep` checks the kept view. `tools/tour_scout.py` finds places for scenes and
  tries them out, some 500 of them.
- `tools/package.py --tour` makes only `SystemShock-Tour.lha`, the tour in real time for an Amiga, with an icon. It has no game data
  and no saved games, and a program of its own, `SystemShockTour`. It writes `tour.txt`, with the time per frame of each scene.
  In real time, the title stays (at least 2 s) until the 3D view is there, reading from disk doesn't count (`ResLoading`), and nothing
  is loaded ahead (`preload_off`). To look around, the player turns by time (`sweep`), so that a slow machine shows more than a few frames.
  Every scene fails if the view turns faster than 280 degrees a second (`check_view`): in cyberspace the player's `alpha` is part of a
  quaternion, which 0.15 took for an angle.
  Before each scene, `fresh` makes the player new (`init_player`, after ending what is active) and `give` fills the inventory by `KIT` in
  `make_tour.py`: about what one would have found by that level, from the objects in the game's own maps. In 0.15 and 0.16 radiation
  poisoning stayed from scene to scene, as only a new game had reset the player and there was just one. `check_fresh` fails a scene for that.
- `tools/film.py` films the tour on an emulated Amiga, with its title cards and the emulator's sound: the video of the releases.
- `tools/make_shots.py` makes eight saved games and takes the README's pictures from them, the same on every machine. The game doesn't
  save in cyberspace and crashes when it loads a game saved there, so two of them stand at a terminal.
- `tools/clips.py` films the tour with the Mac build (`SHOCK_FILM`) as 48 videos and one of all, in `build/clips`. They run at 28
  frames per second, more than a real Amiga does, and show the game's own art.
- `tools/monkey.py` plays at random on the Mac build, with AddressSanitizer looking for bad memory accesses.

## Toolchain

`toolchain/m68k-amigaos-gcc-16.2` is the ready-made Apple Silicon package of
[AmigaPorts m68k-amigaos-gcc](https://github.com/AmigaPorts/m68k-amigaos-gcc), release **v16.2-rc29**,
file `m68k-amigaos-gcc-16.2-rc29-arm64-darwin.tar.xz`,
SHA-256 `332626fd012d3a128065092df4342e40d12d4248eda0f0d7bc8095f8ca75d7d2`. Delete the folder to uninstall.
It is a release candidate: stay on this version unless there is a reason to move, and rebuild everything after a change.

- GCC because the physics library (EDMS) is C++, which vbcc doesn't compile.
- vasm (Motorola syntax) is in the same package and is the assembler for `.s` files. CodeWarrior's inline
  assembly in the Mac source needs converting; its instruction syntax is close to vasm's.
- C library: libnix (`-mcrt=nix20`), used for both compiling and linking.
- `020` build: `-m68020 -mtune=68030`. `060` build: `-m68060`. Neither uses an FPU.

- **GCC 16.2 gets some signed 64-bit divisions by 2, 4 and so on wrong**: it makes the mask of the sign in the register that still
  holds the low half of the number. Seen in `tour.c` only, on both builds; the Mac was right. `tools/check_signmask.py build/020 build/060`
  looks for it in all the assembly; `make` runs it. Divide 32-bit numbers instead.

## Things to know

- **`make` checks the 060 build** for 64-bit multiply and divide, `movep`, `cas2`, `chk2` and `cmp2`
  (`tools/check060.py`). It reads GCC's assembly for what GCC compiled, and disassembles the rest. That is why every
  object file has a `.s` next to it.
- **FS-UAE quietly runs those instructions on a 68060 by default.** `amiga_run.py` sets
  `uae_cpu_no_unimplemented=true`, so they crash instead.
- **AGA is off until `SetPatch` runs** (or a program calls `SetChipRev`). `amiga_run.py` runs `SetPatch` from the
  Workbench disk. A CD32 or a bare boot disk has no `SetPatch`, so the game should not assume it.
- Without a `68060.library`, Kickstart reports a 68060 as a 68040. Don't detect the 060 by `AttnFlags` alone.
- A crash or hang shows up as "no exit code" after the timeout. Output that was still buffered is lost.
- Emulated speed says nothing reliable about real machines.
- ROM and Workbench paths are set in `local.cfg`. Never publish those files.
