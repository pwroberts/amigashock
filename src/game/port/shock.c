/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game from start to end, between the main program and the game's own code. */

#include "init.h"
#include "mainloop.h"
#include "setup.h"
#include "status.h"
#include "faketime.h"
#include "gamewrap.h"
#include "memdev.h"
#include "prefs.h"
#include "script.h"
#include "shock.h"
#include "colors.h"
#include "dynmem.h"
#include "preload.h"

extern errtype load_savegame_names(void);

#define BIO_TICKS (CIT_CYCLE / 140)

uchar shock_screen[SCREEN_W * SCREEN_H] __attribute__((aligned(8)));
bool shock_fast_start;

/* Two short timers of the PC version count on their own: *tmd_ticks and the drawing of
   the wavy lines in the status bar. */
volatile long *shock_ticks(void)
{
   static volatile long now;

   now = script_running() ? script_ticks() : platform_ticks();
   if (grd_memory_pal_changed)
      platform_palette();         /* a fade that does nothing but wait and set colours */
   return &now;
}

long TickCount(void)
{
   return *tmd_ticks * 3 / 14;    /* 280 to 60 */
}

static void run_status_lines(void)
{
   static long done;
   long now = *tmd_ticks;

   if (now - done > 20 * BIO_TICKS)
      done = now - 20 * BIO_TICKS;
   for (; now - done >= BIO_TICKS; done += BIO_TICKS)
      status_bio_update();
}

/* Frames per second, over the last second or so, at the top left of the picture. It is only
   there while the picture is shown: the game never sees it. */
#define FPS_W 26
#define FPS_H 9

static int fps_tenths;

static void count_frame(void)
{
   static long from;
   static int frames;
   long now = platform_ticks();        /* a script has a clock of its own */

   frames++;
   if (now - from < 280)
      return;
   fps_tenths = frames * 2800L / (now - from);
   from = now;
   frames = 0;
}

static void draw_fps(void)
{
   static const uchar digits[10][7] = {
      {14, 17, 17, 17, 17, 17, 14}, {4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 6, 8, 16, 31}, {14, 17, 1, 6, 1, 17, 14},
      {2, 6, 10, 18, 31, 2, 2}, {31, 16, 30, 1, 1, 17, 14}, {6, 8, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 4, 8, 8},
      {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 2, 12},
   };
   int n = min(fps_tenths, 999), x = 1;

   for (int y = 0; y < FPS_H; y++)
      memset(shock_screen + y * SCREEN_W, 0, FPS_W);
   for (int part = n < 100 ? 10 : 100; part > 0; part /= 10) {
      const uchar *d = digits[n / part % 10];

      if (part == 1) {
         shock_screen[7 * SCREEN_W + x] = WHITE;
         x += 2;
      }
      for (int y = 0; y < 7; y++)
         for (int i = 0; i < 5; i++)
            if (d[y] >> (4 - i) & 1)
               shock_screen[(y + 1) * SCREEN_W + x + i] = WHITE;
      x += 6;
   }
}

void shock_show(void)
{
   uchar under[FPS_H][FPS_W];
   bool fps = gShockPrefs.doFps && _current_loop >= GAME_LOOP && _current_loop <= CYBER_LOOP;

   if (fps) {
      for (int y = 0; y < FPS_H; y++)
         memcpy(under[y], shock_screen + y * SCREEN_W, FPS_W);
      draw_fps();
   }
   platform_show();
   if (fps)
      for (int y = 0; y < FPS_H; y++)
         memcpy(shock_screen + y * SCREEN_W, under[y], FPS_W);
   if (script_running())
      script_frame();
}

void shock_wait_until(long tick)
{
   do
      shock_show();
   while (*tmd_ticks < tick);
}

void shock_frame(void)
{
   extern ulong last_real_time;
   extern int loadcount;

   if (_current_loop >= GAME_LOOP && _current_loop <= CYBER_LOOP && (loadcount & DYNMEM_FHANDLE_3)) {
      ulong before = *tmd_ticks;

      preload();
      last_real_time += *tmd_ticks - before;       /* the game's time stands still */
   }
   mainloop_once();
   count_frame();
   run_status_lines();
   shock_show();
}

void shock_init(void)
{
   LoadPrefs();
   init_all();
   load_savegame_names();         /* for the options when no menu comes first */
}

void shock_loop(void)
{
   if (_new_mode >= 0 && (_change_flag & GL_CHG_LOOP)) {
      _current_loop = _new_mode;      /* straight into a saved game */
      chg_unset_flg(GL_CHG_LOOP);
   }
   loopmode_enter(_current_loop);
   while (_current_loop >= 0)
      shock_frame();
}
