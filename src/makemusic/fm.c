/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The envelope, the tables and the ways to connect the operators are those of the chip. Tremolo and vibrato are sines. */

#include <math.h>
#include <string.h>
#include "fm.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

struct op {
   unsigned step, phase;         /* a turn is 2^32 */
   int am, vib, egt, ws, tl, ksl, ar, dr, sl, rr, rks, env, state;
   int out, before;              /* its last two, for the feedback */
   int every, rate;              /* the envelope's present state: when it moves, and by which row */
};

static short logsin[256], power[256];
static short waving[256];        /* a sine, for the slow movements */
static const unsigned char twice[16] = { 1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30 };
static const unsigned char kslrom[16] = { 0, 32, 40, 45, 48, 51, 53, 55, 56, 58, 59, 60, 61, 62, 63, 64 };
static const unsigned char steps[4][8] = {
   { 0, 1, 0, 1, 0, 1, 0, 1 }, { 0, 1, 0, 1, 1, 1, 0, 1 }, { 0, 1, 1, 1, 0, 1, 1, 1 }, { 0, 1, 1, 1, 1, 1, 1, 1 } };

static void more_tables(void);

static void tables(void)
{
   if (power[255])
      return;
   for (int i = 0; i < 256; i++) {
      logsin[i] = (short)floor(-log(sin((i + .5) * M_PI / 512)) / log(2.) * 256 + .5);
      power[i] = (short)floor((exp(i / 256. * log(2.)) - 1) * 1024 + .5);
      waving[i] = (short)floor(sin(i * M_PI / 128) * 256 + .5);
   }
   more_tables();
}

static void set_state(struct op *o, int state)
{
   int r = state == 0 ? o->ar : state == 1 ? o->dr : state == 2 ? (o->egt ? 0 : o->rr) : o->rr;

   o->state = state;
   if (r == 0) {
      o->every = -1;
      return;
   }
   r = r * 4 + o->rks;
   if (r > 63)
      r = 63;
   o->rate = r;
   o->every = r >> 2 < 12 ? (1 << (12 - (r >> 2))) - 1 : 0;
}

static void set_op(struct op *o, const unsigned char *r, double f, int fnum, int block)
{
   static const unsigned char shift[4] = { 8, 1, 2, 0 };
   int ks = block << 1 | (fnum >> 9 & 1), v = (kslrom[fnum >> 6] << 2) - ((8 - block) << 5);

   memset(o, 0, sizeof(*o));
   o->am = r[0] >> 7 & 1;
   o->vib = r[0] >> 6 & 1;
   o->egt = r[0] >> 5 & 1;
   o->rks = r[0] >> 4 & 1 ? ks : ks >> 2;
   o->step = (unsigned)(f * twice[r[0] & 15] / 2 / FM_RATE * 4294967296.);
   o->tl = (r[1] & 63) << 2;
   o->ksl = r[1] >> 6 && v > 0 ? v >> shift[r[1] >> 6] : 0;
   o->ar = r[2] >> 4;
   o->dr = r[2] & 15;
   o->sl = r[3] >> 4 == 15 ? 31 * 16 : (r[3] >> 4) * 16;
   o->rr = r[3] & 15;
   o->ws = r[4] & 7;
   o->env = 511;
   set_state(o, 0);
   if (o->ar && o->ar * 4 + o->rks >= 60)
      o->env = 0;
}

static void envelope(struct op *o, unsigned c)
{
   int hi = o->rate >> 2, lo = o->rate & 3, by;

   if (o->state == 0 && o->env <= 0) {
      o->env = 0;
      set_state(o, 1);
      return;
   }
   if (hi < 12)
      by = steps[lo][c >> (12 - hi) & 7];
   else if (hi == 12)
      by = steps[lo][c & 7];
   else if (hi == 15)
      by = 4;
   else
      by = (1 + steps[lo][c & 7]) * (hi == 14 ? 2 : 1);
   if (o->state == 0)
      o->env += (~o->env * by) >> 3;
   else {
      o->env += by;
      if (o->state == 1 && o->env >= o->sl)
         set_state(o, 2);
      if (o->env > 511)
         o->env = 511;
   }
}

/* Blocks are as long as the tremolo and the vibrato stand still. One operator does a whole block before the next one. */
#define BLOCK 64
#define SILENT 511

/* Both tables have the sign in the lowest bit: wave has 256ths of an octave down from the loudest, level what they come to. */
static unsigned short wave[8][1024];
static short level[2 * (4096 + 4096)];

static int quarter(int p) { return logsin[p & 256 ? ~p & 255 : p & 255]; }

static void more_tables(void)
{
   for (int ws = 0; ws < 8; ws++)
      for (int p = 0; p < 1024; p++) {
         int w, neg = 0;

         switch (ws) {
            case 0: neg = p >> 9; w = quarter(p); break;
            case 1: w = p & 512 ? 4096 : quarter(p); break;
            case 2: w = quarter(p); break;
            case 3: w = p & 256 ? 4096 : quarter(p); break;
            case 4: neg = (p >> 8 & 3) == 1; w = p & 512 ? 4096 : quarter(p * 2); break;
            case 5: w = p & 512 ? 4096 : quarter(p * 2); break;
            case 6: neg = p >> 9; w = 0; break;
            default: neg = p >> 9; w = (neg ? ~p & 511 : p & 511) << 3;
         }
         wave[ws][p] = w << 1 | neg;
      }
   for (int w = 0; w < 8192; w++) {
      int v = ((power[~w & 255] | 1024) << 1) >> (w >> 8);

      level[2 * w] = v;
      level[2 * w + 1] = -v;
   }
}

