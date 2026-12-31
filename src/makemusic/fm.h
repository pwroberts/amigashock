/* SPDX-License-Identifier: GPL-3.0-or-later */
/* One voice of the OPL3, the Sound Blaster's FM chip, from its documented behaviour. */
#ifndef FM_H
#define FM_H

#define FM_RATE 49716

/* Adds a note to out, held for all of it. patch is an instrument of the game's CIT.OPL (14 or 25 bytes).
   coarse: 0 for all samples of the chip, 1 for every other one, 2 for every fourth: less work, but nearly right only for
   sounds without much treble. n counts what is written. */
void fm_note(const unsigned char *patch, int note, long n, int *out, int coarse);
/* How long it takes to fall silent once it is let go, in ms: to a thirtieth of its level. */
int fm_release(const unsigned char *patch);

#endif
