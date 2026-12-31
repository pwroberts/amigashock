/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game on the Mac, for tests: no window and no sound, a script plays it.

   With SHOCK_FILM=DIRECTORY, each scene of a script (tour.c) is filmed: NAME.rgb has its pictures, 320x200 with 3 bytes per
   pixel, and NAME.pcm its sound, 16 bits, two channels, FILM_RATE per second of the script's time. tools/clips.py makes
   videos of them. */

#include <execinfo.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include "platform.h"
#include "memdev.h"
#include "sounddev.h"
#include "musdev.h"
#include "alogdev.h"
#include "alogfile.h"
#include "sndclock.h"
#include "script.h"
#include "tour.h"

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

#define FILM_RATE 22400                          /* a whole number for each tick */

static struct { const uchar *pcm; int len, rate, loops, vol, pan; double at; } voices[SNDCLOCK_LOG + 1];

static void film(void)
{
   static FILE *pictures, *sound;
   static char filming[32];
   static long done;
   const char *dir = getenv("SHOCK_FILM");
   uchar rgb[SCREEN_W * SCREEN_H * 3];
   char path[300];

   if (dir == NULL)
      return;
   if (strcmp(filming, tour_scene) != 0) {
      if (pictures != NULL)
         fclose(pictures), fclose(sound);
      pictures = sound = NULL;
      strcpy(filming, tour_scene);
      done = script_ticks();
      if (filming[0] != 0) {
         snprintf(path, sizeof(path), "%s/%s.rgb", dir, filming);
         pictures = fopen(path, "wb");
         snprintf(path, sizeof(path), "%s/%s.pcm", dir, filming);
         sound = fopen(path, "wb");
      }
   }
   if (pictures == NULL || sound == NULL)
      return;
   for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
      memcpy(rgb + i * 3, grd_memory_pal + shock_screen[i] * 3, 3);
   fwrite(rgb, 1, sizeof(rgb), pictures);
   /* The sound since the picture before. */
   for (long n = (script_ticks() - done) * (FILM_RATE / 280); n > 0; n--) {
      double out[2] = {0, 0};
      short s[2];

      for (int i = 0; i <= SNDCLOCK_LOG; i++) {
         if (voices[i].pcm == NULL)
            continue;
         double v = (voices[i].pcm[(int)voices[i].at] - 128) * voices[i].vol;

         out[0] += v * min(127 - voices[i].pan, 64) / 64;
         out[1] += v * min(voices[i].pan, 64) / 64;
         voices[i].at += (double)voices[i].rate / FILM_RATE;
         if (voices[i].at >= voices[i].len) {
            voices[i].at = 0;
            if (voices[i].loops > 0 && --voices[i].loops == 0)
               voices[i].pcm = NULL;
         }
      }
      for (int c = 0; c < 2; c++)
         s[c] = max(min(out[c], 32767), -32768);
      fwrite(s, 2, 2, sound);
   }
   done = script_ticks();
}

void platform_show(void)
{
   static int slow = -1;               /* milliseconds that each frame takes at least, to try a slow machine */

   if (script_curtain)
      return;
   if (slow < 0)
      slow = getenv("SHOCK_SLOW") != NULL ? atoi(getenv("SHOCK_SLOW")) : 0;
   if (slow > 0)
      usleep(slow * 1000);
   grd_memory_pal_changed = FALSE;
   film();
}
void platform_palette(void)
{
   if (!script_curtain)
      grd_memory_pal_changed = FALSE;
}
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

/* The music is only as long as it would be. */
static long music_from;
static unsigned music_channels(void) { return 15; }
static void music_note(int channel, const struct mus_sample *s, int period, int volume) {}
static void music_change(int channel, int period, int volume) {}
static void music_stop(int channel) {}
const struct mus_machine musdev_hw = {music_channels, music_note, music_change, music_stop};
bool musdev_open(void) { return TRUE; }
void musdev_close(void) {}
signed char *musdev_alloc(long size, long keep) { return malloc(size); }
void musdev_free(signed char *p, long size) { free(p); }
void musdev_lock(void) {}
void musdev_unlock(void) {}
void musdev_poll(void)
{
   long now = platform_ticks() * 3 / 7;          /* 120ths */

   if (music_from != 0 && now > music_from)
      mus_tick(min(now - music_from, 120));
   music_from = now;
}

/* Nothing to hear, but the game sees sounds that take as long as they would. */
int  sounddev_open(void) { return 4; }
void sounddev_close(void) {}
bool sounddev_play(int channel, const uchar *pcm, int len, int rate, int loops, int vol, int pan)
{
   if (len < 2 || rate <= 0)
      return FALSE;
   sndclock_start(channel, len, rate, loops);
   voices[channel].pcm = pcm, voices[channel].len = len, voices[channel].rate = rate, voices[channel].loops = loops;
   voices[channel].vol = vol, voices[channel].pan = pan, voices[channel].at = 0;
   return TRUE;
}
void sounddev_set(int channel, int vol, int pan) { voices[channel].vol = vol, voices[channel].pan = pan; }
void sounddev_stop(int channel) { sndclock_stop(channel); voices[channel].pcm = NULL; }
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
bool alogdev_stream(long (*read)(uchar *buf, long size), int rate, int volume, long piece) { return FALSE; }
long alogdev_heard(void) { return 0; }
void alogdev_stop(void) { sndclock_stop(SNDCLOCK_LOG); }
bool alogdev_busy(void) { return sndclock_busy(SNDCLOCK_LOG); }
long alogdev_wait(void) { return 0; }
int alogdev_gaps(void) { return 0; }
void platform_complain(const char *text) { printf("%s\n", text); }
void platform_profile(const char *path) { }

void platform_film(const char *path)
{
}
