/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Sound on the Amiga, through audio.device. Samples play by themselves from chip RAM. A
   spoken log takes one channel on each side, and is read from its file as it goes. */

#include "sounddev.h"
#include "alogdev.h"
#include "alogfile.h"
#include "sndclock.h"
#include "script.h"
#include "display.h"
#include "musdev.h"
#include "paula.h"

#undef min
#undef max
#define bool amiga_bool
#include <exec/memory.h>
#include <exec/errors.h>
#include <devices/audio.h>
#include <proto/exec.h>
#include <clib/alib_protos.h>
#undef bool

#define HW 4                     /* Paula's channels: 0 and 3 are left, 1 and 2 are right */
#define NOBODY (-1)
#define THE_LOG (-2)
#define AT_WORK (-3)             /* a sample is about to start there */
#define LOG_BUFFER 32768L        /* 1.5 seconds */
#define PAL_CLOCK 3546895L

static struct MsgPort *port;
static struct IOAudio *control;  /* the one that opened the device */
static bool opened;
static struct channel {
   struct IOAudio io;
   volatile int owner;
   UBYTE *data;
   ULONG size;
} hw[HW];

static struct log_buffer {
   struct IOAudio io[2];         /* left, right */
   bool sent;
   long len;
   UBYTE *data;
} log_buffers[2];
static bool log_on, log_started;
static int log_rate, log_volume, log_next;
static ULONG log_start;
static long (*log_read)(uchar *buf, long size);
static long log_piece;          /* the size of a buffer */
static long log_heard;          /* samples that have been played */
static bool log_news;           /* log_heard has changed */
static int log_gaps;            /* how often it fell silent, because nobody called alogdev_busy in time */

static void start(struct IOAudio *io, int channel, UBYTE *data, ULONG len, int rate, int loops, int vol)
{
   *io = *control;
   io->ioa_Request.io_Message.mn_ReplyPort = port;
   io->ioa_Request.io_Unit = (struct Unit *)(1L << channel);
   io->ioa_Request.io_Command = CMD_WRITE;
   io->ioa_Request.io_Flags = ADIOF_PERVOL;
   io->ioa_Data = data;
   io->ioa_Length = len;
   io->ioa_Period = PAL_CLOCK / rate < 124 ? 124 : PAL_CLOCK / rate;
   io->ioa_Volume = (vol + 1) >> 1;
   io->ioa_Cycles = loops;
   BeginIO((struct IORequest *)io);
}

/* Whether the music may use a channel now. Its interrupt asks this. */
int paula_free(int channel)
{
   int owner = hw[channel].owner;

   return !opened || owner == NOBODY || (owner >= 0 && CheckIO((struct IORequest *)&hw[channel].io) != NULL);
}

static void finish(struct IOAudio *io)
{
   if (CheckIO((struct IORequest *)io) == NULL)
      AbortIO((struct IORequest *)io);
   WaitIO((struct IORequest *)io);
}

/* Paula wants signed samples. */
static void to_signed(UBYTE *to, const UBYTE *from, ULONG len)
{
   ULONG *t = (ULONG *)to;
   const ULONG *f = (const ULONG *)from;

   for (len = (len + 3) >> 2; len > 0; len--)
      *t++ = *f++ ^ 0x80808080;
}

static void release(int channel)
{
   struct channel *c = &hw[channel];

   if (c->owner >= 0) {
      finish(&c->io);
      FreeMem(c->data, c->size);
   }
   c->owner = NOBODY;
}

static int channel_of(int sample)
{
   for (int i = 0; i < HW; i++)
      if (hw[i].owner == sample)
         return i;
   return NOBODY;
}

int sounddev_open(void)
{
   static UBYTE all[] = { 15 };

   if (opened)
      return HW;
   port = CreateMsgPort();
   if (port == NULL)
      return 0;
   control = (struct IOAudio *)CreateIORequest(port, sizeof(*control));
   if (control != NULL) {
      control->ioa_Request.io_Message.mn_Node.ln_Pri = 90;
      control->ioa_Data = all;
      control->ioa_Length = sizeof(all);
      if (OpenDevice((CONST_STRPTR)AUDIONAME, 0, (struct IORequest *)control, 0) == 0) {
         static bool registered;

         for (int i = 0; i < HW; i++)
            hw[i].owner = NOBODY;
         opened = TRUE;
         if (!registered)
            atexit(sounddev_close);
         registered = TRUE;
         return HW;
      }
      DeleteIORequest((struct IORequest *)control);
   }
   DeleteMsgPort(port);
   return 0;
}

void sounddev_close(void)
{
   if (!opened)
      return;
   alogdev_stop();
   for (int i = 0; i < HW; i++)
      release(i);
   CloseDevice((struct IORequest *)control);
   DeleteIORequest((struct IORequest *)control);
   DeleteMsgPort(port);
   opened = FALSE;
}

bool sounddev_play(int sample, const uchar *pcm, int len, int rate, int loops, int vol, int pan)
{
   static const signed char left[HW] = { 0, 3, 1, 2 }, right[HW] = { 1, 2, 0, 3 };
   static bool other;
   const signed char *order;
   struct channel *c;

   if (!opened || len < 2 || rate <= 0)
      return FALSE;
   sounddev_stop(sample);
   if (script_running())
      sndclock_start(sample, len, rate, loops);
   if (pan == 64)
      other = !other;            /* in the middle, take turns */
   order = pan < 64 || (pan == 64 && other) ? left : right;
   for (int i = 0; i < HW; i++) {
      c = &hw[order[i]];
      if (c->owner >= 0 && CheckIO((struct IORequest *)&c->io) != NULL)
         release(order[i]);      /* it has ended */
      if (c->owner != NOBODY)
         continue;
      c->size = (len + 3) & ~3L;
      c->data = (UBYTE *)AllocMem(c->size, MEMF_CHIP);
      if (c->data == NULL)
         break;
      /* the up to 3 bytes too many aren't played */
      to_signed(c->data, pcm, len);
      c->owner = AT_WORK;
      music_leave(1 << order[i]);
      start(&c->io, order[i], c->data, len & ~1L, rate, loops, vol);
      c->owner = sample;
      return TRUE;
   }
   return script_running();
}

