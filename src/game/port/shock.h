/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Playing the game: from a title screen or a saved game to the end. */
#ifndef SHOCK_H
#define SHOCK_H



extern bool shock_fast_start;       /* no title screens */

/* Everything up to the first frame. */
void shock_init(void);
/* The game, until the player quits. */
void shock_loop(void);
/* For what waits without going around the main loop: shows what was drawn. */
void shock_show(void);
void shock_wait_until(long tick);
/* One time around the main loop. */
void shock_frame(void);

#endif
