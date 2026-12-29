/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Chunky to planar: from one byte per pixel to eight bitplanes. */

#ifndef C2P_H
#define C2P_H

#include <stdint.h>
#include <stdbool.h>

#define C2P_W 320
#define C2P_LINES 200
#define C2P_PLANE (C2P_W / 8 * C2P_LINES)      /* bytes of a bitplane */

/* pixels: C2P_W x C2P_LINES. planes: the eight bitplanes, one right after the other.
   last: C2P_LAST bytes that belong to these planes, to know what they hold, so that only what differs is
   converted; at first all 0, as the planes. Or NULL. The pixels start at a multiple of 4. */
#define C2P_LAST (C2P_W * C2P_LINES + C2P_LINES / 8)
void c2p(const uint8_t *pixels, uint8_t *planes, uint8_t *last);

/* Use the CD32's own chip from now on, if there is one that works and it is faster than the processor here,
   or always: says whether. planes: chip RAM that is all 0, and stays so. */
bool c2p_find_akiko(uint8_t *planes, bool always);

/* What that measured for 80 groups of 32 pixels, in ticks of the EClock. 0 if it didn't. */
void c2p_times(unsigned long *cpu, unsigned long *chip);

/* For tests: turns that off, or on again if it works. Returns how it was. */
bool c2p_use_akiko(bool use);

#endif
