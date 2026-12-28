/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* The mouse: where it is, and a list of what it did. From the PC parts of the Mac
   version's MOUSE.C. */

#include "mouse.h"
#include "mousevel.h"
#include "kb.h"
#include "platform.h"
#include "faketime.h"

#define QUEUE_SIZE 32
#define MAX_CALLS  16

static mouse_event events[QUEUE_SIZE];
static int in, out, calls;
static short now_x = SCREEN_W / 2, now_y = SCREEN_H / 2;
static short min_x, min_y, max_x = SCREEN_W - 1, max_y = SCREEN_H - 1;
static mouse_callfunc call[MAX_CALLS];
static void *call_data[MAX_CALLS];
static bool lefty;

short mouseInstantButts;
ubyte mouseMask = 0xff;
bool mouse_sprite;
ulong mouse_put_time;

errtype mouse_init(short w, short h)
{
   in = out = calls = 0;
   mouseInstantButts = 0;
   return OK;
}

errtype mouse_shutdown(void)
{
   return OK;
}

errtype mouse_generate(mouse_event e)
{
   for (int i = 0; i < calls; i++)
      if (call[i] != NULL)
         call[i](&e, call_data[i]);
   if (!(e.type & mouseMask))
      return OK;
   events[in] = e;
   in = (in + 1) % QUEUE_SIZE;
   if (in == out)       /* full: forget the oldest */
      out = (out + 1) % QUEUE_SIZE;
   return OK;
}

static void event(uchar type)
{
   ulong time = mouse_put_time != 0 ? mouse_put_time : mouse_get_time();
   mouse_event e = {now_x, now_y, type, time, mouseInstantButts, kb_mods()};

   mouse_generate(e);
}

void mouse_put(short x, short y, uchar buttons)
{
   uchar changed;

   x = min(max(x, min_x), max_x);
   y = min(max(y, min_y), max_y);
   if (lefty)
      buttons = buttons >> 1 & 1 | buttons << 1 & 2;
   if (x != now_x || y != now_y) {
      now_x = x;
      now_y = y;
      event(MOUSE_MOTION);
   }
   changed = buttons ^ mouseInstantButts;
   mouseInstantButts = buttons;
   for (int i = 0; i < 2; i++)
      if (changed >> i & 1)
         event(buttons >> i & 1 ? MOUSE_BTN2DOWN(i) : MOUSE_BTN2UP(i));
}

errtype mouse_get_xy(short *x, short *y)
{
   *x = now_x;
   *y = now_y;
   return OK;
}

errtype mouse_put_xy(short x, short y)
{
   short old_x = now_x, old_y = now_y;

   now_x = min(max(x, min_x), max_x);
   now_y = min(max(y, min_y), max_y);
   platform_mouse(now_x - old_x, now_y - old_y, min_x, min_y, max_x, max_y);
   if (mouseMask & MOUSE_MOTION)
      event(MOUSE_MOTION);
   return OK;
}

errtype mouse_check_btn(short button, bool *result)
{
   *result = mouseInstantButts >> button & 1;
   return OK;
}

errtype mouse_look_next(mouse_event *e)
{
   if (in == out)
      platform_poll();
   if (in == out)
      return ERR_DUNDERFLOW;
   *e = events[out];
   return OK;
}

errtype mouse_next(mouse_event *e)
{
   errtype err = mouse_look_next(e);

   if (err == OK)
      out = (out + 1) % QUEUE_SIZE;
   return err;
}

errtype mouse_flush(void)
{
   platform_poll();
   in = out = 0;
   return OK;
}

errtype mouse_set_callback(mouse_callfunc f, void *data, int *id)
{
   for (*id = 0; *id < calls; ++*id)
      if (call[*id] == NULL)
         break;
   if (*id == MAX_CALLS)
      return ERR_DOVERFLOW;
   if (*id == calls)
      calls++;
   call[*id] = f;
   call_data[*id] = data;
   return OK;
}

errtype mouse_unset_callback(int id)
{
   if (id < 0 || id >= calls)
      return ERR_RANGE;
   call[id] = NULL;
   return OK;
}

errtype mouse_constrain_xy(short xl, short yl, short xh, short yh)
{
   min_x = max(xl, 0);
   min_y = max(yl, 0);
   max_x = min(xh, SCREEN_W - 1);
   max_y = min(yh, SCREEN_H - 1);
   if (now_x < min_x || now_x > max_x || now_y < min_y || now_y > max_y)
      mouse_put_xy(now_x, now_y);
   else
      platform_mouse(0, 0, min_x, min_y, max_x, max_y);
   return OK;
}

errtype mouse_set_lefty(bool l)
{
   lefty = l;
   return OK;
}

ulong mouse_get_time(void)
{
   return *tmd_ticks;
}

void mouse_unconstrain(void)
{
   mouse_constrain_xy(0, 0, SCREEN_W - 1, SCREEN_H - 1);
}
