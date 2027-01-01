/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game's 320 x 200 picture on an Amiga screen in 256 colours. */

#ifndef AMIGA_DISPLAY_H
#define AMIGA_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#define DISPLAY_W 320
#define DISPLAY_H 200

/* rtg: use a graphics card (Picasso96 or CyberGraphX): 0 never, 1 if the Workbench is on one or there is no AGA,
   2 whenever there is one. rtg_width: only its modes of that width, or 0. The rest is about AGA only.
   Opens a screen of the operating system, with 60 Hz, where 200 lines fill the monitor, or 50 Hz
   for pal. It is doubled (31 kHz) if the Workbench is, unless tv asks for 15 kHz. If there is no
   driver for such a monitor, it is the system's normal low resolution. Returns 0, or a text saying
   what went wrong. akiko: the CD32's chip for bitplanes: 0 never, 1 if it is faster, 2 always. */
const char *display_open(bool tv, bool pal, int akiko, int rtg, int rtg_width);
void display_close(void);

/* Whether that is a graphics card's screen. It has no sprites of the chipset. */
bool display_card(void);

/* The screen's window, which gets the input. */
struct Window *display_window(void);

/* The system's pointer while the window has the input, an object of POINTERCLASS; NULL: nothing. */
void display_pointer(void *object);

/* How many of the 8 sprites the chipset still has time to read on this screen. The bitplanes of
   a doubled screen leave only the first. */
int display_sprites(void);

/* pal: 256 times red, green, blue, 0 to 255. */
void display_palette(const uint8_t *pal);

/* Converts the picture to bitplanes, in the screen's chip RAM. One byte per pixel,
   DISPLAY_W per line, at a multiple of 4. With memory to spare there are two pictures in chip
   RAM, and the monitor never shows one that is being converted. */
void display_show(const uint8_t *pixels);

/* For finding out why a real monitor shows short lines now and then. display_check: from now on, compares what
   is in chip RAM with what should be there, and sees whether the monitor shows a picture while it is converted; false
   prints how often. display_test does one thing over and over: 0 nothing, 1 the picture again by the processor,
   2 by Akiko, 3 the palette, 4 the processor writes to chip RAM that isn't shown. */
void display_check(bool on);
void display_test(int what, int ms, const uint8_t *pixels, const uint8_t *pal);

/* Reads the screen and its palette back through the operating system. */
void display_read(uint8_t *pixels, uint8_t *pal);

/* Milliseconds since the first call, for measuring. */
uint32_t display_time(void);

#endif
