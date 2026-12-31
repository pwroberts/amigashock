/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdbool.h>
#include <stddef.h>
#include "musfile.h"
#include "musplay.h"

#define QUEUE     4
#define MOST_WAIT 12              /* so that mus_time is never far behind */

/* Where each voice is heard, if nothing else is there: channels 0 and 3 are left, 1 and 2 right. A spoken log takes 0 and 1,
   and effects try those first too, so the two most important voices are on the others. */
static const unsigned char home[MUS_VOICES] = { 2, 3, 0, 1 };

static struct track {            /* a sequence that is being played */
   const unsigned char *at;
   int left, voices, shift;      /* shift: its voice 0 is that voice */
   int from;                     /* when it began, in the piece's time */
} piece, layer;

static struct voice {
   signed char channel;          /* where it sounds, or -1 */
   bool on;                      /* a note was begun that hasn't been let go */
   int volume, release;          /* volume in quarters */
   int period;
} voices[MUS_VOICES];

static const struct mus_machine *hw;
static const struct mus *theme;
static struct { unsigned char seq, layer; } queue[QUEUE];
static int percent = 100, next_layer = MUS_NONE;
static unsigned before;          /* the free channels last time */

volatile int mus_playing = -1, mus_time, mus_length, mus_waiting;
volatile int mus_started;
volatile unsigned mus_begun;

static int get16(const unsigned char *p) { return p[0] << 8 | p[1]; }
static long get32(const unsigned char *p) { return (long)((unsigned)get16(p) << 16 | get16(p + 2)); }

long mus_head(const unsigned char *f, long *pcm_bytes)
{
   if (get32(f) != MUS_MAGIC || get16(f + 4) != MUS_VERSION)
      return 0;
   *pcm_bytes = get32(f + 16);
   return MUS_HEADER + MUS_TABLE + (long)get16(f + 6) * MUS_SAMPLE + (long)get16(f + 8) * MUS_SEQ + get32(f + 12) * MUS_EVENT;
}

void mus_open(struct mus *m, const unsigned char *f, const signed char *pcm, struct mus_sample *room)
{
   const unsigned char *p = f + MUS_HEADER + MUS_TABLE;

   m->table = f + MUS_HEADER;
   m->samples = get16(f + 6);
   m->sequences = get16(f + 8);
   m->sample = room;
   for (int i = 0; i < m->samples; i++, p += MUS_SAMPLE) {
      room[i].data = pcm + get32(p);
      room[i].words = get16(p + 4);
      room[i].loop = get16(p + 6);
      room[i].loop_words = get16(p + 8);
   }
   m->seqs = p;
   m->events = p + m->sequences * MUS_SEQ;
}

static int scaled(int volume) { return volume * percent / 400; }

static void quiet(struct voice *v)
{
   if (v->channel >= 0)
      hw->stop(v->channel);
   v->channel = -1;
   v->on = false;
   v->release = 0;
}

static int open_track(struct track *t, int seq, int from)
{
   const unsigned char *s;

   t->left = 0;
   if (seq < 0 || seq >= theme->sequences)
      return false;
   s = theme->seqs + seq * MUS_SEQ;
   t->at = theme->events + get32(s) * MUS_EVENT;
   t->left = get16(s + 4);
   t->voices = get16(s + 8);
   t->shift = 0;
   t->from = from;
   return true;
}

static int length_of(int seq)
{
   int n = seq < theme->sequences ? get16(theme->seqs + seq * MUS_SEQ + 6) : 0;

   return n > 0 ? n : 4 * MUS_RATE;
}

/* A layer gets the voices that the piece doesn't have, or else its last one. */
static void begin_layer(int seq, int from)
{
   layer.left = 0;
   if (seq == MUS_NONE || !open_track(&layer, seq, from))
      return;
   layer.shift = piece.voices < MUS_VOICES ? piece.voices : MUS_VOICES - 1;
   for (int i = layer.shift; i < MUS_VOICES; i++)
      quiet(&voices[i]);
}

static void begin(int seq, int with)
{
   int was = layer.left > 0 || layer.shift ? layer.shift : MUS_VOICES;

   open_track(&piece, seq, 0);
   mus_playing = seq;
   mus_length = length_of(seq);
   mus_time = 0;
   mus_begun++;
   next_layer = MUS_NONE;
   for (int i = was; i < MUS_VOICES; i++)          /* a layer's note doesn't go on */
      if (!voices[i].release && voices[i].on)
         voices[i].release = 16;
   layer.shift = 0;
   begin_layer(with, 0);
}

void mus_start(const struct mus_machine *machine, const struct mus *m, int seq, int with)
{
   mus_stop();
   hw = machine;
   theme = m;
   before = 0;
   layer.shift = 0;
   begin(seq, with);
   mus_started = 1;
}

void mus_stop(void)
{
   if (hw != NULL)
      for (int i = 0; i < MUS_VOICES; i++)
         quiet(&voices[i]);
   mus_playing = -1;
   mus_waiting = 0;
   piece.left = layer.left = 0;
   next_layer = MUS_NONE;
}

