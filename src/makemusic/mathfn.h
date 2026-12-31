/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The few functions of math.h that the converter needs, made of plain arithmetic: on the Amiga those of the C library need
   mathieeedoubtrans.library, and the game must not depend on it. Also, all machines get the same results. */
#ifndef MATHFN_H
#define MATHFN_H

#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#define PI  3.14159265358979323846
#define LN2 .69314718055994530942

static inline double fn_floor(double x)        /* for what fits an int */
{
   int i = (int)x;

   return i > x ? i - 1 : i;
}

static inline double fn_abs(double x) { return x < 0 ? -x : x; }

static inline double fn_exp(double x)
{
   int k = (int)fn_floor(x / LN2 + .5);
   double r = x - k * LN2, sum = 1;

   for (int i = 13; i > 0; i--)
      sum = 1 + sum * r / i;
   for (; k > 0; k--)
      sum *= 2;
   for (; k < 0; k++)
      sum *= .5;
   return sum;
}

static inline double fn_log(double x)          /* x > 0 */
{
   double k = 0, y, sum = 0;

   for (; x > 1.4142135623730951; k++)
      x *= .5;
   for (; x < .70710678118654752; k--)
      x *= 2;
   x = (x - 1) / (x + 1);
   y = x * x;
   for (int i = 21; i > 0; i -= 2)
      sum = sum * y + 1. / i;
   return k * LN2 + 2 * x * sum;
}

static inline double fn_sqrt(double x) { return x > 0 ? fn_exp(fn_log(x) / 2) : 0; }

static inline double fn_sin(double x)
{
   int turns = (int)fn_floor(x / PI + .5);
   double y, sum = 1;

   x -= turns * PI;
   y = x * x;
   for (int i = 20; i > 0; i -= 2)
      sum = 1 - sum * y / (i * (i + 1));
   return turns & 1 ? -x * sum : x * sum;
}

static inline double fn_cos(double x) { return fn_sin(x + PI / 2); }

#endif
