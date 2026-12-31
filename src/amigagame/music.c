/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The music on the Amiga: src/music/musplay.c in an interrupt of timer.device, straight to Paula. audio.device has all the
   channels for the game's sounds, and doesn't touch one that it isn't using.

   A channel starts another sample only after its DMA has been off for longer than two samples take. So that nobody has to
   wait for that, a note has three steps, each in an interrupt of its own: the DMA goes off, the sample starts, and what
   comes after it is set, its loop or silence. */

#include "musdev.h"
#include "paula.h"
#include "musfile.h"

#undef min
#undef max
#define bool amiga_bool
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <devices/timer.h>
#include <hardware/custom.h>
#include <hardware/cia.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <clib/alib_protos.h>
#undef bool

#define custom (*(volatile struct Custom *)0xdff000)
#define ciaa   (*(volatile struct CIA *)0xbfe001)
#define FILTER 2                 /* in ciaa.ciapra: 1 is off */
#define LINE   64                /* microseconds */

extern struct Device *TimerBase;

static struct MsgPort port;
static struct Interrupt interrupt;
static struct timerequest *request;
static struct MsgPort *reply;
static bool opened, sent;
static bool filter_was_off;
static ULONG rate;               /* of the E clock, per second */
static struct EClockVal next_tick;
static ULONG tick_part;          /* what of a tick is left over, in 1/MUS_RATE of the E clock's */
static int locks;
static WORD *silence;            /* in chip RAM */

static struct {
   const struct mus_sample *sample;      /* waiting to start, or NULL */
   UWORD period, volume;
   bool on;                              /* the music has its DMA on */
   UWORD wait;                           /* microseconds until Paula has noticed that it is off */
} channels[4];
static unsigned starting, going;         /* channels in the second step and the third */

static int waiting_for;                  /* ticks that go by until the next interrupt for musplay; 0: none */

static unsigned free_channels(void)
{
   unsigned bits = 0;

   for (int i = 0; i < 4; i++)
      if (paula_free(i))
         bits |= 1 << i;
      else {
         channels[i].on = FALSE;
         channels[i].sample = NULL;
         starting &= ~(1 << i);
         going &= ~(1 << i);
      }
   return bits;
}

static void stop(int i)
{
   if (channels[i].on) {
      custom.dmacon = 1 << i;
      custom.aud[i].ac_vol = 0;
      channels[i].wait = channels[i].period / 3 * 2 + 2 * LINE;   /* 2 samples: a tick of the period is 0.28 microseconds */
   }
   channels[i].on = FALSE;
   channels[i].sample = NULL;
   starting &= ~(1 << i);
   going &= ~(1 << i);
}

static void note(int i, const struct mus_sample *s, int period, int volume)
{
   if (channels[i].on) {
      custom.dmacon = 1 << i;
      channels[i].on = FALSE;
      channels[i].wait = channels[i].period / 3 * 2 + 2 * LINE;
   }
   going &= ~(1 << i);
   custom.intena = 1 << (INTB_AUD0 + i);         /* audio.device needn't know */
   channels[i].sample = s;
   channels[i].period = period;
   channels[i].volume = volume;
   starting |= 1 << i;
}

static void change(int i, int period, int volume)
{
   channels[i].volume = volume;
   if (period != 0)
      channels[i].period = period;
   if (channels[i].on) {
      custom.aud[i].ac_vol = volume;
      if (period != 0)
         custom.aud[i].ac_per = period;
   }
}

const struct mus_machine musdev_hw = {free_channels, note, change, stop};

static void start_notes(void)
{
   unsigned on = 0;

   free_channels();                              /* drops what an effect has taken meanwhile */
   for (int i = 0; i < 4; i++)
      if (starting & 1 << i) {
         const struct mus_sample *s = channels[i].sample;

         custom.aud[i].ac_ptr = (UWORD *)s->data;
         custom.aud[i].ac_len = s->words;
         custom.aud[i].ac_per = channels[i].period;
         custom.aud[i].ac_vol = channels[i].volume;
         channels[i].on = TRUE;
         channels[i].wait = 0;
         on |= 1 << i;
      }
   custom.dmacon = DMAF_SETCLR | on;
   starting = 0;
   going |= on;
}

static void set_loops(void)
{
   free_channels();
   for (int i = 0; i < 4; i++)
      if (going & 1 << i) {
         const struct mus_sample *s = channels[i].sample;

         custom.aud[i].ac_ptr = s->loop_words ? (UWORD *)(s->data + 2L * s->loop) : (UWORD *)silence;
         custom.aud[i].ac_len = s->loop_words ? s->loop_words : 1;
      }
   going = 0;
}

/* a - b */
static LONG apart(const struct EClockVal *a, const struct EClockVal *b) { return (LONG)(a->ev_lo - b->ev_lo); }

static void later(struct EClockVal *t, ULONG by)
{
   ULONG was = t->ev_lo;

   t->ev_lo += by;
   t->ev_hi += t->ev_lo < was;
}

static void ask(const struct EClockVal *when)
{
   request->tr_node.io_Command = TR_ADDREQUEST;
   request->tr_time.tv_secs = when->ev_hi;
   request->tr_time.tv_micro = when->ev_lo;
   sent = TRUE;
   SendIO((struct IORequest *)request);
}

static void set_next(int ticks)
{
   ULONG by = (ULONG)ticks * rate + tick_part;

   waiting_for = ticks;
   tick_part = by % MUS_RATE;
   later(&next_tick, by / MUS_RATE);
}

