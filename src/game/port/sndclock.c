/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "faketime.h"
#include "sndclock.h"


static struct { bool on, forever; long end; } sounds[SNDCLOCK_LOG + 1];

void sndclock_start(int which, long len, int rate, int loops)
{
   long ms = len / rate * 1000 + len % rate * 1000 / rate;

   sounds[which].on = TRUE;
   sounds[which].forever = loops == 0;
   sounds[which].end = *tmd_ticks + (ms / 25 * 7 + 1) * loops;
}

void sndclock_stop(int which)
{
   sounds[which].on = FALSE;
}

bool sndclock_busy(int which)
{
   if (sounds[which].on && !sounds[which].forever && *tmd_ticks - sounds[which].end >= 0)
      sounds[which].on = FALSE;
   return sounds[which].on;
}
