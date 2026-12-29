/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Loads what a level will need, before the player sees it. */
#ifndef PRELOAD_H
#define PRELOAD_H

/* A new level is there: the next preload() has work to do. */
void preload_later(void);

/* Between two frames of the game. Does nothing if memory isn't plentiful. */
void preload(void);

/* For scripts: it does nothing. */
extern bool preload_off;

/* Whether there is memory for everything. */
bool preload_everything(void);

#endif
