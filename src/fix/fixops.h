/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* Fixed-point multiply and divide in plain C. Included by fix.h.

   The products need 64 bits on the way. The 68020 to 68040 have an instruction for
   that; the 68060 traps on it, so there the product is built from 16-bit halves. */

#ifndef __FIXOPS_H
#define __FIXOPS_H

typedef struct {
   long hi;
   ulong lo;
} fix_wide;

#if defined(__mc68060__) || defined(FIX_NO_WIDE_MUL)

/* unsigned 32x32 to 64 from four 16x16 products */
static inline fix_wide fix_mul_wide_u(ulong a, ulong b)
{
   ulong ah = a >> 16, al = a & 0xffff, bh = b >> 16, bl = b & 0xffff;
   ulong low = al * bl;
   ulong mid = ah * bl + (low >> 16);        /* can't overflow */
   ulong mid2 = al * bh + (mid & 0xffff);    /* nor can this */
   fix_wide r;

   r.hi = (long)(ah * bh + (mid >> 16) + (mid2 >> 16));
   r.lo = (mid2 << 16) | (low & 0xffff);
   return r;
}

static inline fix_wide fix_mul_wide(long a, long b)
{
   fix_wide r = fix_mul_wide_u((ulong)a, (ulong)b);

   if (a < 0) r.hi = (long)((ulong)r.hi - (ulong)b);
   if (b < 0) r.hi = (long)((ulong)r.hi - (ulong)a);
   return r;
}

/* Only the middle 32 bits, which is cheaper. */
static inline fix fix_mul(fix a, fix b)
{
   ulong ah = (ulong)(a >> 16), al = (ulong)a & 0xffff;
   ulong bh = (ulong)b >> 16, bl = (ulong)b & 0xffff;

   return (fix)(((al * bl) >> 16) + al * bh + ah * bl + ((ah * bh) << 16)
      - (b < 0 ? al << 16 : 0));
}

#else

static inline fix_wide fix_mul_wide_u(ulong a, ulong b)
{
   uint64_t p = (uint64_t)a * b;
   fix_wide r;

   r.hi = (long)(p >> 32);
   r.lo = (ulong)p;
   return r;
}

#ifdef __mc68000__          /* any 68k; with -mtune=68030 there is no __mc68020__ */

static inline fix_wide fix_mul_wide(long a, long b)
{
   fix_wide r;

   __asm__("muls.l %3,%0:%1" : "=d" (r.hi), "=d" (r.lo) : "1" (a), "dmi" (b) : "cc");
   return r;
}

static inline fix fix_mul(fix a, fix b)
{
   long hi;

   __asm__("muls.l %3,%0:%1\n\tmove.w %0,%1\n\tswap %1" : "=d" (hi), "=d" (a) : "1" (a), "dmi" (b) : "cc");
   return a;
}

#else

static inline fix_wide fix_mul_wide(long a, long b)
{
   int64_t p = (int64_t)a * b;
   fix_wide r;

   r.hi = (long)(p >> 32);
   r.lo = (ulong)p;
   return r;
}

static inline fix fix_mul(fix a, fix b)
{
   return (fix)(((int64_t)a * b) >> 16);
}

#endif

#endif

/* The product shifted right by n bits, 0 < n < 32. */
static inline long fix_mul_shift(long a, long b, int n)
{
   fix_wide p = fix_mul_wide(a, b);

   return (long)(((ulong)p.hi << (32 - n)) | (p.lo >> n));
}

/* the high word of the product */
static inline fix fast_fix_mul_int(fix a, fix b)
{
   return fix_mul_wide(a, b).hi;
}

/* 0 instead of -1 when the product is a tiny negative number */
static inline fix fix_mul_asm_safe(fix a, fix b)
{
   fix r = fix_mul(a, b);

   if (r == -1 && (ulong)a * (ulong)b != 0xffffffffUL)
      return 0;
   return r;
}

/* Rounded towards 0, for b >= 0. For steps from one end of a line to the other, which
   must not go beyond it: where a texture's rows come from a table, a step too far would
   read memory from who knows where. */
static inline fix fix_mul_to0(fix a, fix b)
{
   return a < 0 ? -fix_mul(-a, b) : fix_mul(a, b);
}

#define fast_fix_mul fix_mul

/* These clear gOVResult, or set it and return +-0x7fffffff: to 1 when the result
   doesn't fit and to 2 when dividing by 0. */
fix fix_div(fix a, fix b);
fix fix_mul_div(fix m0, fix m1, fix d);
long fix_div_wide(long hi, ulong lo, long d);

/* hi must be less than d */
ulong fix_div_wide_u(ulong hi, ulong lo, ulong d, ulong *rem);

/* fix_div(one, d) for the scanlines of the texture mappers, which need two each: one is 1.0
   or, for more digits, 256.0, and d is nearly always large enough for the result to fit. Doesn't set gOVResult when it does. */
static inline fix fix_inverse(fix one, fix d)
{
#if defined(__mc68000__) && !defined(__mc68060__)
   if (d > one >> 14) {
      ulong rest = one >> 16, q = 0;

      __asm__("divu.l %4,%0:%1" : "=d" (rest), "=d" (q) : "0" (rest), "1" (q), "dmi" (d) : "cc");
      return q;
   }
#endif
   return fix_div(one, d);
}

#define fix24_mul(a, b) fix_mul_shift((a), (b), 8)
#define fix24_div(a, b) fix_div_wide((a) >> 24, (ulong)(a) << 8, (b))

/* products in the odd formats of the perspective mapper */
#define fix_mul_3_3_3(a, b) fix_mul_shift((a), (b), 29)
#define fix_mul_3_32_16(a, b) fix_mul_shift((a), (b), 13)
#define fix_mul_3_16_20(a, b) (fast_fix_mul_int((a), (b)) >> 1)
#define fix_mul_16_32_20(a, b) fix_mul_shift((a), (b), 4)

#endif /* !__FIXOPS_H */
