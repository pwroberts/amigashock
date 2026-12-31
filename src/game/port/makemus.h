/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game's music for the Amiga's sound chip, made from the original's when the game starts and it isn't there yet. */
#ifndef MAKEMUS_H
#define MAKEMUS_H

extern const char *makemus_dir;     /* where the game's data is; NULL: nothing is made */
extern bool makemus_test;           /* in scripts too, which then get a picture of it */

/* Shows how far it is. Escape stops it, and the next start goes on where it was. */
void makemus(void);

#endif
