/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Chunky to planar: from one byte per pixel to eight bitplanes. */

#ifndef C2P_OLD_H
#define C2P_OLD_H

#include <stddef.h>
#include <stdint.h>

/* w: multiple of 32. Rows are given in bytes. Works in either byte order, for tests.
   last: a copy of the pixels that the planes hold, w * h bytes, or NULL. Only what differs
   from it is converted, and it is brought up to date. */
void c2p_8(const uint8_t *pixels, int row, uint8_t *const planes[8], int plane_row, int w, int h, uint32_t *last);

#endif
