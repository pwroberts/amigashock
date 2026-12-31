/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Arranges a theme for Paula's four voices.

   The original has up to five instruments and a drum kit at once. Here each sequence of a theme gets:
   - one voice for the drums. Everything that is hit at once is one sample, with what still rings from the hit before;
   - the others for the instruments, the most important ones first. Chords become one sample where there
     are more notes than voices. What finds no voice is left out, or fills the gaps of the last voice.
   Bends and swells are done while playing, and so is the end of a note: its sample is as long as the longest note needs. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "musfile.h"
#include "fm.h"
#include "convert.h"
#include "plans.h"
#include "loops.h"
#include "mathfn.h"
#include <stdbool.h>


#define CLOCK      3546895L
#define MAX_SEQS   80
#define MAX_NOTES  1600          /* in a sequence */
#define MAX_BENDS  1400
#define MAX_KEYS   300
#define MAX_KITS   700
#define MAX_EVENTS 5000          /* in a sequence */
#define DRUMS      9             /* the drums' channel */
#define KIT_MOST   6             /* drums in one sample */
#define DRUM_PERIOD 127
#define LEGATO     14            /* ticks that notes of one part may overlap without needing two voices */
#define HERE(x)    ((int)(sizeof(x) / sizeof((x)[0])))


struct note {
   short t, dur, level;          /* level: how much below full, in 1/16 dB */
   short key;                    /* its sample: of an instrument, or of the drums */
   unsigned char ch, prog, pitch, high;      /* high: the pitch it is bent to at most */
   unsigned char graph;          /* the driver's idea of its velocity */
   unsigned char more, chord[3]; /* other notes in the same sample, by their distance */
   signed char voice;            /* -1: left out */
};

struct bend { short t, value; unsigned char ch, volume; };

struct seq {
   int id, notes, bends, length, voices;
   struct note *note;
   struct bend *bend;
};

struct key {                     /* a sample of an instrument */
   unsigned char prog, more, chord[3], top;
   short low;
   long ticks;                   /* how long at the top note's speed */
   short level;                  /* its peak */
   double rise;                  /* seconds until it is loud */
   bool slow;                    /* that is long */
   int way;                      /* how it is made */
   int sample;
};

struct kit {                     /* a sample of the drums */
   unsigned char now, tail, drum[KIT_MOST], rest[KIT_MOST], ago[KIT_MOST];
   long level[KIT_MOST], rest_level[KIT_MOST];
   int count, gap, use, peak, order;
   int need;                     /* the longest gap of all that use it */
   int sample;
};

struct plan;

struct drum { bool there; short ring; float loud; };   /* ring: ticks until it can't be heard */

struct sample { long at; int words, loop, loop_words; };

struct work {
   const struct mus_settings *how;
   const unsigned char *instrument[128], *drum[128];
   struct drum drums[128];
   short loud[128];              /* of an instrument, 1/16 dB */
   float rise[128];
   struct seq seq[MAX_SEQS];
   int seqs;
   struct key *key;
   int keys;
   struct kit *kit;
   int kits;
   struct sample sample[256];
   int samples;
   signed char *pcm;
   long pcm_len, pcm_size;
   int *buf;                     /* samples of the chip */
   int *low;                     /* and of Paula */
   long buf_len, low_len;
   const short *filter;
   int taps;
   const struct plan *plan;      /* what was found out about this theme before, or NULL */
   double bar;
   double loop_from, loop_time;  /* seconds: a longer note is a loop, if it still sounds then */
   bool counting, failed;
};

#define BUF   (FM_RATE * 7 / 2L)
#define PHASES 16
#define LONGEST 3.3              /* seconds */
#define LOW   ((long)(LONGEST * CLOCK / DRUM_PERIOD + 1000))      /* and what comes of them */

static int be16(const unsigned char *p) { return p[0] << 8 | p[1]; }
static long be32(const unsigned char *p) { return (long)((unsigned)be16(p) << 16 | be16(p + 2)); }
static int le16(const unsigned char *p) { return p[1] << 8 | p[0]; }

static int db16(double x)        /* a level as 1/16 dB */
{
   return x < 1e-6 ? -1920 : (int)fn_floor(20 * 16 / 2.30258509299404568402 * fn_log(x) + .5);
}

static double undb16(int d) { return fn_exp(d / 320. * 2.302585093); }

/* 2 to the power of n / 12. */
static double half_tones(int n)
{
   static double table[256];

   if (n < -128 || n > 127)
      return fn_exp(n / 12. * fn_log(2.));
   if (table[n + 128] == 0)
      table[n + 128] = fn_exp(n / 12. * fn_log(2.));
   return table[n + 128];
}

/* ---- reading ---- */

static bool instruments(struct work *w, const unsigned char *d, long len)
{
   for (long p = 0; p + 6 <= len; p += 6) {
      long at;

      if (d[p + 1] == 255)
         return p > 0;
      at = le16(d + p + 2) | (long)le16(d + p + 4) << 16;
      if (at + 14 > len || at + le16(d + at) > len || (d[at] > 14 && at + 25 > len))
         return false;
      if (d[p] < 128 && d[p + 1] == 0)
         w->instrument[d[p]] = d + at;
      else if (d[p] < 128 && d[p + 1] == 127)
         w->drum[d[p]] = d + at;
   }
   return false;
}

/* The driver scales in decibels. */
static int level_of(int graph, int volume)
{
   return 600 - (int)(600L * graph * volume / (127 * 127));      /* 37.5 dB in all */
}

static long number(const unsigned char **p, const unsigned char *end)
{
   long v = 0;

   while (*p < end) {
      int c = *(*p)++;

      v = v << 7 | (c & 127);
      if (c < 128)
         break;
   }
   return v;
}

/* The notes, bends and swells of one sequence, and its length. */
static bool read_seq(struct work *w, struct seq *s, const unsigned char *p, long len)
{
   const unsigned char *end = p + len;
   unsigned char prog[16] = { 0 }, volume[16];
   short most[16] = { 0 };
   struct note *n;
   struct bend *b;
   long t = 0;
   double bar = 0, us = 500000, beats = 4;

   memset(volume, 100, sizeof(volume));
   s->note = n = malloc(MAX_NOTES * sizeof(*n));
   s->bend = b = malloc(MAX_BENDS * sizeof(*b));
   if (n == NULL || b == NULL)
      return false;
   while (p < end) {
      int c = *p, ch = c & 15;

      if (c < 128) {
         t += c;
         p++;
         continue;
      }
      if (end - p < 2)
         break;
      p++;
      switch (c >> 4) {
         case 9: {
            int pitch = p[0] & 127, velocity = p[1] & 127;
            long dur;

            p += 2;
            dur = number(&p, end);
            if (s->notes < MAX_NOTES && t < 32000) {
               memset(&n[s->notes], 0, sizeof(*n));
               n[s->notes].t = t;
               n[s->notes].dur = dur < 1 ? 1 : dur > 32000 - t ? 32000 - t : dur;
               n[s->notes].ch = ch;
               n[s->notes].prog = prog[ch];
               n[s->notes].pitch = n[s->notes].high = pitch;
               n[s->notes].graph = 82 + (velocity >> 3) * 3;
               n[s->notes].level = level_of(n[s->notes].graph, volume[ch]);
               s->notes++;
            }
            break;
         }
         case 11:
         case 14: {
            bool pitch = c >> 4 == 14;
            int v = pitch ? (p[0] | p[1] << 7) - 8192 : p[1];

            if ((pitch || p[0] == 7) && t < 32000) {
               if (!pitch)
                  volume[ch] = v;
               else if (abs(v) > most[ch])
                  most[ch] = abs(v);
               if (s->bends > 0 && b[s->bends - 1].t == t && b[s->bends - 1].ch == ch && b[s->bends - 1].volume == !pitch)
                  s->bends--;
               if (s->bends < MAX_BENDS) {
                  b[s->bends].t = t;
                  b[s->bends].ch = ch;
                  b[s->bends].volume = !pitch;
                  b[s->bends++].value = v;
               }
            }
            p += 2;
            break;
         }
         case 8:
         case 10:
            p += 2;
            break;
         case 12:
            prog[ch] = *p & 127;
            p++;
            break;
         case 13:
            p++;
            break;
         default: {
            int what = c == 255 ? *p++ : -1;
            long size = number(&p, end);

            if (what == 81 && size == 3 && end - p >= 3)
               us = (double)(p[0] << 16 | p[1] << 8 | p[2]);
            else if (what == 88 && size >= 2 && end - p >= 2)
               beats = p[0] * 4. / (1 << (p[1] & 7));
            if (size < 0 || size > end - p)
               size = end - p;
            p += size;
            if (what == 47)
               end = p;
         }
      }
   }
   /* The big bends are an octave wide, as the theme's own set-up says. The small ones are drawn a little bigger than on the PC. */
   for (int i = 0; i < s->bends; i++)
      if (!b[i].volume)
         b[i].value = (short)((long)b[i].value * (most[b[i].ch] > 1000 ? 1200 : 450) / 8192);
   bar = beats * us * 120 / 1e6;
   if (s->notes == 0 && w->bar > 0)
      s->length = (int)(4 * w->bar + .5);
   else {
      int bars = (int)(t / bar + .5);

      s->length = (int)((bars < 1 ? 1 : bars) * bar + .5);
   }
   if (s == w->seq)
      w->bar = bar;
   return true;
}

