/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plays the game from a text file, for tests: the same input at the same game time
   gives the same pictures on every machine. */
#ifndef SCRIPT_H
#define SCRIPT_H

bool script_open(const char *name);
bool script_running(void);
bool script_real_time(void);           /* rate 0 */

/* The title stays on the screen, whatever the game draws. */
extern bool script_curtain;
/* Ticks of the real clock spent reading from disk, at rate 0. */
extern long script_loading;

/* The time by the script: only frames count. */
long script_ticks(void);
/* Writes shock_screen to a file, as "picture" in a script. */
void script_picture(const char *path);
/* After each frame: the next input. */
void script_frame(void);
bool script_failed(void);

#endif
