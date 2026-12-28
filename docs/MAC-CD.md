# The Mac retail CD

Checked 2026-12-26. The CD's image is HFS, version 1.0, with a read-me dated 11-14-95.
Extracted to `build/maccd`. **That is game data: don't publish it.**

```
python3 tools/mac_cd.py extract System_Shock_Mac.img build/maccd
python3 tools/mac_installer.py extract "build/maccd/SS Installer" build/maccd/installed
python3 tools/mac_compare.py      # game resources against the PC's (add -v for every difference)
python3 tools/mac_archive.py      # maps and objects: our conversion against the Mac's own
```

On the CD itself: archive, palettes, `objart`, films, audio logs and barks (QuickTime). The other game files and the
program are inside `SS Installer`, a "Smaller Installer" that nothing else here unpacks. All its files pass their checksums.

## Compared with the PC CD version (shared by `SSHOCK.EXE` and `CDSHOCK.EXE`)

- **Maps and objects: our conversion is right.** The Mac's `archive.data` has the same 834 resources, already in
  big-endian order with 2-byte alignment, which is also the Amiga's. Converted with the field lists of
  `src/game/port/pcsave.c`, the PC's come out the same, for all 16 levels. One value differs on purpose: the event
  queue holds 128 on the Mac and 64 on the PC.
  - Many `default` objects, and all paths, are zeros, so they prove little.
  - Not covered: the player (`4001`, all zeros in a new game) and queued events (all queues are empty).
  - Field lists for parts that `pcsave.c` doesn't load yet also match: see `layouts()` in `tools/mac_archive.py`.
- **Textures, sprites, fonts, palettes, text, sounds:** the same, apart from
  - 41 resources (324 images) of panel, inventory and cursor art, redrawn for 640x480;
  - 4 messages that say "press space" instead of "right click";
  - 7 textures with black (0) as color 255 or small retouches. In `4c`, 95 of the 16x16 textures sit one byte off
    from where the table says, so there the PC's file is the sound one;
  - run lengths in packed images, which the Mac stores big-endian. `rsdunpack.c` reads the PC's order, as it should;
  - sound headers. The samples are identical;
  - sound `125`, which the Mac lacks.
- **3D objects** are still in PC order on the Mac, so the CD says nothing about `3d/objconv.c`.
- `OBJPROP.DAT`, `TEXTPROP.DAT`, `IPAL.DAT`, `SHADTABL.DAT` and `BWTABL.DAT` are in the Mac program, byte for byte the same.
- Films and logs are QuickTime instead of LG's formats. Same 118 logs and 107 barks. No French or German.

## What the Mac program expects

- It is PowerPC only: the 68k code in the source did not ship in it.
- The source has dropped the checks for old versions. It reads every part of a level, so it wants `ARCHIVE.DAT` and
  saved games of "misc version" 13, which the PC CD version has.
- The original floppy release (`shockflp`, not the CD's `SSHOCK.EXE`) has 11. It lacks the last three parts of each level (`51` to `53`: running animations and height
  semaphores), 4 sounds (`138` to `13b`), text `46` and fonts `730` to `735`.
- Code that calls `ss_noscale_bitmap` or `draw_hires_...` counts on the 640x480 art. At 320x200 the PC art fits
  there; for a 640x480 mode with PC art these places need scaling.

## Recommendation

The port follows this.

1. Support the data of the **PC CD version** first, including its saved games.
2. Make the PC floppy version a later extra: start the missing parts empty, and check what else version 11 changes.
3. Don't support the Mac's files as input. The game content is the same, and players would need to unpack resource
   forks. Use them as a test, and perhaps later for the 640x480 panel art.