/* ---- arranging ---- */

static int by_time(const void *a, const void *b)
{
   const struct note *x = a, *y = b;

   return x->t != y->t ? x->t - y->t : x->ch != y->ch ? x->ch - y->ch : x->pitch - y->pitch;
}

static void drop(struct seq *s)          /* what has voice -1 */
{
   int k = 0;

   for (int i = 0; i < s->notes; i++)
      if (s->note[i].voice >= 0)
         s->note[k++] = s->note[i];
   s->notes = k;
}

/* Two channels with the same notes are one, a little louder. */
static void join_doubles(struct seq *s)
{
   int there = 0;

   for (int i = 0; i < s->notes; i++)
      there |= 1 << s->note[i].ch;
   for (int a = 0; a < 16; a++)
      for (int b = a + 1; b < 16; b++) {
         int all = 0, same = 0;

         if (a == DRUMS || b == DRUMS || !(there & 1 << a) || !(there & 1 << b))
            continue;
         for (int pass = 0; pass < 2; pass++) {
            if (pass == 1 && (all < 3 || same * 10 < all * 7))
               break;
            for (int i = 0; i < s->notes; i++) {
               struct note *x = &s->note[i];

               if (x->ch != b || x->voice < 0)
                  continue;
               all += pass == 0;
               for (int j = i - 1; j >= 0 && s->note[j].t >= x->t - 3; j--)
                  if (s->note[j].ch == a && s->note[j].pitch == x->pitch && s->note[j].voice >= 0) {
                     same += pass == 0;
                     if (pass == 1) {
                        x->voice = -1;
                        if (x->level < s->note[j].level + 48)
                           s->note[j].level = s->note[j].level > 40 ? s->note[j].level - 40 : 0;
                     }
                     goto found;
                  }
               for (int j = i + 1; j < s->notes && s->note[j].t <= x->t + 3; j++)
                  if (s->note[j].ch == a && s->note[j].pitch == x->pitch && s->note[j].voice >= 0) {
                     same += pass == 0;
                     if (pass == 1)
                        x->voice = -1;
                     break;
                  }
            found:;
            }
         }
      }
   drop(s);
}

/* A bit for each channel that has any bends, or changes of its volume. */
static int bent_channels(const struct seq *s)
{
   int channels = 0;

   for (int b = 0; b < s->bends; b++)
      channels |= 1 << s->bend[b].ch;
   return channels;
}

/* How many notes sound at once at most. */
static int most_at_once(const struct seq *s, int ch)
{
   int most = 0, longest = 0;

   for (int i = 0; i < s->notes; i++) {
      int n = 0;

      if (s->note[i].dur > longest)
         longest = s->note[i].dur;

      if (s->note[i].ch == DRUMS || (ch >= 0 && s->note[i].ch != ch))
         continue;
      for (int j = i; j >= 0 && s->note[j].t + longest > s->note[i].t + 2; j--)
         if (s->note[j].ch != DRUMS && (ch < 0 || s->note[j].ch == ch) && s->note[j].t + s->note[j].dur > s->note[i].t + 2)
            n++;
      if (n > most)
         most = n;
   }
   return most;
}

/* The notes of a chord become one, if they start together. */
static void bake(struct seq *s, int ch)
{
   for (int i = 0; i < s->notes; i++) {
      struct note *x = &s->note[i];

      if (x->ch != ch || x->voice < 0)
         continue;
      for (int j = i + 1; j < s->notes && s->note[j].t <= x->t + 2; j++) {
         struct note *y = &s->note[j];

         if (y->ch != ch || y->voice < 0 || y->pitch == x->pitch)
            continue;
         if (y->pitch < x->pitch) {          /* a little late, but lower */
            for (int k = 0; k < x->more; k++)
               x->chord[k] += x->pitch - y->pitch;
            if (x->more < 3)
               x->chord[x->more++] = x->pitch - y->pitch;
            x->pitch = y->pitch;
         } else if (x->more < 3)
            x->chord[x->more++] = y->pitch - x->pitch;
         if (y->level < x->level)
            x->level = y->level;
         if (y->dur > x->dur)
            x->dur = y->dur;
         y->voice = -1;
      }
      for (int a = 0; a < x->more; a++)      /* one order for all */
         for (int b = a + 1; b < x->more; b++)
            if (x->chord[b] < x->chord[a]) {
               int c = x->chord[a];

               x->chord[a] = x->chord[b];
               x->chord[b] = c;
            }
   }
   drop(s);
}

static void loudness(struct work *w, int prog)
{
   double sum = 0;
   long n = FM_RATE / 6;

   if (w->loud[prog] != 0 || w->instrument[prog] == NULL)
      return;
   memset(w->buf, 0, n * sizeof(int));
   fm_note(w->instrument[prog], 57, n, w->buf, 0);
   for (long i = 0; i < n; i += 5)
      sum += (double)w->buf[i] * w->buf[i];
   w->loud[prog] = db16(fn_sqrt(sum / (n / 5.)) + 1);
}

static bool cymbal(int d)
{
   return d == 42 || d == 44 || d == 46 || d == 49 || (d >= 51 && d <= 59) || d == 69 || d == 70 || d >= 80;
}

/* Gives each note a voice, or none. The voices are in order of what matters most. two: the drums get two of them. */
static void share(struct work *w, struct seq *s, int voices, bool two)
{
   int rank[16], order[16], parts = 0, free_voice[MUS_VOICES], n_free = 0;
   long score[16];
   struct { int end, rank, note; } on[MUS_VOICES];
   bool drums = false;

   for (int c = 0; c < 16; c++) {
      long sum = 0, high = 0, covered = 0;
      int n = 0, kinds = 0;
      unsigned char seen[128] = { 0 };

      for (int i = 0; i < s->notes; i++)
         if (s->note[i].ch == c) {
            if (c == DRUMS) {
               drums = true;
               continue;
            }
            loudness(w, s->note[i].prog);
            sum += w->loud[s->note[i].prog] - s->note[i].level;
            high += s->note[i].pitch;
            covered += s->note[i].dur;
            kinds += !seen[s->note[i].pitch]++;
            n++;
         }
      if (n == 0)
         continue;
      score[c] = sum / n;
      high /= n;
      if (high < 48)                       /* a bass */
         score[c] += 64;
      else if (kinds > 4)                  /* a tune */
         score[c] += 64;
      if (kinds == 1 && n > 8)             /* a pulse */
         score[c] -= 64;
      if (covered < s->length / 6)
         score[c] -= 64;
      order[parts++] = c;
   }
   for (int i = 0; i < parts; i++)
      for (int j = i + 1; j < parts; j++)
         if (score[order[j]] > score[order[i]]) {
            int c = order[i];

            order[i] = order[j];
            order[j] = c;
         }
   for (int i = 0; i < parts; i++)
      rank[order[i]] = i;
   if (voices == 1)
      drums = drums && parts == 0;
   for (int v = 0; v < voices; v++)
      if (!(drums && (v == (voices == 1 ? 0 : 2) || (two && v == 3))))
         free_voice[n_free++] = v;
   s->voices = drums && voices > 1 ? 3 + two : 0;
   for (int v = 0; v < MUS_VOICES; v++)
      on[v].end = on[v].note = -1;
   for (int i = 0; i < s->notes; ) {
      int to = i;

      while (to < s->notes && s->note[to].t == s->note[i].t)
         to++;
      for (int r = 0; r < parts; r++)
         for (int k = i; k < to; k++) {
            struct note *x = &s->note[k];
            int v = -1, home;

            if (x->ch == DRUMS || rank[x->ch] != r)
               continue;
            x->voice = -1;
            home = r < n_free ? r : -1;
#define ON(f) on[free_voice[f]]
#define IDLE(f) (ON(f).end <= x->t + 2 && !(ON(f).note >= 0 && s->note[ON(f).note].t == x->t))
            if (home >= 0 && (IDLE(home) || (ON(home).rank > r && ON(home).end <= x->t + LEGATO)))
               v = home;                                     /* also when a guest is only just ending */
            for (int f = n_free - 1; v < 0 && f >= 0; f--) { /* not one whose own part has a note now, too */
               bool wanted = false;

               for (int j = i; j < to; j++)
                  wanted |= s->note[j].ch != DRUMS && rank[s->note[j].ch] == f && f > r;
               if (IDLE(f) && !wanted)
                  v = f;
            }
            if (v < 0 && home >= 0 && ON(home).rank == r && ON(home).end <= x->t + LEGATO && s->note[ON(home).note].t < x->t)
               v = home;                                     /* its own last note is only just ending */
            for (int f = n_free - 1; v < 0 && f >= 0; f--)
               if (IDLE(f))
                  v = f;
            if (v < 0 && home >= 0 && s->note[ON(home).note].t < x->t)
               v = home;                                     /* its own part's older note ends, or a guest's */
            for (int f = n_free - 1; v < 0 && f >= 0; f--)
               if (ON(f).rank > r)
                  v = f;
            if (v < 0)
               continue;
            if (ON(v).note >= 0 && ON(v).end > x->t) {       /* cut it short */
               struct note *y = &s->note[ON(v).note];

               if (y->t == x->t)
                  y->voice = -1;
               else
                  y->dur = x->t - y->t;
            }
            x->voice = free_voice[v];
            ON(v).end = x->t + x->dur;
            ON(v).rank = r;
            ON(v).note = k;
            if (x->voice >= s->voices)
               s->voices = x->voice + 1;
         }
      i = to;
   }
   for (int i = 0; i < s->notes; i++)
      if (s->note[i].ch == DRUMS)
         s->note[i].voice = !drums ? -1 : voices == 1 ? 0 : two && cymbal(s->note[i].pitch) ? 3 : 2;
   if (s->voices == 0 && s->notes > 0)
      s->voices = 1;
   drop(s);
   /* An overdriven guitar's notes are a little apart, or they run into each other. */
   for (int i = 0; i < s->notes; i++)
      if (s->note[i].ch != DRUMS && (s->note[i].prog == 29 || s->note[i].prog == 30))
         for (int j = i + 1; j < s->notes; j++)
            if (s->note[j].voice == s->note[i].voice) {
               int gap = (s->note[j].t - s->note[i].t) * 27 / 32;

               if (s->note[j].prog == s->note[i].prog && s->note[i].dur > gap)
                  s->note[i].dur = gap > 1 ? gap : 1;
               break;
            }
}

