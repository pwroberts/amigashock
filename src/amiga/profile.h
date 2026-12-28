/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Where the time goes: notes 50 times a second what the program is doing. For tests. */
#ifndef AMIGA_PROFILE_H
#define AMIGA_PROFILE_H

int profile_start(void);
/* Writes the places, relative to the start of the program, as 32-bit numbers. */
int profile_stop(const char *path);

#endif
