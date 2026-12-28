/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plays the game from a text file, for tests: the same input at the same game time
   gives the same pictures on every machine. */
#ifndef SCRIPT_H
#define SCRIPT_H

bool script_open(const char *name);
bool script_running(void);
/* The time by the script: only frames count. */
long script_ticks(void);
/* After each frame: the next input. */
void script_frame(void);
bool script_failed(void);

#endif