/* How long a drum can be heard. */
static struct drum *drum(struct work *w, int d)
{
   struct drum *r = &w->drums[d];
   long n = FM_RATE / 2, block = FM_RATE / 60;
   double most = 0;

   if (r->there || w->drum[d] == NULL)
      return r;
   r->there = true;
   memset(w->buf, 0, n * sizeof(int));
   fm_note(w->drum[d], 0, n, w->buf, 0);
   for (long at = 0; at + block <= n; at += block) {
      double sum = 0;

      for (long i = 0; i < block; i += 3)
         sum += (double)w->buf[at + i] * w->buf[at + i];
      if (sum > most)
         most = sum;
      if (sum * 400 > most && most > 0)
         r->ring = at / block * 2 + 2;
   }
   r->loud = (float)fn_sqrt(most / (block / 3.)) / 1000;
   return r;
}

/* The drums' notes become hits: all that starts within 4 ticks, on top of what rings from the hit before. */
static bool hits(struct work *w, struct seq *s, int voice)
{
   struct kit k, before;
   int before_at = -1;
   struct note *last = NULL;

   memset(&before, 0, sizeof(before));
   for (int i = 0; i < s->notes; ) {
      struct note *x = &s->note[i];
      int j, found, away = 0;

      if (x->ch != DRUMS || x->voice != voice) {          /* or it is part of a hit already */
         i++;
         continue;
      }
      memset(&k, 0, sizeof(k));
      for (j = i; j < s->notes && s->note[j].t <= x->t + 4; j++) {
         struct note *y = &s->note[j];
         int at;

         if (y->ch != DRUMS || y->voice != voice)
            continue;
         if (j != i)
            y->voice = -1;
         if (w->drum[y->pitch] == NULL)
            continue;
         for (at = 0; at < k.now && k.drum[at] < y->pitch; at++)
            ;
         if (at < k.now && k.drum[at] == y->pitch) {
            if (y->level < k.level[at])
               k.level[at] = y->level;
            continue;
         }
         if (k.now == KIT_MOST)
            continue;
         memmove(&k.drum[at + 1], &k.drum[at], k.now - at);
         memmove(&k.level[at + 1], &k.level[at], (k.now - at) * sizeof(k.level[0]));
         k.drum[at] = y->pitch;
         k.level[at] = y->level;
         k.now++;
      }
      if (k.now == 0) {
         x->voice = -1;
         i++;
         continue;
      }
      if (before_at >= 0)
         for (int d = 0; d < before.now; d++) {
            int ago = x->t - before_at;
            bool again = false;

            for (int e = 0; e < k.now; e++)
               again |= k.drum[e] == before.drum[d];
            if (again || ago + 2 > drum(w, before.drum[d])->ring)
               continue;
            k.rest[k.tail] = before.drum[d];
            k.rest_level[k.tail] = before.level[d];
            k.ago[k.tail++] = (ago + 1) / 3 * 3;
         }
      for (found = 0; found < w->kits; found++)
         if (w->kit[found].now == k.now && w->kit[found].tail == k.tail && memcmp(w->kit[found].drum, k.drum, k.now) == 0
             && memcmp(w->kit[found].rest, k.rest, k.tail) == 0 && memcmp(w->kit[found].ago, k.ago, k.tail) == 0)
            break;
      if (found == w->kits) {
         if (w->kits == MAX_KITS)
            return false;
         w->kit[w->kits] = k;
         memset(w->kit[w->kits].level, 0, sizeof(k.level));
         memset(w->kit[w->kits++].rest_level, 0, sizeof(k.rest_level));
      }
      for (int d = 0; d < k.now; d++) {
         w->kit[found].level[d] += k.level[d];
         away += k.level[d];
      }
      for (int d = 0; d < k.tail; d++)
         w->kit[found].rest_level[d] += k.rest_level[d];
      w->kit[found].count++;
      if (last != NULL && x->t - before_at > w->kit[last->key].gap)
         w->kit[last->key].gap = x->t - before_at;
      x->key = found;
      x->level = away / k.now;
      last = x;
      before = k;
      before_at = x->t;
      i++;
   }
   if (last != NULL)
      w->kit[last->key].gap = 60;
   return true;
}

static bool arrange(struct work *w, struct seq *s, int voices)
{
   struct note *less;
   int room, baked = 0, bent_ones = bent_channels(s);
   bool two;

   qsort(s->note, s->notes, sizeof(struct note), by_time);
   for (int i = 0; i < s->notes; i++) {
      struct note *x = &s->note[i];

      if (x->t >= s->length || (x->ch != DRUMS && w->instrument[x->prog] == NULL))
         x->voice = -1;
      else if (x->dur > s->length - x->t)
         x->dur = s->length - x->t;
   }
   drop(s);
   join_doubles(s);
   room = voices;
   for (int i = 0; i < s->notes; i++)
      if (s->note[i].ch == DRUMS && voices > 1)
         room = voices - 1;
   for (;;) {
      int best = -1, most = 1;

      if (most_at_once(s, -1) <= room)
         break;
      for (int c = 0; c < 16; c++) {
         int chords = 0;

         if (c == DRUMS || baked & 1 << c)
            continue;
         for (int i = 1; i < s->notes; i++)
            if (s->note[i].ch == c && s->note[i - 1].ch == c && s->note[i].t <= s->note[i - 1].t + 2)
               chords++;
         if (chords > most) {
            most = chords;
            best = c;
         }
      }
      if (best < 0)
         break;
      bake(s, best);
      baked |= 1 << best;
   }
   for (int i = 0; i < s->notes; i++) {        /* how far up the bends go */
      struct note *x = &s->note[i];
      int up = 0, now = 0;

      if (x->ch == DRUMS || !(bent_ones & 1 << x->ch))
         continue;
      for (int b = 0; b < s->bends && s->bend[b].t < x->t + x->dur; b++)
         if (s->bend[b].ch == x->ch && !s->bend[b].volume) {
            now = s->bend[b].value;
            if (s->bend[b].t <= x->t)
               up = now;
            else if (now > up)
               up = now;
         }
      x->high = x->pitch + (up > 0 ? (up + 99) / 100 : 0);
   }
   two = voices == 4 && room == 3 && most_at_once(s, -1) <= 2;
   share(w, s, voices, two);
   for (int v = voices == 1 ? 0 : 2; v < (voices == 1 ? 1 : two ? 4 : 3); v++)
      if (!hits(w, s, v))
         return false;
   drop(s);
   less = realloc(s->note, (s->notes + 1) * sizeof(struct note));
   if (less != NULL)
      s->note = less;
   return true;
}

