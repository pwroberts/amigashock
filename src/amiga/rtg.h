/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game's picture on a graphics card, through the functions of CyberGraphX, which Picasso96 has too.
   For display.c only. */

#ifndef AMIGA_RTG_H
#define AMIGA_RTG_H

#include <stdbool.h>
#include <stdint.h>

/* Whether such a system is running. Loads nothing from disk if it isn't. */
bool rtg_there(void);

/* Whether the Workbench is on a graphics card. */
bool rtg_workbench(void);

/* A screen in the mode that suits the picture best, or NULL. width: only modes of that width, or 0 for any. */
struct Screen *rtg_open(int width);
void rtg_close(void);

void rtg_show(const uint8_t *pixels);

/* After a new palette. With more than 256 colours the picture has to be drawn again for it to show. */
void rtg_palette_changed(void);

/* Reads the shown picture back, at its size without scaling. */
void rtg_read(uint8_t *pixels);

/* See display_check: from now on compares each shown picture with what it should be; false prints the result. */
void rtg_check(bool on);

#endif
