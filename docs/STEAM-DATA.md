# The Steam versions' data

Checked 2026-12-28 with copies of both, System Shock: Classic and the Enhanced Edition.
**Both have the PC CD version's data, and both work.** That is game data: don't publish it.

- **Classic:** `SSHOCK/DATA` has all files in one folder: the CD's `CDROM/DATA` with `HD/DATA` copied over it. All byte for byte
  the same. `CD/SYSTEMSHOCK.BIN` is the same image as a retail CD.
- **Enhanced Edition:** `sshock.kpf` is an ordinary zip file. The files are in `res/pc/hd/data` and `res/pc/cdrom/data`, with
  names in small letters, and the same as the CD's. Only `MFDFRN.RES` and `MFDGER.RES` are missing (panel art in French and German).
  Its additions (`mac_*`, `original.*`, `ambrtabl.dat`, `splash*.dat`, `res/enhanced`) aren't needed.

## Two files are on the CD twice, and differ

| | `HD/DATA` | `CDROM/DATA` | The PC game reads |
|---|---|---|---|
| `INTRO.RES` | Continue screen of 320x320, not packed | the same picture in 320x200, packed | HD |
| `OBJPROP.DAT` | full charge costs: blaster 20, ion rifle 30, stungun 15, plasma rifle 50; attack range: flier 15, cyborg warrior 9 | 25, 50, 30, 130; 6, 6 | HD |

The PC game looks in its own `DATA` before the CD, so HD's should win: copy `CDROM/DATA` first, then `HD/DATA` over it.
The Mac program has the `CDROM` values.

## What changed in the port (after 0.14)

- HD's `INTRO.RES` made the Continue screen draw from memory that was already free (`CRASHES.md`). 0.14 and before have this bug.
- Without `MFDFRN.RES` or `MFDGER.RES`, choosing French or German ended the game. Now the panels keep the English art.

Tested with both sets: the tour of all 16 levels on the Mac and emulated (Classic on a 68030, Enhanced on a 68060), the
Continue screen with 4 MB of fast RAM, and all three languages on the Mac. Not on a real Amiga.