/* ---- samples ---- */

/* The ways to make a sample, the best one first, and then cheaper ones that will do for sounds with less treble. */
static const struct way { int coarse; double reach; } ways[] = { { 0, 3.5 }, { 0, 1.6 }, { 1, 3.5 }, { 1, 1.6 } };

static struct { int period, way, taps; short *filter; } filters[31];      /* for all tunes */

/* A low-pass filter for a period of Paula, as PHASES sets of taps. False if this way isn't for this period. */
static bool make_filter(struct work *w, int period, int way)
{
   double rate = (double)CLOCK / period, from = (double)FM_RATE / (1 << ways[way].coarse), cut = .46 * rate / from;
   short *filter;
   int half, n;

   if (from < rate)
      return false;
   for (n = 0; n < HERE(filters) - 1 && filters[n].period != 0; n++)
      if (filters[n].period == period && filters[n].way == way) {
         w->filter = filters[n].filter;
         w->taps = filters[n].taps;
         return true;
      }
   if (cut > .46)
      cut = .46;
   half = (int)-fn_floor(-ways[way].reach / cut);
   w->taps = half * 2;
   free(filters[n].filter);
   filters[n].period = 0;
   filters[n].filter = filter = malloc(w->taps * PHASES * sizeof(short));
   if (filter == NULL)
      return false;
   for (int p = 0; p < PHASES; p++) {
      /* fn_sin(y) and fn_cos(z) for the next tap come from the two before */
      double x = 1 - half - (double)p / PHASES, a = PI * 2 * cut, b = PI / half;
      double sine = fn_sin(x * a), last_sine = fn_sin((x - 1) * a), cosine = fn_cos(x * b), last_cosine = fn_cos((x - 1) * b);
      double by_sine = 2 * fn_cos(a), by_cosine = 2 * fn_cos(b);

      for (int i = 0; i < w->taps; i++, x++) {
         double y = x * a, next;

         filter[p * w->taps + i] = (short)fn_floor(16384 * 2 * cut * (fn_abs(y) < 1e-6 ? 1 : sine / y) * (.5 + .5 * cosine) + .5);
         next = by_sine * sine - last_sine;
         last_sine = sine;
         sine = next;
         next = by_cosine * cosine - last_cosine;
         last_cosine = cosine;
         cosine = next;
      }
   }
   filters[n].period = period;
   filters[n].way = way;
   filters[n].taps = w->taps;
   w->filter = filter;
   return true;
}

/* n samples of the chip in w->buf become samples for a period, in w->low. Returns how many. */
static long resample(struct work *w, long n, int period, int coarse)
{
   double rate = (double)CLOCK / period, from_rate = (double)FM_RATE / (1 << coarse);
   unsigned step = (unsigned)(from_rate / rate * 65536 + .5), part = 0;
   long at = 0, out = 0, most = (long)(n * rate / from_rate), half = w->taps / 2;
   int slow = 0;
   const short *rows[PHASES];
   short edge[72];
   typedef short __attribute__((may_alias)) half_word;
   half_word *in = (half_word *)w->buf;     /* the samples move together in place, which is quicker to read */

   for (long i = 0; i < n; i++) {
      int v = w->buf[i];

      in[i] = v > 32767 ? 32767 : v < -32767 ? -32767 : v;
   }
   for (int p = 0; p < PHASES; p++)
      rows[p] = w->filter + p * w->taps;
   while (out < most) {
      long from = at - half + 1;
      const short *start;
      struct filter_loop l = { in + from, rows, w->low + out, part, step, w->taps, slow, 0 };

      if (from >= 0 && from + w->taps <= n) {
         /* as many as there is input for all taps */
         long many = (long)((n - w->taps - from) / ((step + 1) / 65536.));

         l.n = many < 1 ? 1 : many > most - out ? most - out : many;
      } else {                             /* at the ends, with silence around it */
         for (int i = 0; i < w->taps; i++)
            edge[i] = from + i >= 0 && from + i < n ? in[from + i] : 0;
         l.in = edge;
         l.n = 1;
      }
      start = l.in;
      filter_loop(&l);
      out += l.n;
      at += l.in - start;
      part = l.part;
      slow = l.slow;
   }
   return out;
}

/* Keeps w->low as a sample. Returns its peak in 1/16 dB, with 0 for the loudest one operator can be. */
static int keep(struct work *w, long n, long loop, long loop_len, int *which)
{
   struct sample *s = &w->sample[w->samples];
   int peak = 1, by;
   signed char *p;

   if (loop_len == 0) {                    /* the silent end isn't needed */
      long tail;

      for (long i = 0; i < n; i++)
         if (abs(w->low[i]) > peak)
            peak = abs(w->low[i]);
      while (n > 64 && abs(w->low[n - 1]) < peak / 200)
         n--;
      tail = n / 8 < 200 ? n / 8 : 200;
      for (long i = 0; i < tail; i++)
         w->low[n - tail + i] = w->low[n - tail + i] * (int)(tail - i) / (int)tail;
   }
   n &= ~1L;
   if (n > 131070)
      n = 131070;
   for (long i = 0; i < n; i++)
      if (abs(w->low[i]) > peak)
         peak = abs(w->low[i]);
   if (w->samples == HERE(w->sample) - 1 || w->failed)
      return w->failed = true, 0;
   if (w->pcm_len + n + 2 > w->pcm_size) {
      signed char *more = realloc(w->pcm, w->pcm_len + n + 8192);

      if (more == NULL)
         return w->failed = true, 0;
      w->pcm = more;
      w->pcm_size = w->pcm_len + n + 8192;
   }
   s->at = w->pcm_len;
   s->words = n / 2;
   s->loop = loop / 2;
   s->loop_words = loop_len / 2;
   p = w->pcm + w->pcm_len;
   by = (127 << 22) / peak;
   for (long i = 0; i < n; i++)
      p[i] = (signed char)((w->low[i] * by + (1 << 21)) >> 22);
   if (n >= 2)
      p[0] = p[1] = 0;
   w->pcm_len += n;
   *which = w->samples++;
   return db16(peak / 65536.);
}

#define TOP_PERIOD(k) ((k)->slow ? 302 : (k)->top >= 60 ? 151 : (k)->top >= 50 ? 170 : 202)

static bool sustains(const unsigned char *patch)
{
   int last = patch[0] > 14 ? 20 : 9;

   return patch[last] >> 5 & 1 && patch[last + 3] >> 4 < 9;
}

/* When an instrument is nearly as loud as it gets, in seconds. */
static double rise(struct work *w, int prog)
{
   const unsigned char *patch = w->instrument[prog];
   long block = FM_RATE / 10, n = FM_RATE * 3L;
   double level[30], most = 0;

   if (w->rise[prog] != 0)
      return w->rise[prog];
   memset(w->buf, 0, n * sizeof(int));
   fm_note(patch, 57, n, w->buf, 0);
   for (int b = 0; b < 30; b++) {
      level[b] = 0;
      for (long i = 0; i < block; i += 7)
         level[b] += (double)w->buf[b * block + i] * w->buf[b * block + i];
      if (level[b] > most)
         most = level[b];
   }
   for (int b = 0; b < 30; b++)
      if (level[b] * 2.5 >= most) {
         w->rise[prog] = (float)((b + 1) / 10.);
         break;
      }
   return w->rise[prog];
}

static double key_seconds(struct work *w, const struct key *k)
{
   double t = k->ticks / (double)MUS_RATE;

   if (k->slow)
      return t > k->rise && sustains(w->instrument[k->prog]) ? k->rise : t > LONGEST ? LONGEST : t;
   if (t > w->loop_from && sustains(w->instrument[k->prog]))
      return w->loop_from;
   return t > 1.9 ? 1.9 : t;
}

/* The same note of an instrument is often in several samples, with others and at other lengths, and in several tunes. So notes
   are kept, if there is room, from one tune to the next: w->counting is for finding out first which ones come how often. */
#define NOTES 400
static struct kept {
   const unsigned char *patch;
   short note, coarse;
   int uses;                     /* that are still to come in this tune */
   long most, have, last;        /* the longest it will be needed, how long it is, and when it was used */
   short *pcm;
} kept[NOTES];
static int kept_notes;
static long kept_bytes, kept_time;
static unsigned kept_check;

