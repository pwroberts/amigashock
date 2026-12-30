# System Shock for the Amiga

A native port of [System Shock](https://en.wikipedia.org/wiki/System_Shock) (Looking Glass, 1994) to 68k Amigas, made with Claude, and based on the [Mac source](https://github.com/NightDive-Studio/shockmac) released by Night Dive Studios.

Important things to know:

- **You need your own copy of the original game to play** - the game data is not included in the Mac source release. Either the 1994 PC CD-ROM version or the 2015 Enhanced Edition from Steam (not the 2023 full remake) will work. 
- **You need a 68060 (or an emulator) to run the game _reasonably well_**. It's probably quite playable on a 68040, but I don't have one, so I haven't tested it - the fastest real Amiga I have is a 50MHz 68030, where it's _barely_ playable (~2-7 fps) with reduced graphics detail. It will *run* on an unaccelerated A1200 with 4MB Fast RAM, but it will be a slideshow. AGA is required - OCS/ECS and RTG are not currently supported.
- This isn't an "enhanced edition" with modern controls, etc. - the intent is more like "what if 68K Amigas had hung on a bit longer and Looking Glass had released an Amiga port of Shock in 1995?" If you want creature comforts like modern mouselook, play the Enhanced Edition on Steam 😅 Where controls or game balance diverged between PC and Mac versions, we tried to follow the PC version, because that will always be the canonical version for me :-)
- This is an unofficial project, not made or supported by Night Dive Studios.

## Screenshots (emulated)

| ![Research](docs/screenshots/science.png) | ![A maintenance robot, Research](docs/screenshots/repair-bot.png) | ![Cyborg warriors, Storage](docs/screenshots/cyborgs.png) |
|:---:|:---:|:---:|
| Research | A maintenance robot, Research | Cyborg warriors, Storage |
| ![Beta grove](docs/screenshots/grove.png) | ![A fight in a grove](docs/screenshots/grove-fight.png) | ![A mutated cyborg on the bridge](docs/screenshots/bridge-fight.png) |
| Beta grove | A fight in a grove | A mutated cyborg on the bridge |
| ![Cyberspace](docs/screenshots/cyberspace.png) | ![Cyberdogs](docs/screenshots/cyberspace-fight.png) | ![The full-screen map](docs/screenshots/map.png) |
| Cyberspace | Cyberdogs | The full-screen map |

## Videos

A tour of all levels and groves, plus cyberspace:

<a href="https://youtu.be/6ecX4AouiGw"><img src="https://i.ytimg.com/vi/6ecX4AouiGw/hqdefault.jpg" width="49%" alt="Watch the emulator tour on YouTube"></a><br>
[FS-UAE emulator, max speed/full frame rate](https://youtu.be/6ecX4AouiGw) ([download](https://github.com/pwroberts/amigashock/releases/download/v0.22/SystemShock-Amiga-tour-0.22.mp4))

<a href="https://youtu.be/h-j6Af6yvwg"><img src="https://i.ytimg.com/vi/h-j6Af6yvwg/hqdefault.jpg" width="49%" alt="Watch the CD32 tour on YouTube"></a><br>
[Analog capture from real CD32 with TF330 (50MHz 68030)](https://youtu.be/h-j6Af6yvwg) ([download](https://github.com/pwroberts/amigashock/releases/download/v0.22/SystemShock-CD32-tour-0.22.mp4)) - the frame rate sucks, but I wanted to show the game running on a real Amiga, and this is the highest spec I have :-)

## State

Consider this a beta version. The whole game is there, with all levels, cyberspace, sound effects, cutscenes, spoken logs and saved games (compatible with the PC CD-ROM version), but no-one has played it through from start to end yet. **Music is not yet implemented.**

## System requirements

Bare minimum:

- 50MHz 68030, AGA, Kickstart 3.0, 4 MB Fast RAM
  - The game will launch on an unaccelerated A1200 with 4MB Fast RAM, but it will be
    unplayably slow. (Bear in mind that the PC version specifies a 486
    minimum and really needs a Pentium to play well!)
- 25 MB hard drive space
- The PC CD-ROM version or the Enhanced Edition of System Shock, for the
  game data

Playable-ish:

- 25MHz 68040 (probably... TBC)

Recommended:

- 50MHz 68060, 16MB Fast RAM
- ~100 MB hard drive space for the English cutscenes and audiologs
  (or about 315 MB if you just copy everything)

## Install

See [package/README.txt](package/README.txt) for installation instructions (included in the binary releases).

## Build

On a Mac with Apple Silicon, with Xcode's command line tools:

1. Get `m68k-amigaos-gcc-16.2-rc29-arm64-darwin.tar.xz` from
   [AmigaPorts/m68k-amigaos-gcc](https://github.com/AmigaPorts/m68k-amigaos-gcc/releases/tag/v16.2-rc29), and unpack it as
   `toolchain/m68k-amigaos-gcc-16.2`. (Other systems have packages there too, but only this one was tried.)
2. `make` builds `build/020/shock.exe`, `build/060/shock.exe`, and a version without a window for tests on the Mac,
   `build/host/shock`.

`tools/package.py` packages a release, and needs `rsvg-convert` (librsvg) for the icons.

## Repo layout

- `src/` is the Amiga version. It began as the output of `tools/import_mac.py`, which turns the Mac source into files
  for today's compilers. That is a commit of its own, so `git log -- src` and `git diff` from there show all that the port changed.
- `ShockMac/`, `ShockMac.sit` and [README-ShockMac.md](README-ShockMac.md) are Night Dive's release, unchanged.
- [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md): how the port works, the tests, and what was tried for speed.
- [docs/CRASHES.md](docs/CRASHES.md): every crash found and its cause, many of them in the original source.
- [docs/MAC-CD.md](docs/MAC-CD.md) and [docs/LOW-SPEC-DATA.md](docs/LOW-SPEC-DATA.md): the data of the different versions.

## Future work

- Music (either 4ch MOD conversions or 8-bit PCM recordings of the original MIDI)
- OCS/ECS support for A500, A2000 etc. with 68030+ accelerators
- Maybe RTG support for PiStorm
- Playtest start-to-finish on real hardware (I need to buy a 68060 card first!)

Out of scope: Higher resolution modes, modern creature comforts. Play one of the many other versions of the game :-)

## License

[GNU General Public License](LICENSE), version 3 or (at your option) any later version, like the Mac source.

- Mac source: Copyright (C) 2015-2018 Night Dive Studios, LLC.
- Modified for the Amiga from December 2026 on.

Screenshots and videos show the original game's art, which this repository's license doesn't cover.

**Please don't add game data** to issues or pull requests. That includes saved games, which contain the maps of the levels.
