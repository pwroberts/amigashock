/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Keys and mouse from the game's window. A software interrupt takes them the moment they
   happen, and moves the pointer, however busy the game is. */
#ifndef AMIGA_RAWINPUT_H
#define AMIGA_RAWINPUT_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
   enum { INPUT_NONE, INPUT_KEY, INPUT_MOVE, INPUT_BUTTONS } type;
   uint8_t code;           /* the Amiga's number of the key, without the up bit */
   uint8_t down;
   uint8_t ascii;          /* with shift, but without ctrl and alt; 0: no character */
   uint8_t shift, ctrl, alt;
   int16_t x, y;           /* where the mouse was */
   uint8_t buttons;        /* 1 left, 2 right */
   uint32_t time;          /* when, by display_time */
} input_event;

/* After display_open. follow: the mouse is where the system's own pointer is. */
bool input_open(bool follow);
void input_close(void);

/* FALSE if nothing has happened. */
bool input_next(input_event *e);

/* The program has put the mouse elsewhere, this far from where it was, and keeps it inside these limits. */
void input_mouse(int dx, int dy, int min_x, int min_y, int max_x, int max_y);

#endif