static void drop_note(struct kept *k)
{
   kept_bytes -= k->have * sizeof(short);
   free(k->pcm);
   k->pcm = NULL;
   k->have = 0;
}

void mus_forget(void)
{
   for (int i = 0; i < kept_notes; i++)
      drop_note(&kept[i]);
   kept_notes = 0;
   for (int i = 0; i < HERE(filters); i++) {
      free(filters[i].filter);
      filters[i].filter = NULL;
      filters[i].period = 0;
   }
}

/* Makes room for so many bytes: first without what this tune doesn't need, then without the longest unused. */
static bool note_room(struct work *w, const struct kept *not, long bytes)
{
   if (bytes > w->how->notes)
      return false;
   while (kept_bytes + bytes > w->how->notes) {
      struct kept *worst = NULL;

      for (int i = 0; i < kept_notes; i++) {
         struct kept *k = &kept[i];

         if (k->pcm != NULL && k != not && k->uses <= 0 && (worst == NULL || k->last < worst->last))
            worst = k;
      }
      if (worst == NULL)
         return false;
      drop_note(worst);
   }
   return true;
}

static void need_room(struct work *w, long buf, long low)
{
   if (buf > w->buf_len)
      w->buf_len = buf;
   if (low > w->low_len)
      w->low_len = low;
}

/* The longest there can be, or what need_room was told. */
static bool make_room(struct work *w, long buf, long low)
{
   free(w->buf);
   free(w->low);
   w->buf_len = buf;
   w->low_len = low;
   w->buf = malloc(buf * sizeof(int));
   w->low = malloc(low * sizeof(int));
   return w->buf != NULL && w->low != NULL;
}

/* As fm_note. */
static void add_note(struct work *w, const unsigned char *patch, int note, long n, int *out, int coarse)
{
   struct kept *k = kept;

   while (k < kept + kept_notes && (k->patch != patch || k->note != note || k->coarse != coarse))
      k++;
   if (k == kept + kept_notes && (!w->counting || k == kept + NOTES)) {
      if (!w->counting)
         fm_note(patch, note, n, out, coarse);
      return;
   }
   if (w->counting) {
      if (k == kept + kept_notes) {
         memset(k, 0, sizeof(*k));
         k->patch = patch;
         k->note = note;
         k->coarse = coarse;
         kept_notes++;
      }
      k->uses++;
      if (n > k->most)
         k->most = n;
      return;
   }
   k->uses--;
   k->last = ++kept_time;
   if (k->have < n) {
      long most = k->most > n ? k->most : n;

      drop_note(k);
      if (most > w->low_len || !note_room(w, k, most * sizeof(short)) || (k->pcm = malloc(most * sizeof(short))) == NULL) {
         fm_note(patch, note, n, out, coarse);
         return;
      }
      memset(w->low, 0, most * sizeof(int));     /* which is free until the notes are all there */
      fm_note(patch, note, most, w->low, coarse);
      for (long i = 0; i < most; i++)
         k->pcm[i] = w->low[i];
      k->have = most;
      kept_bytes += most * sizeof(short);
   }
   for (long i = 0; i < n; i++)
      out[i] += k->pcm[i];
}

/* Makes the sample in w->low in one of the ways. Returns its length, or 0. */
static long render_key(struct work *w, const struct key *k, int way, long *at, long *len)
{
   int period = TOP_PERIOD(k), coarse = ways[way].coarse;
   double rate = (double)CLOCK / period, t = key_seconds(w, k), f = 440 * half_tones(k->top - 69);
   bool loop = k->ticks / (double)MUS_RATE > t && sustains(w->instrument[k->prog]);
   long n = ((long)(t * FM_RATE) + 100) >> coarse, m;

   *at = *len = 0;
   if (!make_filter(w, period, way))
      return 0;
   if (!w->counting)
      memset(w->buf, 0, n * sizeof(int));
   add_note(w, w->instrument[k->prog], k->top, n, w->buf, coarse);
   for (int i = 0; i < k->more; i++)
      add_note(w, w->instrument[k->prog], k->top + k->chord[i], n, w->buf, coarse);
   if (w->counting) {
      need_room(w, n, (long)(n * rate / (FM_RATE >> coarse)) + 2);
      return 0;
   }
   m = resample(w, n, period, coarse);
   if (loop) {                             /* a whole number of turns, the end faded into the start */
      *len = (long)(fn_floor(w->loop_time * f) / f * rate / 2 + .5) * 2;
      *at = m - *len & ~1L;
      for (long i = 0; i < *len; i++) {
         int p = (int)(i * 256 / *len);

         w->low[*at + i] = (w->low[*at + i] * (256 - p) + w->low[*at - *len + i] * p) / 256;
      }
      m = *at + *len;
   }
   return m;
}

static void make_key(struct work *w, struct key *k)
{
   long at, len, m = render_key(w, k, k->way, &at, &len);

   if (m == 0)
      w->failed = true;
   else
      k->level = keep(w, m, at, len, &k->sample);
}

static long render_kit(struct work *w, struct kit *k)
{
   long n, most = 0;

   for (int d = 0; d < k->now; d++) {
      if (drum(w, k->drum[d])->ring > most)
         most = w->drums[k->drum[d]].ring;
   }
   if (most > k->need)
      most = k->need;
   if (most > 40)
      most = 40;
   n = most * FM_RATE / MUS_RATE + 200;
   if (!make_filter(w, DRUM_PERIOD, 1))     /* they have too much treble for less */
      return 0;
   if (!w->counting)
      memset(w->buf, 0, n * sizeof(int));
   for (int d = 0; d < k->now + k->tail; d++) {
      int x = d < k->now ? k->drum[d] : k->rest[d - k->now];
      long level = (d < k->now ? k->level[d] : k->rest_level[d - k->now]) / k->count;
      long skip = d < k->now ? 0 : k->ago[d - k->now] * (long)FM_RATE / MUS_RATE;
      int by = (int)(undb16(-(int)level) * 4096);
      int *one;

      if (w->counting) {
         add_note(w, w->drum[x], 0, n + skip, NULL, 0);
         need_room(w, n + n + skip, n);
         continue;
      }
      one = w->buf + w->buf_len - (n + skip);
      memset(one, 0, (n + skip) * sizeof(int));
      add_note(w, w->drum[x], 0, n + skip, one, 0);
      for (long i = 0; i < n; i++)
         w->buf[i] += one[skip + i] * by >> 12;
   }
   return w->counting ? 0 : resample(w, n, DRUM_PERIOD, 0);
}

static void make_kit(struct work *w, struct kit *k)
{
   long n = render_kit(w, k);
   int all = 0;

   if (n == 0) {
      w->failed = true;
      return;
   }
   for (int d = 0; d < k->now; d++)
      all += k->level[d] / k->count;
   k->peak = keep(w, n, 0, 0, &k->sample) + all / k->now;
}

/* The cheapest way that sounds the same: what it does wrong is 30 dB below the sound. That takes longer than it saves, so
   it is for plans.h. For files that has nothing about, the shorter filter does: it is never more than a little off. */
static int choose_way(struct work *w, const struct key *k)
{
   static const int cheap[] = { 3, 2 };
   long at, len, n;
   int *best;
   int found = 1;

   if (w->how->verbose != 2 && !w->how->no_plans)
      return 1;
   n = render_key(w, k, 0, &at, &len);
   best = malloc((n + 1) * sizeof(*w->low));
   if (n == 0 || best == NULL) {
      free(best);
      return 1;
   }
   memcpy(best, w->low, n * sizeof(*w->low));
   for (int i = 0; i < HERE(cheap) && found == 1; i++) {
      long m = render_key(w, k, cheap[i], &at, &len);
      double all = 0, wrong = 0;

      for (long j = 0; j < m && j < n; j++) {
         double a = best[j], d = a - w->low[j];

         all += a * a;
         wrong += d * d;
      }
      if (m > 0 && wrong * 1000 < all)
         found = cheap[i];
   }
   free(best);
   return found;
}

