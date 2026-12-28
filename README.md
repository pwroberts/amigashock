# System Shock for the Amiga

A native port of [System Shock](https://en.wikipedia.org/wiki/System_Shock) (Looking Glass, 1994) to Amigas with a 68020 or
better and AGA. It is made from the [source of the Mac version](https://github.com/NightDive-Studio/shockmac) that
Night Dive Studios released, and this repository is a fork of that.

**You need your own copy of the game**, the PC CD version. Its data isn't here, and isn't covered by this license.
This is an unofficial project, not made or supported by Night Dive Studios, who own System Shock.

## State

It is a test version. The whole game is there, with cyberspace, sound effects, spoken logs and saved games
(those of the PC CD version load too), but it hasn't been played through from start to end yet. **Not there yet: music and the cutscenes.**

- Needs AGA, Kickstart 3.0 and 4 MB of fast RAM. No FPU or MMU. Starts from Workbench or a Shell.
- On a CD32 with a 50 MHz 68030, it makes roughly 1 to 5 frames per second in full screen, and 4 to 9 in the smaller view.
- There is a program for the 68020 to 68040, and one for the 68060, which has only been tried on an emulator.

How to install and play it is in [package/README.txt](package/README.txt), which is also in each release.

## Build

On a Mac with Apple silicon, with Xcode's command line tools:

1. Get `m68k-amigaos-gcc-16.2-rc29-arm64-darwin.tar.xz` from
   [AmigaPorts/m68k-amigaos-gcc](https://github.com/AmigaPorts/m68k-amigaos-gcc/releases/tag/v16.2-rc29), and unpack it as
   `toolchain/m68k-amigaos-gcc-16.2`. (Other systems have packages there too, but only this one was tried.)
2. `make` builds `build/020/shock.exe`, `build/060/shock.exe`, and a version without a window for tests on the Mac,
   `build/host/shock`.

`tools/package.py` makes the archive of a release, and needs `rsvg-convert` (librsvg) for the icons. `SOURCE.txt` in each
archive names the commit it was made from. That commit gives the same programs again, byte for byte.

## Where things are

- `src/` is the Amiga version. It began as the output of `tools/import_mac.py`, which turns the Mac source into files
  for today's compilers. That is a commit of its own, so `git log -- src` and `git diff` from there show all that the port changed.
- `ShockMac/`, `ShockMac.sit` and [README-ShockMac.md](README-ShockMac.md) are Night Dive's release, unchanged.
- [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md): how the port works, the tests, and what was tried for speed.
- [docs/CRASHES.md](docs/CRASHES.md): every crash found and its cause, many of them in the original source.
- [docs/MAC-CD.md](docs/MAC-CD.md) and [docs/LOW-SPEC-DATA.md](docs/LOW-SPEC-DATA.md): the data of the different versions.

The port was written with Claude, Anthropic's AI model, directed and tested on real hardware by Paul Roberts.

## License

[GNU General Public License](LICENSE), version 3 or (at your option) any later version, like the Mac source.

- The Mac source: Copyright (C) 2015-2018 Night Dive Studios, LLC.
- Changed for the Amiga from December 2026 on.

**Please don't add game data** to issues or pull requests. That includes saved games, which contain the maps of the levels.
`tools/nodata.py` checks for it.
