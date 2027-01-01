/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game on the Amiga: its picture, keys, mouse and time. */

#include "platform.h"
#include "script.h"
#include "keydefs.h"
#include "memdev.h"
#include "display.h"
#include "rawinput.h"
#include "pointer.h"
#include "cursors.h"
#include "curdat.h"
#include "sysinfo.h"
#include "startup.h"
#include "profile.h"
#include "prefs.h"
#include <proto/dos.h>

#define NOKEY 0xff

/* The numbers that the keys have on a Mac, by those they have on the Amiga. */
static const uchar mac_code[0x72] = {
   /* 00 ` 1 2 3 4 5 6 7 */ 0x32, 0x12, 0x13, 0x14, 0x15, 0x17, 0x16, 0x1a,
   /* 08 8 9 0 - = \ . kp0 */ 0x1c, 0x19, 0x1d, 0x1b, 0x18, 0x2a, NOKEY, 0x52,
   /* 10 q w e r t y u i */ 0x0c, 0x0d, 0x0e, 0x0f, 0x11, 0x10, 0x20, 0x22,
   /* 18 o p [ ] . kp1 kp2 kp3 */ 0x1f, 0x23, 0x21, 0x1e, NOKEY, 0x53, 0x54, 0x55,
   /* 20 a s d f g h j k */ 0x00, 0x01, 0x02, 0x03, 0x05, 0x04, 0x26, 0x28,
   /* 28 l ; ' . . kp4 kp5 kp6 */ 0x25, 0x29, 0x27, NOKEY, NOKEY, 0x56, 0x57, 0x58,
   /* 30 < z x c v b n m */ 0x0a, 0x06, 0x07, 0x08, 0x09, 0x0b, 0x2d, 0x2e,
   /* 38 , . / . kp. kp7 kp8 kp9 */ 0x2b, 0x2f, 0x2c, NOKEY, 0x41, 0x59, 0x5b, 0x5c,
   /* 40 space bs tab enter return esc del */ 0x31, 0x33, 0x30, 0x4c, 0x24, 0x35, 0x75, NOKEY,
   /* 48 pgup pgdn kp- . up down right left */ 0x74, 0x79, 0x4e, NOKEY, 0x7e, 0x7d, 0x7c, 0x7b,
   /* 50 f1 to f8 */ 0x7a, 0x78, 0x63, 0x76, 0x60, 0x61, 0x62, 0x64,
   /* 58 f9 f10 kp( kp) kp/ kp* kp+ help */ 0x65, 0x6d, 0x47, 0x51, 0x4b, 0x43, 0x45, 0x72,
   /* 60 shifts caps ctrl alts amigas */ 0x38, 0x38, NOKEY, 0x3b, 0x3a, 0x3a, 0x37, 0x37,
   /* 68 */ NOKEY, NOKEY, NOKEY, NOKEY, NOKEY, NOKEY, NOKEY, NOKEY,
   /* 70 home end, on newer keyboards */ 0x73, 0x77,
};

static uchar ascii_of(const input_event *e)
{
   switch (e->code) {
   case 0x41: return KEY_BS;
   case 0x42: return KEY_TAB;
   case 0x43:
   case 0x44: return KEY_ENTER;
   case 0x45: return KEY_ESC;
   case 0x46: return KEY_DEL;
   case 0x48: return KEY_PGUP;
   case 0x49: return KEY_PGDN;
   case 0x4c: return KEY_UP;
   case 0x4d: return KEY_DOWN;
   case 0x4e: return KEY_RIGHT;
   case 0x4f: return KEY_LEFT;
   case 0x5f: return '?';             /* the Help key: the list of keys */
   case 0x70: return KEY_HOME;
   case 0x71: return KEY_END;
   }
   if (e->code >= 0x50 && e->code <= 0x59)
      return KEY_F1 + e->code - 0x50;
   return e->ascii;
}

/* Each picture and each palette that is shown, with its time in milliseconds, for tools/film.py: 'F' or 'P', three more
   bytes, the time, 768 bytes of the palette, and for 'F' the picture. */
static BPTR film;
static struct shown { char what[4]; ulong ms; uchar pal[768], bits[SCREEN_W * SCREEN_H]; } *one;

void platform_film(const char *path)
{
   if (film != 0)
      Close(film);
   film = 0;
   if (path[0] != 0 && (one != NULL || (one = calloc(1, sizeof(*one))) != NULL))
      film = Open((STRPTR)path, MODE_NEWFILE);
}

static void film_it(char what)
{
   if (film == 0)
      return;
   one->what[0] = what;
   one->ms = display_time();
   memcpy(one->pal, grd_memory_pal, 768);
   if (what == 'F')
      memcpy(one->bits, shock_screen, sizeof(one->bits));
   Write(film, one, what == 'F' ? sizeof(*one) : sizeof(*one) - sizeof(one->bits));      /* at once: fwrite is slow */
}

static int pointer_colors;

const char *platform_open(void)
{
   const char *problem;

   startup_directory();
   LoadPrefs();                        /* the choice of screen can't wait for the game */
   problem = display_open(gShockPrefs.doForce15kHz, gShockPrefs.doForcePal, gShockPrefs.doAkiko, gShockPrefs.doRtg, gShockPrefs.doRtgWidth);
   if (problem == NULL && display_card() && script_running()) {
      display_check(true);             /* says which mode it is, for the results of SpeedTest */
      display_check(false);
   }
   if (problem != NULL || script_running())
      return problem;
   pointer_colors = pointer_open();
   mouse_sprite = pointer_colors > 0;  /* without it, the game draws the pointer */
   return input_open(pointer_colors == 3) ? NULL : "no memory for the mouse and the keys";
}