/* The samples of the instruments: each covers some notes, from its top one down. */
static bool plan_keys(struct work *w, int span)
{
   w->keys = 0;
   for (int again = 1; again; ) {
      struct key k;
      bool any = false;

      memset(&k, 0, sizeof(k));
      again = 0;
      for (int s = 1; s < w->seqs; s++)
         for (int i = 0; i < w->seq[s].notes; i++) {
            struct note *x = &w->seq[s].note[i];

            if (x->ch == DRUMS || x->key >= 0)
               continue;
            if (!any) {
               any = true;
               k.prog = x->prog;
               k.rise = rise(w, k.prog);
               k.slow = k.rise > .7;
               k.more = x->more;
               memcpy(k.chord, x->chord, 3);
            }
            if (x->prog == k.prog && x->more == k.more && memcmp(x->chord, k.chord, 3) == 0 && x->high > k.top)
               k.top = x->high;
         }
      if (!any)
         break;
      again = 1;
      if (w->keys == MAX_KEYS)
         return false;
      k.low = k.top;
      for (int s = 1; s < w->seqs; s++)
         for (int i = 0; i < w->seq[s].notes; i++) {
            struct note *x = &w->seq[s].note[i];
            long t;

            if (x->ch == DRUMS || x->key >= 0 || x->prog != k.prog || x->more != k.more || memcmp(x->chord, k.chord, 3) != 0
                || x->high < k.top - span)
               continue;
            x->key = w->keys;
            t = x->dur + fm_release(w->instrument[x->prog]) * (long)MUS_RATE / 1000 / 2;
            if (t > x->dur + 40)
               t = x->dur + 40;
            t = (long)(t * half_tones(x->pitch - k.top)) + 2;
            if (t > k.ticks)
               k.ticks = t;
            if (x->pitch < k.low)
               k.low = x->pitch;
         }
      w->key[w->keys++] = k;
   }
   return true;
}

/* Which drum samples there will be. The others are replaced by the ones most like them. */
/* How loud it seems: x to the power of .6. */
static float loudness_of(double x) { return x > 0 ? (float)fn_exp(fn_log(x) * .6) : 0; }

static float heard(struct work *w, int d, long level) { return loudness_of(drum(w, d)->loud * undb16(-(int)level)); }

/* How much is wrong when o is played for k. */
static float difference(struct work *w, const struct kit *k, const struct kit *o)
{
   float d = 0;

   for (int a = 0; a < k->now; a++) {
      const unsigned char *in = memchr(o->drum, k->drum[a], o->now);
      float mine = heard(w, k->drum[a], k->level[a] / k->count);

      d += in == NULL ? mine : (float)fn_abs(mine - heard(w, *in, o->level[in - o->drum] / o->count)) / 2;
   }
   for (int a = 0; a < o->now; a++)
      if (memchr(k->drum, o->drum[a], k->now) == NULL)
         d += heard(w, o->drum[a], o->level[a] / o->count);
   for (int a = 0; a < k->tail; a++)
      if (memchr(o->rest, k->rest[a], o->tail) == NULL)
         d += heard(w, k->rest[a], k->rest_level[a] / k->count) / 12;
   for (int a = 0; a < o->tail; a++)
      if (memchr(k->rest, o->rest[a], k->tail) == NULL)
         d += heard(w, o->rest[a], o->rest_level[a] / o->count) / 8;
   return d;
}

/* In which order the drum samples are worth having: each time the one that puts the most right. */
static bool order_kits(struct work *w)
{
   int n = w->kits;
   float *d = malloc((n * n + n + 1) * sizeof(float)), *now;

   if (d == NULL)
      return false;
   now = d + n * n;
   for (int i = 0; i < n; i++) {
      w->kit[i].order = 9999;
      now[i] = 1e9f;
      for (int j = 0; j < n; j++)
         d[i * n + j] = i == j ? 0 : difference(w, &w->kit[i], &w->kit[j]) * w->kit[i].count;
   }
   for (int k = 0; k < n && k < 60; k++) {
      int best = -1;
      float least = 0;

      for (int j = 0; j < n; j++) {
         float sum = 0;

         if (w->kit[j].order != 9999)
            continue;
         for (int i = 0; i < n; i++)
            sum += d[i * n + j] < now[i] ? d[i * n + j] : now[i];
         if (best < 0 || sum < least) {
            best = j;
            least = sum;
         }
      }
      w->kit[best].order = k;
      for (int i = 0; i < n; i++)
         if (d[i * n + best] < now[i])
            now[i] = d[i * n + best];
   }
   free(d);
   return true;
}

static void plan_kits(struct work *w, int most)
{
   for (int i = 0; i < w->kits; i++)
      w->kit[i].use = w->plan != NULL ? w->plan->use[i] : w->kit[i].order < most ? i : -1;
   for (int i = 0; i < w->kits && w->plan == NULL; i++) {
      struct kit *k = &w->kit[i];
      int best = -1;
      float away = 0;

      if (k->use == i)
         continue;
      for (int j = 0; j < w->kits; j++)
         if (w->kit[j].use == j) {
            float d = difference(w, k, &w->kit[j]);

            if (best < 0 || d < away) {
               away = d;
               best = j;
            }
         }
      k->use = best;
   }
   for (int i = 0; i < w->kits; i++)
      w->kit[i].need = w->kit[i].gap;
   for (int i = 0; i < w->kits; i++) {
      struct kit *k = &w->kit[i];

      if (k->use >= 0 && k->gap > w->kit[k->use].need)
         w->kit[k->use].need = k->gap;
   }
}

static long planned(struct work *w)
{
   double sum = 0;

   for (int i = 0; i < w->keys; i++)
      sum += key_seconds(w, &w->key[i]) * CLOCK / TOP_PERIOD(&w->key[i]);
   for (int i = 0; i < w->kits; i++)
      if (w->kit[i].use == i) {
         int most = 0;

         for (int d = 0; d < w->kit[i].now; d++)
            if (drum(w, w->kit[i].drum[d])->ring > most)
               most = w->drums[w->kit[i].drum[d]].ring;
         if (most > w->kit[i].need)
            most = w->kit[i].need;
         sum += (most > 40 ? 40 : most) / (double)MUS_RATE * CLOCK / DRUM_PERIOD;
      }
   return (long)sum;
}

/* ---- the file ---- */

static unsigned char *put16(unsigned char *p, long v)
{
   p[0] = v >> 8;
   p[1] = v;
   return p + 2;
}

static unsigned char *put32(unsigned char *p, long v) { return put16(put16(p, v >> 16), v); }

static int full;                 /* what is played at volume 64, in 1/16 dB */

static int volume(int level)
{
   static short table[960];
   int d = full - level, v;

   if (d <= 0)
      return 64;
   if (d >= HERE(table))
      return 0;
   if (table[d] == 0)
      table[d] = (short)(64 * undb16(-d) + .5) + 1;
   v = table[d] - 1;
   return v;
}

struct loud { short level, ticks; };

static int by_level(const void *a, const void *b) { return ((const struct loud *)b)->level - ((const struct loud *)a)->level; }

struct event { short t; unsigned char kind, voice, sample, volume, release; unsigned short period; short nr; };

static int by_event(const void *a, const void *b)
{
   const struct event *x = a, *y = b;

   return x->t != y->t ? x->t - y->t : x->nr - y->nr;
}

static int period_at(int top_period, int top, int cents)
{
   static double cents_up[100];
   int up = top * 100 - cents, part = (up % 100 + 100) % 100;
   double p;

   if (part != 0 && cents_up[part] == 0)
      cents_up[part] = fn_exp(part / 1200. * LN2);
   p = top_period * (part == 0 ? half_tones(up / 100) : half_tones((up - part) / 100) * cents_up[part]);

   return p < 124 ? 124 : p > 65535 ? 65535 : (int)(p + .5);
}