/* Does what is due, and asks for the next interrupt. */
static void go_on(void)
{
   struct EClockVal now;
   int wait = 0;

   if (starting)
      start_notes();
   else if (going)
      set_loops();
   ReadEClock(&now);
   if (mus_started) {
      mus_started = 0;
      next_tick = now;
      tick_part = 0;
      waiting_for = 1;
   }
   for (int turns = 0; waiting_for && !starting && !going && apart(&next_tick, &now) <= 0 && turns < 8; turns++) {
      int ticks = mus_tick(waiting_for);

      if (ticks == 0)
         waiting_for = 0;
      else
         set_next(ticks);
   }
   if (starting) {
      for (int i = 0; i < 4; i++)
         if (starting & 1 << i && channels[i].wait > wait)
            wait = channels[i].wait;
      wait = wait > 0 ? wait : 1;
   } else if (going)
      wait = 3 * LINE;
   if (wait) {
      ReadEClock(&now);
      later(&now, wait * (rate / 1000) / 1000 + 1);
      ask(&now);
   } else if (waiting_for)
      ask(&next_tick);
}

static void __attribute__((used)) arrived(void)
{
   if (GetMsg(&port) == NULL)
      return;
   sent = FALSE;
   if (opened)
      go_on();
}

void musdev_lock(void)
{
   if (locks++ == 0)
      Disable();
}

void musdev_unlock(void)
{
   if (--locks > 0)
      return;
   if (opened && !sent && (starting || going || waiting_for || mus_started))
      go_on();
   Enable();
}

void musdev_poll(void) {}

void music_leave(unsigned which)
{
   UWORD wait = 0;
   struct EClockVal from, now;

   if (!opened)
      return;
   Disable();
   for (int i = 0; i < 4; i++)
      if (which & 1 << i) {
         bool was = channels[i].on || channels[i].sample != NULL || channels[i].wait;

         stop(i);
         if (was && channels[i].wait > wait)
            wait = channels[i].wait;
         channels[i].wait = 0;
      }
   Enable();
   if (wait == 0)
      return;
   ReadEClock(&from);
   do
      ReadEClock(&now);
   while (apart(&now, &from) < (LONG)(wait * (rate / 1000) / 1000 + 1));
   custom.intreq = which << INTB_AUD0;           /* Paula said that she had come to an end: audio.device would take it for its own */
}

bool musdev_open(void)
{
   struct EClockVal t;

   if (opened)
      return TRUE;
   if (TimerBase == NULL)
      return FALSE;
   silence = AllocMem(8, MEMF_CHIP | MEMF_CLEAR);
   reply = CreateMsgPort();
   request = reply != NULL ? (struct timerequest *)CreateIORequest(reply, sizeof(*request)) : NULL;
   if (silence == NULL || request == NULL || OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_WAITECLOCK, (struct IORequest *)request, 0) != 0) {
      if (request != NULL)
         DeleteIORequest((struct IORequest *)request);
      if (reply != NULL)
         DeleteMsgPort(reply);
      if (silence != NULL)
         FreeMem(silence, 8);
      silence = NULL;
      return FALSE;
   }
   interrupt.is_Node.ln_Type = NT_INTERRUPT;
   interrupt.is_Node.ln_Name = (char *)"System Shock music";
   interrupt.is_Node.ln_Pri = 16;
   interrupt.is_Code = (void (*)())arrived;
   port.mp_Node.ln_Type = NT_MSGPORT;
   port.mp_Flags = PA_SOFTINT;
   port.mp_SigTask = &interrupt;
   port.mp_MsgList.lh_Head = (struct Node *)&port.mp_MsgList.lh_Tail;
   port.mp_MsgList.lh_Tail = NULL;
   port.mp_MsgList.lh_TailPred = (struct Node *)&port.mp_MsgList.lh_Head;
   request->tr_node.io_Message.mn_ReplyPort = &port;
   rate = ReadEClock(&t);
   memset(channels, 0, sizeof(channels));
   starting = going = 0;
   waiting_for = 0;
   sent = FALSE;
   filter_was_off = (ciaa.ciapra & FILTER) != 0;
   ciaa.ciapra |= FILTER;
   opened = TRUE;
   {
      static bool registered;

      if (!registered)
         atexit(musdev_close);
      registered = TRUE;
   }
   return TRUE;
}

void musdev_close(void)
{
   if (!opened)
      return;
   musdev_lock();
   mus_stop();
   for (int i = 0; i < 4; i++)
      if (paula_free(i))
         stop(i);
   musdev_unlock();
   Disable();
   opened = FALSE;
   port.mp_Flags = PA_IGNORE;
   Enable();
   if (sent) {
      AbortIO((struct IORequest *)request);      /* its reply comes to the port, which nobody hears */
      while (GetMsg(&port) == NULL)
         ;
   }
   sent = FALSE;
   if (!filter_was_off)
      ciaa.ciapra &= ~FILTER;
   CloseDevice((struct IORequest *)request);
   request->tr_node.io_Message.mn_ReplyPort = reply;
   DeleteIORequest((struct IORequest *)request);
   DeleteMsgPort(reply);
   FreeMem(silence, 8);
}

signed char *musdev_alloc(long size, long keep)
{
   if (AvailMem(MEMF_CHIP) < size + keep)
      return NULL;
   return AllocMem(size, MEMF_CHIP);
}

void musdev_free(signed char *p, long size)
{
   FreeMem(p, size);
}
