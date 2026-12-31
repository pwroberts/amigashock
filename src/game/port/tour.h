/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The parts of a script that need to look at the game: they set up a scene from the game's own data, play in it like
   a player would, by keys and mouse, and check what came of it. Used by the tour of all levels (tools/make_tour.py). */
#ifndef TOUR_H
#define TOUR_H

/* Does a command if it is one of these. */
bool tour_command(const char *name, char *arg);
/* After each frame. */
void tour_frame(void);
/* A command goes on. */
bool tour_busy(void);

/* In script.c. */
void script_fail(const char *what, const char *which);
int  script_fails(void);
void script_key(const char *name, bool down);
extern bool tour_music_later;
bool script_real_time(void);
void script_wait(long until);
/* Shows a text at once, on a black screen or in the picture as it is, until the next frame. A | starts a new line. */
void script_title(char *text, bool black);

/* The scene that is being played, or empty. */
extern char tour_scene[32];
/* The player can be hurt, but not killed. */
extern bool tour_safe;

#endif
