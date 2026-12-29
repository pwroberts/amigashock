# 64x64 textures and text-only logs

Looked into on 2026-12-26, before both were built. It says what the data allows; the port now does both.

**No other data set is needed.** On the CD, `SSHOCK.EXE` (the bug-fixed floppy version, 4 MB) and `CDSHOCK.EXE`
(8 MB) share the same data files. `TEXTURE.RES` holds every texture at 128, 64, 32 and 16 pixels, and `CYBSTRNG.RES`
the text of all 118 logs and the barks. The difference is what the program loads. The CD's read-me says `SSHOCK`
uses only the small textures when under about 4.5 MB is free, and that `CDSHOCK` always uses the 128s.

The levels are complete too: there is one `ARCHIVE.DAT`, which both programs open.

The original floppy release (`shockflp`) is different: older levels (12 of 16 maps differ slightly, 7 levels have 1 to 4
fewer objects, 6 have changed triggers), and other pixels in 242 of its 273 64x64
textures. There is no reason to take textures from it.

## Textures

- Saves **884,736 bytes (864 KB) of RAM**: 54 textures per level at 128x128. The smaller sizes, 290,304 bytes, are
  always loaded.
- The switch exists: `load_textures()` skips the 128s when `start_mem < EXTRA_TMAP_THRESHOLD` (2,440,000).
- To do: `tmap_big_buffer` is a static array, so it takes the memory either way. It must be allocated only when used.
  `GAMEREND.C` also borrows it for SHODAN's face in the high-resolution modes, and `start_mem` controls other things
  too (keeping object art in memory, blending), so a separate switch is better.
- On disk, leaving the 128s out would save 4.5 of `TEXTURE.RES`'s 6.1 MB, but needs a tool to make a smaller file.
- Picture: tried on the Mac with a private copy of the `view` program, `start_mem` 0. In four saved games 4 to 17% of
  the pixels changed, all where a wall is close. Distant walls use the small sizes anyway.
- Speed: not measured. The number of pixels drawn is the same, so don't expect much.

## Logs

- Text only is an existing setting (`audiolog_setting` 0), and the game also shows the text when a log can't be played.
- Saves 61.7 MB on disk for English (`CITALOG.RES` 52.7, `CITBARK.RES` 9.0), plus the memory and time for playing them.
- To do: nothing until speech is added; then keep it optional.

## Also noticed

`OBJPROP.DAT` exists twice on the CD, with 8 bytes different: in `HD/DATA` (what the installer copies) and in
`CDROM/DATA`. This was looked at with the second, and the Mac program contains the same one. The PC game reads the first (`STEAM-DATA.md`).
