/* SPDX-License-Identifier: GPL-3.0-or-later */
/* How long a sound takes by the game's clock. When a script plays the game, that says what
   is still playing, so that every run is the same, however fast the machine is. */
#ifndef SNDCLOCK_H
#define SNDCLOCK_H

#define SNDCLOCK_LOG 8           /* the spoken log, after the channels of the samples */

/* loops: 0 is forever */
void sndclock_start(int which, long len, int rate, int loops);
void sndclock_stop(int which);
bool sndclock_busy(int which);

#endif