/* A block of an operator. c: the time at its start, + 1. in: what bends its phase, or NULL. feedback: by how much it does so
   itself, or 0. out gets what it says, and add too, if it is there. The time goes 1 << coarse ahead with each sample. */
static void run(struct op *o, unsigned c, int n, int tremolo, int vibrato, const short *in, int feedback, short *out, int *add, int coarse)
{
   const unsigned short *shape = wave[o->ws];
   unsigned step = (o->vib ? o->step + (int)(o->step >> 16) * vibrato : o->step) << coarse, phase = o->phase;

   while (n > 0) {
      int len = n, e;
      const short *loud;

      for (int i = 0; i < 1 << coarse; i++)
         if (o->every >= 0 && (c + i & o->every) == 0)
            envelope(o, c + i);
         else if (o->state == 0 && o->env <= 0)
            set_state(o, 1);
      if (o->state == 0 && o->env <= 0)              /* it changes at the next one */
         len = 1;
      else if (o->every >= 0) {
         int until = ((o->every - ((c + (1 << coarse) - 1) & o->every)) >> coarse) + 1;

         if (until < len)
            len = until;
      }
      c += len << coarse;
      n -= len;
      if (o->env >= SILENT) {
         phase += step * (unsigned)len;
         memset(out, 0, len * sizeof(short));
         out += len;
         if (in != NULL)
            in += len;
         if (add != NULL)
            add += len;
         o->before = len > 1 ? 0 : o->out;
         o->out = 0;
         continue;
      }
      e = o->env + o->tl + o->ksl + (o->am ? tremolo : 0);
      loud = level + ((e > 511 ? 511 : e) << 4);
      if (feedback) {
         int now = o->out, before = o->before, shift = 9 - feedback;

         for (int i = len; i > 0; i--) {
            int m = (coarse ? now * 2 : now + before) >> shift;

            phase += step;
            before = now;
            *out++ = now = loud[shape[((phase >> 22) + m) & 1023]];
         }
         o->out = now;
         o->before = before;
         if (add != NULL)
            for (int i = -len; i < 0; i++)
               *add++ += out[i];
         if (in != NULL)
            in += len;
         continue;
      }
      if (add != NULL && in != NULL)
         for (int i = len; i > 0; i--) {
            phase += step;
            *add++ += *out++ = loud[shape[((phase >> 22) + *in++) & 1023]];
         }
      else if (in != NULL)
         for (int i = len; i > 0; i--) {
            phase += step;
            *out++ = loud[shape[((phase >> 22) + *in++) & 1023]];
         }
      else {
         for (int i = len; i > 0; i--) {
            phase += step;
            *out++ = loud[shape[phase >> 22]];
         }
         if (add != NULL)
            for (int i = -len; i < 0; i++)
               *add++ += out[i];
      }
   }
   o->phase = phase;
}

static double pitch(int note)
{
   return 440 * exp((note - 69) / 12. * log(2.));
}

void fm_note(const unsigned char *patch, int note, long n, int *out, int coarse)
{
   struct op o[4];
   int four = patch[0] > 14, block = 0, fnum, feedback = patch[8] >> 1 & 7, c1 = patch[8] & 1, c2 = patch[8] >> 7 & 1;
   int tremolo = 0, vibrato = 0;
   double f = pitch(note + (signed char)patch[2]), fn;

   tables();
   while ((fn = f * 1048576 / FM_RATE / (1 << block)) >= 1023 && block < 7)
      block++;
   fnum = fn > 1023 ? 1023 : (int)fn;
   set_op(&o[0], patch + 3, f, fnum, block);
   set_op(&o[1], patch + 9, f, fnum, block);
   if (four) {
      set_op(&o[2], patch + 14, f, fnum, block);
      set_op(&o[3], patch + 20, f, fnum, block);
   }
   for (int i = 0; i < 4 && coarse; i++)
      if (i < 2 || four)
         o[i].phase = -(o[i].step * ((1u << coarse) - 1));     /* so that the first sample is the same */
   n <<= coarse;
   for (long i = 0; i < n; i += BLOCK, out += BLOCK >> coarse) {
      static short a[BLOCK], b[BLOCK], d[BLOCK];
      unsigned c = i + 1;
      int len = (n - i < BLOCK ? (int)(n - i) : BLOCK) >> coarse;

      /* 3.7 Hz, and 6.07 Hz by 0.4% */
      tremolo = (int)((13 * (256 + waving[(i * 5 >> 8) & 255])) >> 9) / 2;
      vibrato = waving[(i >> 5) & 255];
      /* the ways to connect them: which ones are heard, and which one goes into which */
      run(&o[0], c, len, tremolo, vibrato, NULL, feedback, a, c1 ? out : NULL, coarse);
      run(&o[1], c, len, tremolo, vibrato, c1 ? NULL : a, 0, b, four ? (!c1 && c2 ? out : NULL) : out, coarse);
      if (four) {
         run(&o[2], c, len, tremolo, vibrato, !c1 && c2 ? NULL : b, 0, d, c1 && c2 ? out : NULL, coarse);
         run(&o[3], c, len, tremolo, vibrato, c1 && c2 ? NULL : d, 0, b, out, coarse);
      }
   }
}

int fm_release(const unsigned char *patch)
{
   int four = patch[0] > 14, rr = (four ? patch[23] : patch[12]) & 15;

   /* 96 dB take 39 s at rate 1, and half of that at each one more; this is for 30 dB */
   return rr == 0 ? 12000 : 12300 >> (rr - 1);
}
