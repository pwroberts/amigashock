/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The keyboard: which keys are down, and a queue of presses. */

#include "kb.h"
#include "platform.h"

#define QUEUE_SIZE 64

static kbs_event events[QUEUE_SIZE];
static int head, tail, status_flags;
static uchar down_keys[128], held_mods;

int kb_startup(void *buf)
{
   memset(down_keys, 0, sizeof(down_keys));
   head = tail = status_flags = held_mods = 0;
   return 0;
}

int kb_shutdown(void)
{
   return 0;
}

int kb_get_flags()
{
   return status_flags;
}

void kb_set_flags(int flags)
{
   status_flags = flags;
}

/* Like the Mac, the queue only has key presses, no releases. */
void kb_put(uchar code, bool down, uchar ascii, uchar mods)
{
   kbs_event e = {code, KBS_DOWN, ascii, mods};

   held_mods = mods;
   if (code < sizeof(down_keys))
      down_keys[code] = down;
   if (down && ascii != 0)
      kb_generate(e);
}

void kb_generate(kbs_event e)
{
   int next = (tail + 1) % QUEUE_SIZE;

   if (next == head)
      return;
   events[tail] = e;
   tail = next;
}

kbs_event kb_look_next(void)
{
   static const kbs_event none = {KBC_NONE, 0};

   if (head == tail)
      platform_poll();
   return head == tail ? none : events[head];
}

kbs_event kb_next(void)
{
   kbs_event e = kb_look_next();

   if (head != tail)
      head = (head + 1) % QUEUE_SIZE;
   return e;
}

void kb_flush(void)
{
   platform_poll();
   head = tail;
}

uchar kb_state(uchar code)
{
   return code < sizeof(down_keys) ? down_keys[code] : 0;
}

uchar kb_mods(void)
{
   return held_mods;
}