void sounddev_set(int sample, int vol, int pan)
{
   int i = channel_of(sample);
   struct IOAudio io;

   if (!opened || i == NOBODY || CheckIO((struct IORequest *)&hw[i].io) != NULL
       || hw[i].io.ioa_Volume == (vol + 1) >> 1)
      return;
   io = hw[i].io;
   io.ioa_Request.io_Command = ADCMD_PERVOL;
   io.ioa_Request.io_Flags = ADIOF_PERVOL | IOF_QUICK;
   io.ioa_Volume = hw[i].io.ioa_Volume = (vol + 1) >> 1;
   BeginIO((struct IORequest *)&io);
   if (!(io.ioa_Request.io_Flags & IOF_QUICK))
      WaitIO((struct IORequest *)&io);
}

void sounddev_stop(int sample)
{
   int i = channel_of(sample);

   sndclock_stop(sample);
   if (opened && i != NOBODY)
      release(i);
}

bool sounddev_busy(int sample)
{
   int i = channel_of(sample);
   bool done = !opened || i == NOBODY || CheckIO((struct IORequest *)&hw[i].io) != NULL;

   if (script_running())
      return sndclock_busy(sample);
   return !done;
}

/* Reads the next part of the log and plays it after what is playing. */
static void log_more(struct log_buffer *b)
{
   long len = log_read(b->data, log_piece) & ~1L;
   struct log_buffer *other;

   if (len < 2)
      return;
   to_signed(b->data, b->data, len);
   other = &log_buffers[b == log_buffers];
   if (log_started && (!other->sent || CheckIO((struct IORequest *)&other->io[0]) != NULL))
      log_gaps++;
   Forbid();                     /* both sides at once */
   for (int side = 0; side < 2; side++)
      start(&b->io[side], side, b->data, len, log_rate, 1, log_volume);
   Permit();
   b->len = len;
   b->sent = TRUE;
}

bool alogdev_stream(long (*read)(uchar *buf, long size), int rate, int volume, long piece)
{
   if (!opened)
      return FALSE;
   alogdev_stop();
   log_read = read;
   log_rate = rate;
   log_piece = piece;
   log_heard = 0;
   log_news = FALSE;
   for (int i = 0; i < 2; i++) {
      log_buffers[i].data = (UBYTE *)AllocMem(log_piece, MEMF_CHIP);
      release(i);                /* a sample there ends early */
      hw[i].owner = THE_LOG;
   }
   music_leave(3);
   log_on = TRUE;
   if (log_buffers[0].data == NULL || log_buffers[1].data == NULL) {
      alogdev_stop();
      return FALSE;
   }
   log_volume = volume;
   log_next = 0;
   log_start = display_time();
   log_started = FALSE;
   for (int i = 0; i < 2; i++)
      log_more(&log_buffers[i]);
   log_started = TRUE;
   return TRUE;
}

bool alogdev_play(const char *file, Id id, int volume)
{
   long len;
   int rate;

   if (!opened)
      return FALSE;
   alogdev_stop();
   if (!alogfile_open(file, id, &len, &rate))
      return FALSE;
   if (!alogdev_stream(alogfile_read, rate, volume, LOG_BUFFER)) {
      alogfile_close();
      return FALSE;
   }
   sndclock_start(SNDCLOCK_LOG, len, rate, 1);
   return TRUE;
}

long alogdev_heard(void)
{
   if (!log_news)
      return 0;
   log_news = FALSE;
   return log_heard;
}

void alogdev_stop(void)
{
   sndclock_stop(SNDCLOCK_LOG);
   if (!log_on)
      return;
   for (int i = 0; i < 2; i++) {
      struct log_buffer *b = &log_buffers[i];

      if (b->sent) {
         finish(&b->io[0]);
         finish(&b->io[1]);
      }
      b->sent = FALSE;
      if (b->data != NULL)
         FreeMem(b->data, log_piece);
      b->data = NULL;
      hw[i].owner = NOBODY;
   }
   alogfile_close();
   log_on = FALSE;
}

/* Keeps the log going. Returns whether there is more to hear. */
static bool log_poll(void)
{
   /* The older one first, so that they stay in order. */
   for (int i = 0; i < 2; i++) {
      struct log_buffer *b = &log_buffers[log_next];

      if (b->sent && CheckIO((struct IORequest *)&b->io[0]) != NULL
          && CheckIO((struct IORequest *)&b->io[1]) != NULL) {
         WaitIO((struct IORequest *)&b->io[0]);
         WaitIO((struct IORequest *)&b->io[1]);
         b->sent = FALSE;
         log_heard += b->len;
         log_news = TRUE;
         log_more(b);
         log_next ^= 1;
      } else
         break;
   }
   return log_buffers[0].sent || log_buffers[1].sent;
}

bool alogdev_busy(void)
{
   bool more;

   if (!log_on)
      return FALSE;
   more = log_poll();
   return script_running() ? sndclock_busy(SNDCLOCK_LOG) : more;
}

int alogdev_gaps(void)
{
   return log_gaps;
}

long alogdev_wait(void)
{
   if (!log_on)
      return 0;
   while (log_poll())
      ;
   return display_time() - log_start;
}