static int events(struct work *w, const struct seq *s, struct event *e)
{
   int n = 0, bent_ones = bent_channels(s);

   for (int i = 0; i < s->notes && n < MAX_EVENTS - 4; i++) {
      const struct note *x = &s->note[i];
      const struct key *k;
      int bends = bent_ones & 1 << x->ch ? s->bends : 0;
      int next = 32767, level, cents = 0, bent = 0, last, vol, now, swell = 0, first = -1;

      if (x->ch == DRUMS) {
         const struct kit *o = &w->kit[x->key];
         int relative = x->level, all = 0;

         if (o->use < 0)
            continue;
         for (int d = 0; d < o->now; d++)
            all += o->level[d] / o->count;
         relative -= all / o->now;           /* against the usual level of this hit */
         o = &w->kit[o->use];
         all = 0;
         for (int d = 0; d < o->now; d++)
            all += o->level[d] / o->count;
         e[n] = (struct event){ x->t, MUS_NOTE, x->voice, o->sample, volume(o->peak - all / o->now - relative), 0, DRUM_PERIOD, n };
         n++;
         continue;
      }
      for (int j = i + 1; j < s->notes; j++)
         if (s->note[j].voice == x->voice) {
            next = s->note[j].t;
            break;
         }
      k = &w->key[x->key];
      level = k->level - x->level;
      for (int b = 0; b < bends && s->bend[b].t <= x->t; b++)
         if (s->bend[b].ch == x->ch) {
            if (s->bend[b].volume)
               first = s->bend[b].value;
            else
               cents = s->bend[b].value;
         }
      vol = volume(level);
      e[n] = (struct event){ x->t, MUS_NOTE, x->voice, k->sample, vol, 0, period_at(TOP_PERIOD(k), k->top, x->pitch * 100 + cents), n };
      n++;
      last = x->t;
      bent = cents;
      for (int b = 0; b < bends && s->bend[b].t < x->t + x->dur && n < MAX_EVENTS - 2; b++) {
         if (s->bend[b].ch != x->ch || s->bend[b].t <= x->t)
            continue;
         if (s->bend[b].volume) {
            swell = first < 0 ? 0 : (int)(600L * x->graph * (s->bend[b].value - first) / (127 * 127));
            if (x->dur < 24)
               swell = 0;
         } else
            cents = s->bend[b].value;
         now = volume(level + swell);
         if ((abs(cents - bent) >= 4 || now != vol) && s->bend[b].t >= next)
            break;
         if (abs(cents - bent) >= 4 || now != vol) {
            struct event more = { s->bend[b].t, MUS_CHANGE, x->voice, 0, now, 0, period_at(TOP_PERIOD(k), k->top, x->pitch * 100 + cents), n };

            if (s->bend[b].t < last + 2 && e[n - 1].kind == MUS_CHANGE)      /* 60 a second are enough */
               e[n - 1].volume = more.volume, e[n - 1].period = more.period;
            else {
               e[n++] = more;
               last = s->bend[b].t;
            }
            bent = cents;
            vol = now;
         }
      }
      if (next > x->t + x->dur + 1) {
         int ticks = fm_release(w->instrument[x->prog]) * MUS_RATE / 1000;

         ticks = ticks < 3 ? 3 : ticks > 72 ? 72 : ticks;
         now = (vol * 4 + ticks - 1) / ticks;
         e[n] = (struct event){ x->t + x->dur, MUS_RELEASE, x->voice, 0, 0, now > 255 ? 255 : now < 1 ? 1 : now, 0, n };
         n++;
      }
   }
   qsort(e, n, sizeof(*e), by_event);
   return n;
}

static long write_file(struct work *w, const unsigned char *table, long table_len, unsigned char **out)
{
   struct event *e = malloc(MAX_EVENTS * sizeof(*e)), *each[MAX_SEQS] = { NULL };
   int count[MAX_SEQS];
   unsigned char *file, *p, *dir;
   long all = 0, size;

   for (int s = 1; s < w->seqs && e != NULL; s++) {
      struct event *mine;

      count[s] = events(w, &w->seq[s], e);
      mine = malloc((count[s] + 1) * sizeof(*e));
      if (mine == NULL) {
         free(e);
         e = NULL;
         break;
      }
      memcpy(mine, e, count[s] * sizeof(*e));
      each[s] = mine;
      all += count[s];
   }
   size = MUS_HEADER + MUS_TABLE + (long)w->samples * MUS_SAMPLE + (long)(w->seqs - 1) * MUS_SEQ + all * MUS_EVENT + w->pcm_len;
   *out = file = malloc(size);
   if (file == NULL || e == NULL) {
      for (int s = 0; s < MAX_SEQS; s++)
         free(each[s]);
      free(e);
      free(file);
      return 0;
   }
   memset(file, 0, size - w->pcm_len);
   p = put32(file, MUS_MAGIC);
   p = put16(p, MUS_VERSION);
   p = put16(p, w->samples);
   p = put16(p, w->seqs - 1);
   p = put16(p, 0);
   p = put32(p, all);
   p = put32(p, w->pcm_len);
   memset(p, 255, 405);
   if (table != NULL)
      memcpy(p, table, table_len < 405 ? table_len : 405);
   p += MUS_TABLE;
   for (int i = 0; i < w->samples; i++) {
      p = put32(p, w->sample[i].at);
      p = put16(p, w->sample[i].words);
      p = put16(p, w->sample[i].loop);
      p = put16(p, w->sample[i].loop_words);
      p = put16(p, 0);
   }
   dir = p;
   p += (w->seqs - 1) * MUS_SEQ;
   all = 0;
   for (int s = 1; s < w->seqs; s++) {
      const struct event *e = each[s];
      int n = count[s];

      dir = put32(dir, all);
      dir = put16(dir, n);
      dir = put16(dir, w->seq[s].length);
      dir = put16(dir, w->seq[s].voices);
      dir = put16(dir, 0);
      all += n;
      for (int i = 0; i < n; i++) {
         p = put16(p, e[i].t);
         *p++ = e[i].kind << 4 | e[i].voice;
         *p++ = e[i].sample;
         p = put16(p, e[i].period);
         *p++ = e[i].volume;
         *p++ = e[i].release;
      }
   }
   memcpy(p, w->pcm, w->pcm_len);
   for (int s = 0; s < MAX_SEQS; s++)
      free(each[s]);
   free(e);
   return size;
}

/* Calls each for every sequence in the file. */
static bool each_seq(const unsigned char *d, long len, bool (*each)(void *data, const unsigned char *p, long len), void *data)
{
   for (long p = 0; p + 8 <= len; ) {
      long n = be32(d + p + 4);
      bool group = memcmp(d + p, "FORM", 4) == 0 || memcmp(d + p, "CAT ", 4) == 0 || memcmp(d + p, "LIST", 4) == 0;

      if (n < 0 || n > len - p - 8)
         return false;
      if (group && n >= 4) {
         if (!each_seq(d + p + 12, n - 4, each, data))
            return false;
      } else if (memcmp(d + p, "EVNT", 4) == 0 && !each(data, d + p + 8, n))
         return false;
      p += 8 + n + (n & 1);
   }
   return true;
}

static void shrink(void **p, long size)
{
   void *less = realloc(*p, size);

   if (less != NULL)
      *p = less;
}

static bool add_seq(void *data, const unsigned char *p, long len)
{
   struct work *w = data;
   struct seq *s = &w->seq[w->seqs];

   if (w->seqs == MAX_SEQS)
      return false;
   w->seqs++;
   memset(s, 0, sizeof(*s));
   s->id = w->seqs - 2;
   if (!read_seq(w, s, p, len))
      return false;
   shrink((void **)&s->note, (s->notes + 1) * sizeof(*s->note));       /* there are many of these */
   shrink((void **)&s->bend, (s->bends + 1) * sizeof(*s->bend));
   return true;
}

/* A layer goes over a piece that has its own voices, so it gets one. The Groves' sounds have the silence to themselves,
   and so does what plays where the music falls apart. */
static int voices_for(const unsigned char *table, int id)
{
   const unsigned char *rows = table == NULL ? NULL : table + 41;

   if (table == NULL || id < 32 || memchr(rows + 150, id, 10) != NULL)
      return MUS_VOICES;
   if (memchr(rows, id, 150) != NULL || memchr(rows + 160, id, 80) != NULL)
      return 1;
   return MUS_VOICES;
}

static bool go_on(struct work *w, int done, int of)
{
   if (w->how->progress != NULL)
      w->how->progress(done, of);
   if (w->how->allowed != NULL && !w->how->allowed())
      w->failed = true;
   return !w->failed;
}

/* When the samples are too much: a little less of everything in turn. */
static void less(struct work *w, int step, int *most, int *span)
{
   switch (step % 3) {
      case 0:
         --*most;
         break;
      case 1:
         ++*span;
         break;
      case 2:
         w->loop_from *= .87;
         w->loop_time *= .9;
   }
}

/* Tells files apart: whether plans.h knows them. */
static unsigned checksum(unsigned sum, const unsigned char *p, long n)
{
   while (n-- > 0)
      sum = (sum << 5 | sum >> 27) + *p++;
   return sum;
}

static void known(struct work *w, unsigned check, unsigned instruments_check)
{
   if (instruments_check != MEASURED_CHECK)
      return;
   for (int i = 0; i < HERE(plans); i++)
      if (plans[i].check == check)
         w->plan = &plans[i];
   if (w->plan == NULL)
      return;
   for (int i = 0; i < HERE(measured); i++) {
      w->loud[measured[i].prog] = measured[i].loud;
      w->rise[measured[i].prog] = (float)(measured[i].rise / 10.);
   }
   for (int i = 0; i < HERE(measured_drums); i++) {
      w->drums[measured_drums[i].drum].there = true;
      w->drums[measured_drums[i].drum].ring = measured_drums[i].ring;
   }
}

