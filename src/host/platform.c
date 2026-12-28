/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game on the Mac, for tests: no window and no sound, a script plays it. */

#include <execinfo.h>
#include <signal.h>
#include <time.h>
#include "platform.h"
#include "memdev.h"
#include "sounddev.h"
#include "alogdev.h"
#include "alogfile.h"
#include "sndclock.h"

/* Hangs: SIGALRM shows where. */
static void where(int sig)
{
   void *stack[40];

   backtrace_symbols_fd(stack, backtrace(stack, 40), 2);
   _exit(3);
}

const char *platform_open(void)
{
   mouse_sprite = getenv("SHOCK_SPRITE") != NULL;    /* as on an Amiga, but the pointer is not to be seen */
   signal(SIGALRM, where);
   return NULL;
}

void platform_close(void) {}
void platform_show(void) { grd_memory_pal_changed = FALSE; }
void platform_palette(void) { grd_memory_pal_changed = FALSE; }
void platform_poll(void) {}
void platform_test(int what, int seconds) {}
void platform_mouse(int dx, int dy, int min_x, int min_y, int max_x, int max_y) {}

long platform_memory(void)
{
   const char *kb = getenv("SHOCK_MEMORY");      /* in kilobytes, to try the small textures */

   return kb != NULL ? atoi(kb) * 1024 : 8 << 20;
}

long platform_ticks(void)
{
   struct timespec t;

   clock_gettime(CLOCK_MONOTONIC, &t);
   return (long)((t.tv_sec % 1000000) * 280 + t.tv_nsec / (1000000000 / 280));
}

/* Nothing to hear, but the game sees sounds that take as long as they would. */
int  sounddev_open(void) { return 4; }
void sounddev_close(void) {}
bool sounddev_play(int channel, const uchar *pcm, int len, int rate, int loops, int vol, int pan)
{
   if (len < 2 || rate <= 0)
      return FALSE;
   sndclock_start(channel, len, rate, loops);
   return TRUE;
}
void sounddev_set(int channel, int vol, int pan) {}
void sounddev_stop(int channel) { sndclock_stop(channel); }
bool sounddev_busy(int channel) { return sndclock_busy(channel); }

bool alogdev_play(const char *file, Id id, int volume)
{
   long len;
   int rate;

   alogdev_stop();
   if (!alogfile_open(file, id, &len, &rate))
      return FALSE;
   if (getenv("SHOCK_LOGOUT") != NULL) {     /* for tests: keep what would be heard */
      FILE *f = fopen(getenv("SHOCK_LOGOUT"), "wb");
      uchar buf[4096];
      long n;

      while (f != NULL && (n = alogfile_read(buf, sizeof(buf))) > 0)
         fwrite(buf, 1, n, f);
      if (f != NULL)
         fclose(f);
   }
   alogfile_close();
   sndclock_start(SNDCLOCK_LOG, len, rate, 1);
   return TRUE;
}
void alogdev_stop(void) { sndclock_stop(SNDCLOCK_LOG); }
bool alogdev_busy(void) { return sndclock_busy(SNDCLOCK_LOG); }
long alogdev_wait(void) { return 0; }
int alogdev_gaps(void) { return 0; }
void platform_complain(const char *text) { printf("%s\n", text); }
void platform_profile(const char *path) { }
