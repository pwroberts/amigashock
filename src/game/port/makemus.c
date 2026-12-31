/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "makemus.h"
#include "../../makemusic/makeall.h"
#include "colors.h"
#include "gamescr.h"
#include "memdev.h"
#include "prefs.h"
#include "script.h"

#define FONT      RES_tinyTechFont
#define ROW       12
#define BAR_W     200
#define BAR_H     6
#define BAR_Y     104
#define GRAY      1
#define MOST_KEPT 1500000L       /* bytes for notes that come again */
#define LEFT      2000000L       /* so much is for the rest */

const char *makemus_dir;
bool makemus_test;

static bool stop;
static int bar;

static void line(int y, const char *text, int color)
{
   short w, h;

   gr_string_size((char *)text, &w, &h);
   gr_set_fcolor(color);
   gr_string((char *)text, (SCREEN_W - w) / 2, y);
}

static void fill(int x, int y, int w, int h, int color)
{
   for (int i = 0; i < h; i++)
      memset(shock_screen + (y + i) * SCREEN_W + x, color, w);
}

static void tune(int number, int of, const char *file, const char *title, int what)
{
   char text[80];

   if (what != TUNE_BEGINS) {
      if (what == TUNE_NOT_WRITTEN)        /* the others neither */
         stop = TRUE;
      if (script_running())
         printf("music %s: %s\n", file, what == TUNE_MADE ? "made" : stop ? "skipped" : "failed");
      return;
   }
   fill(0, 0, SCREEN_W, SCREEN_H, 0);
   sprintf(text, "Converting music - track %d/%d - %s", number, of, title);
   line(BAR_Y - 2 * ROW, text, WHITE);
   line(BAR_Y + BAR_H + ROW, "This is only needed once.", GRAY);
   line(BAR_Y + BAR_H + 3 * ROW, "ESC to skip conversion and play without music", WHITE);
   fill((SCREEN_W - BAR_W) / 2 - 2, BAR_Y - 2, BAR_W + 4, BAR_H + 4, GRAY);
   fill((SCREEN_W - BAR_W) / 2 - 1, BAR_Y - 1, BAR_W + 2, BAR_H + 2, 0);
   bar = 0;
   platform_show();
}

static void progress(int done, int of)
{
   int now = BAR_W * done / of;

   if (now < bar + BAR_W / 50 && done != of)
      return;
   bar = now;
   fill((SCREEN_W - BAR_W) / 2, BAR_Y, bar, BAR_H, WHITE);
   platform_show();
   if (makemus_test && bar > BAR_W / 2) {
      script_picture("convert.raw");
      makemus_test = FALSE;
   }
}

static int allowed(void)
{
   kbs_event e;

   platform_poll();
   while ((e = kb_next()).code != KBC_NONE)
      if (e.state == KBS_DOWN && e.ascii == KEY_ESC)
         stop = TRUE;
   return !stop;
}

void makemus(void)
{
   struct makeall m = { .dir = makemus_dir, .tune = tune, .progress = progress, .allowed = allowed };
   uchar before[9], colors[9] = { 0, 0, 0, 150, 150, 150, 255, 255, 255 };
   grs_canvas canvas;

   if (makemus_dir == NULL || !gShockPrefs.soBackMusic || (script_running() && !makemus_test) || makeall_missing(makemus_dir) == 0)
      return;
   m.notes = max(0, min((platform_memory() - LEFT) / 2, MOST_KEPT));
   if (script_running())
      printf("time for the music: %ld bytes are free\n", platform_memory());
   memcpy(before, grd_memory_pal, sizeof(before));
   gr_init_canvas(&canvas, shock_screen, BMT_FLAT8, SCREEN_W, SCREEN_H);
   gr_push_canvas(&canvas);
   gr_set_font((grs_font *)ResLock(FONT));
   fill(0, 0, SCREEN_W, SCREEN_H, 0);
   gr_set_pal(0, 3, colors);
   makeall(&m);
   fill(0, 0, SCREEN_W, SCREEN_H, 0);
   platform_show();
   gr_set_pal(0, 3, before);
   ResUnlock(FONT);
   gr_pop_canvas();
   kb_flush();
}
