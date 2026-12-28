/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the game asks of the machine that it runs on. */
#ifndef PLATFORM_H
#define PLATFORM_H

#define SCREEN_W 320
#define SCREEN_H 200

/* The game draws here: one byte per pixel. */
extern uchar shock_screen[SCREEN_W * SCREEN_H];

/* Show shock_screen, in the colours of grd_memory_pal. */
void platform_show(void);

/* Hand over what happened on the keyboard and the mouse since the last call, with
   kb_put and mouse_put. */
void platform_poll(void);

/* Only its colours: grd_memory_pal has changed. */
void platform_palette(void);

/* Tells the player why the game can't go on. */
void platform_complain(const char *text);

/* How much memory is free, in bytes. */
long platform_memory(void);

/* On the Amiga: display_test, or display_check if what is -1. */
void platform_test(int what, int seconds);

/* Time since the start, in 280ths of a second. */
long platform_ticks(void);

/* For kb_put: which keys are held together with the one that is pressed. */
#define KB_MOD_CTRL  0x01
#define KB_MOD_SHIFT 0x02
#define KB_MOD_ALT   0x08

/* code: the number of the key on a Mac keyboard, which is what the game's tables hold.
   ascii: the character with shift but without ctrl and alt, or a KEY_ from keydefs.h. */
void kb_put(uchar code, bool down, uchar ascii, uchar mods);

/* The mouse is at x, y now. buttons: 1 left, 2 right. */
void mouse_put(short x, short y, uchar buttons);
/* When what mouse_put tells happened, as platform_ticks. 0: now. */
extern ulong mouse_put_time;

/* The game has moved the mouse, this far, and keeps it inside these limits. */
void platform_mouse(int dx, int dy, int min_x, int min_y, int max_x, int max_y);

/* TRUE: the platform shows the pointer, so the game must not draw it. */
extern bool mouse_sprite;

#endif