int mus_queue(int seq, int with)
{
   if (mus_waiting == QUEUE)
      return false;
   queue[mus_waiting].seq = seq;
   queue[mus_waiting].layer = with;
   mus_waiting++;
   return true;
}

void mus_layer(int seq) { next_layer = seq; }

void mus_volume(int p)
{
   percent = p;
   for (int i = 0; i < MUS_VOICES; i++)
      if (voices[i].channel >= 0 && voices[i].on)
         hw->change(voices[i].channel, 0, scaled(voices[i].volume));
}

/* The channel for a note: the voice's own. If something else is there, the one of the least important voice. */
static int channel_for(int v, unsigned free)
{
   int have[MUS_VOICES];
   unsigned taken = 0;

   for (int i = 0; i <= v; i++) {
      have[i] = -1;
      if (free & 1 << home[i])
         have[i] = home[i];
   }
   for (int i = 0; i <= v; i++) {
      if (have[i] < 0)
         for (int j = MUS_VOICES - 1; j > i; j--)
            if ((free & ~taken) & 1 << home[j]) {
               have[i] = home[j];
               break;
            }
      if (have[i] >= 0 && taken & 1 << have[i])
         have[i] = -1;                              /* a more important voice went there */
      if (have[i] >= 0)
         taken |= 1 << have[i];
   }
   return have[v];
}

static void event(const unsigned char *e, int shift, int most, unsigned free)
{
   int v = (e[2] & 15) + shift, c;
   struct voice *x;

   if (v >= most)
      return;
   x = &voices[v];
   switch (e[2] >> 4) {
      case MUS_NOTE:
         c = channel_for(v, free);
         if (x->channel >= 0 && x->channel != c)
            hw->stop(x->channel);
         for (int i = 0; i < MUS_VOICES; i++)
            if (i != v && c >= 0 && voices[i].channel == c)
               voices[i].channel = -1;
         x->channel = c;
         x->on = true;
         x->release = 0;
         x->volume = e[6] * 4;
         x->period = get16(e + 4);
         if (c >= 0 && e[3] < theme->samples)
            hw->note(c, &theme->sample[e[3]], x->period, scaled(x->volume));
         break;
      case MUS_CHANGE:
         if (!x->on || x->release)
            break;
         x->volume = e[6] * 4;
         x->period = get16(e + 4);
         if (x->channel >= 0)
            hw->change(x->channel, x->period, scaled(x->volume));
         break;
      case MUS_RELEASE:
         if (x->on)
            x->release = e[7];
         break;
   }
}

static void run_track(struct track *t, int most, unsigned free)
{
   while (t->left > 0 && get16(t->at) + t->from <= mus_time) {
      event(t->at, t->shift, most, free);
      t->at += MUS_EVENT;
      t->left--;
   }
}

int mus_tick(int ticks)
{
   unsigned free;
   int wait;

   if (mus_playing < 0)
      return 0;
   free = hw->free_channels();
   for (int i = 0; i < MUS_VOICES; i++) {
      struct voice *v = &voices[i];

      if (v->channel >= 0 && !(free & 1 << v->channel))
         v->channel = -1;                          /* an effect took it */
      if (v->release) {
         v->volume -= v->release * ticks;
         if (v->volume <= 0)
            quiet(v);
         else if (v->channel >= 0)
            hw->change(v->channel, 0, scaled(v->volume));
      }
   }
   before = free;
   mus_time += ticks;
   if (next_layer != MUS_NONE && mus_time >= mus_length / 2) {
      begin_layer(next_layer, mus_length / 2);
      next_layer = MUS_NONE;
   }
   run_track(&piece, layer.left > 0 || layer.shift ? layer.shift : MUS_VOICES, free);
   run_track(&layer, MUS_VOICES, free);
   if (mus_time >= mus_length) {
      int over = mus_time - mus_length;

      if (mus_waiting > 0) {
         int seq = queue[0].seq, with = queue[0].layer;

         mus_waiting--;
         for (int i = 0; i < mus_waiting; i++)
            queue[i] = queue[i + 1];
         begin(seq, with);
      } else                                       /* the game had no time to choose */
         begin(mus_playing, MUS_NONE);
      mus_time = over;
      run_track(&piece, layer.left > 0 || layer.shift ? layer.shift : MUS_VOICES, free);
      run_track(&layer, MUS_VOICES, free);
   }
   wait = mus_length - mus_time;
   if (next_layer != MUS_NONE && mus_length / 2 - mus_time < wait)
      wait = mus_length / 2 - mus_time;
   if (piece.left > 0 && get16(piece.at) - mus_time < wait)
      wait = get16(piece.at) - mus_time;
   if (layer.left > 0 && get16(layer.at) + layer.from - mus_time < wait)
      wait = get16(layer.at) + layer.from - mus_time;
   for (int i = 0; i < MUS_VOICES; i++)
      if (voices[i].release && wait > 2)
         wait = 2;
   return wait < 1 ? 1 : wait > MOST_WAIT ? MOST_WAIT : wait;
}
