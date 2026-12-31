/* SPDX-License-Identifier: GPL-3.0-or-later */
/* How the sounds (sound.c) and the music (music.c) share Paula's four channels: a sound takes one, whatever the music is
   doing there, and the music has it back when the sound has ended. */
#ifndef PAULA_H
#define PAULA_H

/* Whether no sound has the channel. */
int paula_free(int channel);

/* The channels, a bit for each, that have just got an owner: silences the music there, and waits until Paula has noticed. */
void music_leave(unsigned channels);

#endif
