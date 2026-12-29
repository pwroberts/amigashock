/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The cutscenes of the PC CD: the intro, the death and the ending, from the files for 320x200. */
#ifndef CUTSCENE_H
#define CUTSCENE_H

/* The PC version's numbers, which the levels use too. */
#define DEATH_CUTSCENE   0
#define START_CUTSCENE   1
#define WIN_CUTSCENE     2
#define SECRET_EXIT_TO_DOS_CUTSCENE 4     /* the second part of the credits */

extern char current_cutscene;

/* Plays one, then goes to the main menu (after the ending, to the credits), or back to where it was called if not
   then_menu. Without the file, that comes at once. */
void play_cutscene(int id, bool then_menu);
bool cutscene_there(int id);

void cutscene_init(void);

/* For the main loop. */
void cutscene_start(void);
void cutscene_loop(void);
void cutscene_exit(void);

#endif
