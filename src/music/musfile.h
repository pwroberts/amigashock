/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game's music as Paula can play it: made by convert.c from a theme's MIDI and FM instruments, played by musplay.c.
   The files are only written on the player's machine, from their own copy of the game.

   All numbers are big-endian. A header, the theme's table (THMn.BIN), the samples' and the sequences' directories,
   the events of all sequences, and the samples. */
#ifndef MUSFILE_H
#define MUSFILE_H

#define MUS_MAGIC   0x53534d55L  /* "SSMU" */
#define MUS_VERSION 1            /* one more whenever the converter gives something else */
#define MUS_TABLE   408          /* the 405 bytes of THMn.BIN, and 3 zeros */
#define MUS_HEADER  20           /* magic, version, samples, sequences, 0, events, bytes of samples */
#define MUS_SAMPLE  12           /* offset, length, start of the loop, its length (0: none); the last three in words; 0 */
#define MUS_SEQ     12           /* first event, number of them, length in ticks, channels, 0 */
#define MUS_EVENT   8            /* time, kind and voice, sample, period, volume, release */

#define MUS_RATE    120          /* ticks in a second, as in an XMI file */
#define MUS_VOICES  4            /* of a sequence, the most important one first */

enum { MUS_NOTE, MUS_CHANGE, MUS_RELEASE };        /* CHANGE: period and volume. RELEASE: fades, by release/4 a tick */

#endif
