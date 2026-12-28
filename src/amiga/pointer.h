/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The mouse pointer: a pair of hardware sprites, in 15 colours and up to 64 pixels wide. */
#ifndef AMIGA_POINTER_H
#define AMIGA_POINTER_H

#include <stdint.h>
#include <stdbool.h>

#define POINTER_W 64
#define POINTER_H 64

/* For the display's screen. Returns how many colours a pointer can have: 15, or 3 where there
   is only time for the operating system's own sprite, or 0 if there are no sprites. */
int pointer_open(void);
void pointer_close(void);

/* pixels: h rows of POINTER_W, 0 to 15 (or 3), where 0 is transparent and the others are the colours
   from 16 * bank in the screen's palette. The hot spot is at hot_x, hot_y. FALSE: no memory,
   and no pointer. NULL for pixels hides the pointer. */
bool pointer_shape(const uint8_t *pixels, int h, int hot_x, int hot_y, int bank);

/* Where the mouse is, on the screen. The system moves its own sprite itself. An interrupt may call it. */
void pointer_move(int x, int y);

/* While another window has the input. An interrupt may call it. */
void pointer_away(bool away);

#endif