/* For tools/make_plans.py. */
static void print_plan(struct work *w, unsigned check, int steps)
{
   printf("\nplan %u %d", check, steps);
   for (int i = 0; i < w->kits; i++)
      printf(" %d", w->kit[i].use);
   printf("\nways ");
   for (int i = 0; i < w->keys; i++)
      printf("%d", w->key[i].way);
   for (int i = 0; i < 128; i++) {
      if (w->loud[i] != 0)
         printf("\ninstrument %d %d %d", i, w->loud[i], (int)(rise(w, i) * 10 + .5));
      if (w->drums[i].there)
         printf("\ndrum %d %d", i, w->drums[i].ring);
   }
   printf("\n");
}

long mus_convert(const unsigned char *xmi, long xmi_len, const unsigned char *table, long table_len,
                 const unsigned char *opl, long opl_len, const struct mus_settings *how, unsigned char **out)
{
   struct work *w = calloc(1, sizeof(*w));
   int span = 7, most = 26, step = 0, done = 0, of;
   long size = 0, count = 0, total = 0, part = 0;
   unsigned check, instruments_check;
   struct loud *levels = NULL;

   *out = NULL;
   if (w == NULL)
      return 0;
   if (table_len < 405)
      table = NULL;
   w->how = how;
   instruments_check = checksum(0, opl, opl_len);
   check = checksum(instruments_check + how->room, xmi, xmi_len);
   if (table != NULL)
      check = checksum(check, table, 405);
   if (how->verbose == 2)
      printf("\ninstruments %u", instruments_check);
   else if (!how->no_plans)
      known(w, check, instruments_check);
   w->loop_from = .72;
   w->loop_time = .28;
   w->key = malloc(MAX_KEYS * sizeof(struct key));
   w->kit = malloc(MAX_KITS * sizeof(struct kit));
   if (w->key == NULL || w->kit == NULL || (w->plan == NULL && !make_room(w, BUF, LOW)) || !instruments(w, opl, opl_len)
       || !each_seq(xmi, xmi_len, add_seq, w) || w->seqs < 1)
      goto end;
   if (w->seqs == 1) {                     /* a tune by itself, without a set-up before it */
      w->seq[1] = w->seq[0];
      memset(&w->seq[0], 0, sizeof(w->seq[0]));
      w->seqs = 2;
   }
   for (int s = 1; s < w->seqs; s++) {
      if (!arrange(w, &w->seq[s], voices_for(table, s - 1)))
         goto end;
      count += w->seq[s].notes;
      if (!go_on(w, 0, 100))
         goto end;
   }
   if (w->plan != NULL && w->plan->kits != w->kits) {
      w->plan = NULL;                       /* can't be, but then it is all worked out here */
      if (!make_room(w, BUF, LOW))
         goto end;
   }
   if (w->plan == NULL && !order_kits(w))
      goto end;
   for (;;) {
      if (w->plan != NULL && step < w->plan->steps) {
         less(w, step++, &most, &span);
         continue;
      }
      for (int s = 1; s < w->seqs; s++)
         for (int i = 0; i < w->seq[s].notes; i++)
            if (w->seq[s].note[i].ch != DRUMS)
               w->seq[s].note[i].key = -1;
      if (!plan_keys(w, span))
         goto end;
      plan_kits(w, most);
      if (w->plan != NULL || planned(w) <= how->room || step == 15)
         break;
      less(w, step++, &most, &span);
   }
   if (w->plan != NULL && w->plan->keys != w->keys) {
      w->plan = NULL;
      if (!make_room(w, BUF, LOW))
         goto end;
   }
   for (int i = 0; i < w->keys; i++)
      w->key[i].way = w->plan != NULL ? w->plan->key_way[i] - '0' : choose_way(w, &w->key[i]);
   if (how->verbose == 2)
      print_plan(w, check, step);
   if (instruments_check != kept_check)
      mus_forget();
   kept_check = instruments_check;
   for (int i = 0; i < kept_notes; i++) {
      kept[i].uses = 0;
      kept[i].most = kept[i].have;
   }
   w->counting = true;
   if (w->plan != NULL)
      w->buf_len = w->low_len = 0;
   for (int i = 0; i < w->keys; i++) {
      long at, len;

      render_key(w, &w->key[i], w->key[i].way, &at, &len);
   }
   for (int i = 0; i < w->kits; i++)
      if (w->kit[i].use == i)
         render_kit(w, &w->kit[i]);
   w->counting = false;
   if (w->plan != NULL && !make_room(w, w->buf_len, w->low_len))
      goto end;
   w->pcm = malloc(planned(w) + 8192);
   if (w->pcm != NULL)
      w->pcm_size = planned(w) + 8192;
   of = w->keys + most + 2;
   for (int i = 0; i < w->keys; i++) {
      make_key(w, &w->key[i]);
      if (!go_on(w, ++done, of))
         goto end;
   }
   for (int i = 0; i < w->kits; i++)
      if (w->kit[i].use == i) {
         make_kit(w, &w->kit[i]);
         if (!go_on(w, ++done, of))
            goto end;
      }
   /* All at one scale, so the balance is the original's. The few loudest are all at full volume. */
   levels = malloc((count + 1) * sizeof(*levels));
   if (levels == NULL)
      goto end;
   count = 0;
   for (int s = 1; s < w->seqs; s++)
      for (int i = 0; i < w->seq[s].notes; i++) {
         const struct note *x = &w->seq[s].note[i];

         if (x->ch != DRUMS)
            levels[count++] = (struct loud){ w->key[x->key].level - x->level, x->dur };
         else if (w->kit[x->key].use >= 0) {
            const struct kit *k = &w->kit[w->kit[x->key].use];
            int all = 0;

            for (int d = 0; d < k->now; d++)
               all += k->level[d] / k->count;
            levels[count++] = (struct loud){ k->peak - all / k->now, 10 };
         }
      }
   qsort(levels, count, sizeof(*levels), by_level);
   full = count > 0 ? levels[count * 3 / 100].level : 0;
   for (int i = 0; i < count; i++)
      total += levels[i].ticks;
   for (int i = 0; i < count; i++) {       /* a loud pad is few notes, but it matters: up to 5 dB more for it */
      part += levels[i].ticks;
      if (part >= total / 16) {
         if (levels[i].level > full)
            full = levels[i].level > full + 80 ? full + 80 : levels[i].level;
         break;
      }
   }
   free(w->buf);
   free(w->low);
   w->buf = w->low = NULL;
   size = write_file(w, table, table_len, out);
   if (how->verbose)
      printf("%d sequences, %ld notes, %d instrument samples of up to %d half tones, %d of %d drum samples, %ld bytes of samples, %ld in all\n",
             w->seqs - 1, count, w->keys, span, w->samples - w->keys, w->kits, w->pcm_len, size);
   go_on(w, of, of);
end:
   free(levels);
   for (int s = 0; s < w->seqs; s++) {
      free(w->seq[s].note);
      free(w->seq[s].bend);
   }
   free(w->key);
   free(w->kit);
   free(w->buf);
   free(w->low);
   free(w->pcm);
   free(w);
   return size;
}

int mus_ideal(const unsigned char *xmi, long xmi_len, const unsigned char *opl, long opl_len, int seq, long n, int *out)
{
   struct work *w = calloc(1, sizeof(*w));
   int length = 0;

   if (w != NULL && instruments(w, opl, opl_len) && each_seq(xmi, xmi_len, add_seq, w)) {
      struct seq *s = &w->seq[w->seqs == 1 ? 0 : seq + 1];
      int *one = malloc((BUF * 3) * sizeof(int));

      for (int i = 0; i < s->notes && one != NULL; i++) {
         const struct note *x = &s->note[i];
         const unsigned char *patch = x->ch == DRUMS ? w->drum[x->pitch] : w->instrument[x->prog];
         long at = (long)x->t * FM_RATE / MUS_RATE, m = (long)(x->ch == DRUMS ? 60 : x->dur) * FM_RATE / MUS_RATE;
         double by = undb16(-x->level);

         if (patch == NULL || at >= n)
            continue;
         if (m > BUF * 3)
            m = BUF * 3;
         if (m > n - at)
            m = n - at;
         memset(one, 0, m * sizeof(int));
         fm_note(patch, x->ch == DRUMS ? 0 : x->pitch, m, one, 0);
         for (long j = 0; j < m; j++)
            out[at + j] += (int)(one[j] * by * (m - j < 300 ? (m - j) / 300. : 1));
      }
      free(one);
      length = s->length;
   }
   if (w != NULL)
      for (int s = 0; s < w->seqs; s++) {
         free(w->seq[s].note);
         free(w->seq[s].bend);
      }
   free(w);
   return length;
}