void platform_close(void)
{
   input_close();
   pointer_close();
   display_close();
}

void platform_palette(void)
{
   if (script_curtain)
      return;
   grd_memory_pal_changed = FALSE;
   display_palette(grd_memory_pal);
   film_it('P');
}

extern int MouseLock;
extern void bitmap_cursor_drawfunc(int cmd, LGRegion *r, LGCursor *c, LGPoint pos);

/* The neighbouring colours of the palette, after a multiple of 16, that suit the picture best. map: which of them
   for each of its colours. */
static int choose_bank(const uchar *used, uchar *map)
{
   const uchar *pal = grd_memory_pal;
   ulong least = ~0UL;
   int best = 0;

   for (int bank = 0; bank < 16; bank++) {
      uchar try[256];
      ulong sum = 0;

      for (int c = 1; c < 256 && sum < least; c++) {
         ulong nearest = ~0UL;

         if (!used[c])
            continue;
         if (c >> 4 == bank && c & 15 && (c & 15) <= pointer_colors) {
            try[c] = c & 15;
            continue;
         }
         for (int i = 1; i <= pointer_colors; i++) {
            const uchar *p = pal + 3 * c, *q = pal + 3 * (bank * 16 + i);
            int r = p[0] - q[0], g = p[1] - q[1], b = p[2] - q[2];
            ulong d = 3 * r * r + 6 * g * g + b * b;

            if (d < nearest) {
               nearest = d;
               try[c] = i;
            }
         }
         sum += nearest * used[c];
      }
      if (sum < least) {
         least = sum;
         best = bank;
         memcpy(map, try, 256);
      }
      if (sum == 0)
         break;
   }
   return best;
}

/* Gives the hardware the pointer that the game would draw. */
static void show_pointer(void)
{
   static uchar now[POINTER_W * POINTER_H] __attribute__((aligned(4))), last[POINTER_W * POINTER_H];
   static uchar used[256], colors[256 * 3], map[256];
   static int last_h, bank;             /* h 0: nothing is shown */
   static LGPoint spot;
   LGCursor *c = MouseLock == 0 ? CurrentCursor : NULL;
   grs_bitmap *bm;
   grs_canvas canvas;
   int h, size;
   bool same;

   if (c == NULL || c->func != bitmap_cursor_drawfunc || (bm = (grs_bitmap *)c->state) == NULL || bm->bits == NULL) {
      if (last_h != 0)
         pointer_shape(NULL, 0, 0, 0, 0);
      last_h = 0;
      return;
   }
   h = min(bm->h, POINTER_H);
   size = h * POINTER_W;
   gr_init_canvas(&canvas, now, BMT_FLAT8, POINTER_W, h);
   gr_push_canvas(&canvas);
   gr_clear(0);
   gr_bitmap(bm, 0, 0);
   gr_pop_canvas();

   same = h == last_h && memcmp(now, last, size) == 0;
   if (!same) {
      memcpy(last, now, size);
      memset(used, 0, sizeof(used));
      for (int i = 0; i < size; i++)
         if (used[now[i]] < 255)
            used[now[i]]++;
   }
   /* Colours that aren't neighbours are only alike as long as the palette stays. */
   for (int i = 1; i < 256; i++)
      if (used[i] && memcmp(colors + 3 * i, grd_memory_pal + 3 * i, 3) != 0) {
         memcpy(colors + 3 * i, grd_memory_pal + 3 * i, 3);
         same = same && i >> 4 == bank && i & 15 && (i & 15) <= pointer_colors;
      }
   if (same && c->hotspot.x == spot.x && c->hotspot.y == spot.y)
      return;
   if (!same)
      bank = choose_bank(used, map);
   for (int i = 0; i < size; i++)
      now[i] = now[i] == 0 ? 0 : map[now[i]];
   spot = c->hotspot;
   last_h = pointer_shape(now, h, spot.x, spot.y, bank) ? h : 0;
}

void platform_show(void)
{
   if (script_curtain)
      return;
   if (grd_memory_pal_changed)
      platform_palette();
   if (mouse_sprite)
      show_pointer();
   display_show(shock_screen);
   film_it('F');
}

void platform_test(int what, int seconds)
{
   if (what < 0)
      display_check(seconds != 0);
   else
      display_test(what, seconds * 1000, shock_screen, grd_memory_pal);
}

void platform_mouse(int dx, int dy, int min_x, int min_y, int max_x, int max_y)
{
   input_mouse(dx, dy, min_x, min_y, max_x, max_y);
}

static long ticks(uint32_t ms)
{
   return ms / 25 * 7 + ms % 25 * 7 / 25;       /* 280 per second */
}

void platform_poll(void)
{
   input_event e;

   while (input_next(&e)) {
      uchar mods = (e.shift ? KB_MOD_SHIFT : 0) | (e.ctrl ? KB_MOD_CTRL : 0) | (e.alt ? KB_MOD_ALT : 0);

      mouse_put_time = ticks(e.time);
      switch (e.type) {
      case INPUT_KEY:
         if (e.code < sizeof(mac_code) && mac_code[e.code] != NOKEY)
            kb_put(mac_code[e.code], e.down, ascii_of(&e), mods);
         break;
      case INPUT_MOVE:
      case INPUT_BUTTONS:
         mouse_put(e.x, e.y, e.buttons);
         break;
      default:
         break;
      }
   }
   mouse_put_time = 0;
}

long platform_memory(void)
{
   return sysinfo_free_memory();
}

long platform_ticks(void)
{
   return ticks(display_time());
}

void platform_complain(const char *text)
{
   platform_close();
   if (!startup_complain(text))
      printf("%s\n", text);
}

void platform_profile(const char *path)
{
   if (path == NULL)
      profile_start();
   else
      profile_stop(path);
}
