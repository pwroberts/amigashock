/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* Fixed-point division and 64-bit sums in plain C. Same results as FixAsm.s, the
   PowerPC assembly of the Mac version. Its 68k assembly differs in one case: when a
   quotient doesn't fit, it takes the sign from the dividend alone. */

#include "fix.h"

#define OVERFLOW_RESULT(negative) ((negative) ? (long)0x80000001UL : 0x7fffffffL)

/* 64 by 32 bits, for hi < d. Two steps of 32 by 16 bits, as in Knuth's algorithm D,
   because the 68060 has no 64-bit divide and this is much faster than the compiler's
   general 64-bit routine. */
ulong fix_div_wide_u(ulong hi, ulong lo, ulong d, ulong *rem)
{
   ulong q, result, dh, dl, part;
   int shift, i;

   if (hi == 0) {
      q = lo / d;
      *rem = lo - q * d;
      return q;
   }
#if defined(__mc68000__) && !defined(__mc68060__)
   __asm__("divu.l %4,%0:%1" : "=d" (*rem), "=d" (q) : "0" (hi), "1" (lo), "dmi" (d) : "cc");
   return q;
#endif
   shift = 0;
   while ((d & 0x80000000UL) == 0) {
      d <<= 1;
      shift++;
   }
   if (shift != 0) {
      hi = (hi << shift) | (lo >> (32 - shift));
      lo <<= shift;
   }
   dh = d >> 16;
   dl = d & 0xffff;
   result = 0;
   for (i = 0; i < 2; i++) {
      q = hi / dh;
      hi -= q * dh;
      /* q is right or up to 2 too large */
      while (hi < 0x10000UL && (q > 0xffff || q * dl > ((hi << 16) | (lo >> 16)))) {
         q--;
         hi += dh;
      }
      part = (hi << 16) | (lo >> 16);
      hi = part - q * dl;
      lo <<= 16;
      result = (result << 16) + q;
   }
   *rem = hi >> shift;
   return result;
}

long fix_div_wide(long hi, ulong lo, long d)
{
   ulong uhi = (ulong)hi, ud = (ulong)d, q, rem;
   int negative = (hi ^ d) < 0;

   if (d == 0) {
      gOVResult = 2;
      return OVERFLOW_RESULT(hi < 0);
   }
   gOVResult = 0;
#if defined(__mc68000__) && !defined(__mc68060__)
   /* Only where it can't overflow: FS-UAE often doesn't set the V flag then, unlike the
      processor's manual. The rest of this function takes care of the other cases. */
   if ((hi < 0 ? 0 - (ulong)hi : (ulong)hi) < (d < 0 ? 0 - (ulong)d : (ulong)d) >> 1) {
      long r = hi, quotient = (long)lo;

      __asm__("divs.l %4,%0:%1" : "=d" (r), "=d" (quotient) : "0" (r), "1" (quotient), "dmi" (d) : "cc");
      return quotient;
   }
#endif
   if (hi < 0) {
      lo = 0 - lo;
      uhi = ~uhi + (lo == 0);
   }
   if (d < 0)
      ud = 0 - ud;
   if (uhi < ud) {
      q = fix_div_wide_u(uhi, lo, ud, &rem);
      if (q <= 0x7fffffffUL)
         return negative ? -(long)q : (long)q;
      if (negative && q == 0x80000000UL)
         return (long)q;
   }
   gOVResult = 1;
   return OVERFLOW_RESULT(negative);
}

#if defined(__mc68000__) && !defined(__mc68060__)

/* The usual case, where the result surely fits: the upper half is less than half the divisor.
   Everything else is for the C versions below. */
asm("	.text\n	.even\n	.globl _fix_div\n"
   "_fix_div:\n"
   "	move.l 8(%sp),%d1\n"
   "	bpl.s 1f\n"
   "	neg.l %d1\n"
   "1:	lsr.l #1,%d1\n"
   "	move.w 4(%sp),%d0\n"
   "	ext.l %d0\n"
   "	bpl.s 2f\n"
   "	neg.l %d0\n"
   "2:	cmp.l %d1,%d0\n"
   "	jcc _fix_div_c\n"
   "	move.w 4(%sp),%d1\n"
   "	ext.l %d1\n"
   "	move.w 6(%sp),%d0\n"
   "	swap %d0\n"
   "	clr.w %d0\n"
   "	clr.l _gOVResult\n"
   "	divs.l 8(%sp),%d1:%d0\n"
   "	rts\n"
   "	.even\n	.globl _fix_mul_div\n"
   "_fix_mul_div:\n"
   "	move.l 4(%sp),%d0\n"
   "	muls.l 8(%sp),%d1:%d0\n"
   "	move.l %d0,%a0\n"
   "	move.l 12(%sp),%d0\n"
   "	bpl.s 1f\n"
   "	neg.l %d0\n"
   "1:	lsr.l #1,%d0\n"
   "	move.l %d1,%a1\n"
   "	tst.l %d1\n"
   "	bpl.s 2f\n"
   "	neg.l %d1\n"
   "2:	cmp.l %d0,%d1\n"
   "	jcc _fix_mul_div_c\n"
   "	move.l %a0,%d0\n"
   "	move.l %a1,%d1\n"
   "	clr.l _gOVResult\n"
   "	divs.l 12(%sp),%d1:%d0\n"
   "	rts\n");

#define fix_div __attribute__((used)) fix_div_c
#define fix_mul_div __attribute__((used)) fix_mul_div_c

#endif

fix fix_div(fix a, fix b)
{
   return fix_div_wide(a >> 16, (ulong)a << 16, b);
}

fix fix_mul_div(fix m0, fix m1, fix d)
{
   fix_wide p;

   if (d == 0) {              /* the Mac version looks at m0 here */
      gOVResult = 2;
      return OVERFLOW_RESULT(m0 < 0);
   }
   p = fix_mul_wide(m0, m1);
   return fix_div_wide(p.hi, p.lo, d);
}

long AsmWideDivide(long hi, long lo, long divisor)
{
   return fix_div_wide(hi, (ulong)lo, divisor);
}

AWide *AsmWideAdd(AWide *target, AWide *source)
{
   ulong lo = target->lo + source->lo;

   target->hi += source->hi + (lo < target->lo);
   target->lo = lo;
   return target;
}

AWide *AsmWideSub(AWide *target, AWide *source)
{
   target->hi -= source->hi + (target->lo < source->lo);
   target->lo -= source->lo;
   return target;
}

AWide *AsmWideMultiply(long multiplicand, long multiplier, AWide *target)
{
   fix_wide p = fix_mul_wide(multiplicand, multiplier);

   target->hi = p.hi;
   target->lo = p.lo;
   return target;
}

AWide *AsmWideNegate(AWide *target)
{
   target->lo = 0 - target->lo;
   target->hi = (long)(~(ulong)target->hi + (target->lo == 0));
   return target;
}

AWide *AsmWideBitShift(AWide *src, long shift)
{
   for (; shift > 0; shift--) {
      src->lo = src->lo >> 1 | (ulong)src->hi << 31;
      src->hi >>= 1;
   }
   for (; shift < 0; shift++) {
      src->hi = (long)((ulong)src->hi << 1 | src->lo >> 31);
      src->lo <<= 1;
   }
   return src;
}
