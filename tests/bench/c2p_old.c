/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Chunky to planar, for 8 bitplanes.

   32 pixels are 8 longs of 4 bytes. The bit we want is at (long: L2 L1 L0; place in it:
   B1 B0 b2 b1 b0), where L and B are the number of the pixel and b the plane, counted
   from the top. It must go to (long: b2 b1 b0; place: L2 L1 L0 B1 B0). Each pass
   exchanges one bit of the first group with one of the second.

   Writing to chip RAM is slow, and much of the screen stays the same from one frame to
   the next. So a copy of the last picture is kept, and only what differs is converted. */

#include <string.h>
#include "c2p_old.h"

#if defined(__mc68000__)

/* Converts groups of 32 pixels, and writes to planes[0] to planes[7], + offset bytes. If
   to_last isn't 0, the last picture is that many bytes from the pixels. The even longs and
   the odd ones only meet in the pass over 4 bits. */
void c2p_row(const uint32_t *pixels, uint8_t *const *planes, int offset, long to_last, int groups) __asm__("c2p_row");

/* exchanges the bits of mask in x with those `shift` higher in y, d4 is lost */
#define EXCHANGE(x, y, shift, mask) \
   "	move.l " y ",%d4\n" \
   "	lsr.l #" shift ",%d4\n" \
   "	eor.l " x ",%d4\n" \
   "	and.l " mask ",%d4\n" \
   "	eor.l %d4," x "\n" \
   "	lsl.l #" shift ",%d4\n" \
   "	eor.l %d4," y "\n"

/* longs 0 2 4 6, or 1 3 5 7 with a0 + 4, after the passes over 16 and 8 bits */
#define LOAD(o0, o2, o8, o10, o16, o18, o24, o26) \
   "	move.l " o0 "(%a0),%d0\n" \
   "	move.w " o2 "(%a0),%d2\n" \
   "	move.w " o16 "(%a0),%d0\n" \
   "	swap %d2\n" \
   "	move.l " o8 "(%a0),%d1\n" \
   "	move.w " o18 "(%a0),%d2\n" \
   "	move.w " o10 "(%a0),%d3\n" \
   "	move.w " o24 "(%a0),%d1\n" \
   "	swap %d3\n" \
   "	move.w " o26 "(%a0),%d3\n" \
   EXCHANGE("%d0", "%d1", "8", "%d5") \
   EXCHANGE("%d2", "%d3", "8", "%d5")

/* the pass over 4 bits, with x in an address register */
#define ACROSS(x, y) \
   "	move.l " x ",%d6\n" \
   EXCHANGE("%d6", y, "4", "%d5") \
   "	move.l %d6," x "\n"

#define FINISH(p0, p1, p2, p3) \
   EXCHANGE("%d0", "%d2", "2", "%d5") \
   EXCHANGE("%d1", "%d3", "2", "%d5") \
   EXCHANGE("%d0", "%d1", "1", "%d6") \
   EXCHANGE("%d2", "%d3", "1", "%d6") \
   "	move.l " p0 "(%a1),%a0\n" \
   "	move.l %d0,(%a0,%d7.l)\n" \
   "	move.l " p1 "(%a1),%a0\n" \
   "	move.l %d1,(%a0,%d7.l)\n" \
   "	move.l " p2 "(%a1),%a0\n" \
   "	move.l %d2,(%a0,%d7.l)\n" \
   "	move.l " p3 "(%a1),%a0\n" \
   "	move.l %d3,(%a0,%d7.l)\n"

/* a6 is the next group. The first and the last part of the conversion run twice, which
   keeps it near the 256 bytes of instruction cache. */
asm("	.text\n	.even\n	.globl c2p_row\n"
   "c2p_row:\n"
   "	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
   "	move.l 48(%sp),%a6\n"
   "5:	move.l %a6,%a0\n"
   "	move.l 60(%sp),%d0\n"
   "	jeq 7f\n"
   "	lea (%a6,%d0.l),%a1\n"
   "	moveq #7,%d1\n"
   "6:	cmpm.l (%a0)+,(%a1)+\n"
   "	dbne %d1,6b\n"
   "	jeq 8f\n"
   "	lea (%a6,%d0.l),%a1\n"
   "	move.l %a6,%a0\n"
   "	movem.l (%a0),%d0-%d7\n"
   "	movem.l %d0-%d7,(%a1)\n"
   "7:	move.l 52(%sp),%a1\n"
   "	move.l 56(%sp),%d7\n"
   "	move.l #0x00ff00ff,%d5\n"
   "	moveq #0,%d6\n"
   "1:\n"
   LOAD("0", "2", "8", "10", "16", "18", "24", "26")
   "	not.l %d6\n"
   "	jeq 2f\n"
   "	move.l %d0,%a2\n"
   "	move.l %d1,%a3\n"
   "	move.l %d2,%a4\n"
   "	move.l %d3,%a5\n"
   "	addq.l #4,%a0\n"
   "	jra 1b\n"
   "2:	move.l #0x0f0f0f0f,%d5\n"
   ACROSS("%a2", "%d0")
   ACROSS("%a3", "%d1")
   ACROSS("%a4", "%d2")
   ACROSS("%a5", "%d3")
   "	move.l #0x33333333,%d5\n"
   "	move.l #0x55555555,%d6\n"
   "3:\n"
   FINISH("12", "8", "4", "0")
   "	cmp.l 52(%sp),%a1\n"
   "	jne 4f\n"
   "	move.l %a2,%d0\n"
   "	move.l %a3,%d1\n"
   "	move.l %a4,%d2\n"
   "	move.l %a5,%d3\n"
   "	lea 16(%a1),%a1\n"
   "	jra 3b\n"
   "4:\n"
   "8:	lea 32(%a6),%a6\n"
   "	addq.l #4,56(%sp)\n"
   "	subq.l #1,64(%sp)\n"
   "	jne 5b\n"
   "	movem.l (%sp)+,%d2-%d7/%a2-%a6\n"
   "	rts\n");

#else

#define BE(x) __builtin_bswap32(x)

/* The low half of each group of bits in a goes to b, and the high half of b to a. */
#define EXCHANGE(a, b, shift, mask) do { \
      uint32_t t_ = ((b) >> (shift) ^ (a)) & (mask); \
      (a) ^= t_; \
      (b) ^= t_ << (shift); \
   } while (0)

static void c2p_32(const uint32_t *s, uint8_t *const *planes, int offset)
{
   static const uint8_t plane[8] = { 7, 3, 6, 2, 5, 1, 4, 0 };
   uint32_t p[8];

   for (int k = 0; k < 8; k++)
      p[k] = BE(s[k]);
   for (int k = 0; k < 4; k++)
      EXCHANGE(p[k], p[k + 4], 16, 0x0000ffff);
   for (int k = 0; k < 8; k += k == 1 ? 3 : 1)
      if (k < 6)
         EXCHANGE(p[k], p[k + 2], 8, 0x00ff00ff);
   for (int k = 0; k < 8; k += 2)
      EXCHANGE(p[k], p[k + 1], 4, 0x0f0f0f0f);
   for (int k = 0; k < 4; k++)
      EXCHANGE(p[k], p[k + 4], 2, 0x33333333);
   for (int k = 0; k < 6; k += k == 1 ? 3 : 1)
      EXCHANGE(p[k], p[k + 2], 1, 0x55555555);
   for (int k = 0; k < 8; k++)
      *(uint32_t *)(planes[plane[k]] + offset) = BE(p[k]);
}

static void c2p_row(const uint32_t *s, uint8_t *const *planes, int offset, long to_last, int groups)
{
   for (; groups > 0; groups--, s += 8, offset += 4) {
      if (to_last != 0) {
         uint32_t *l = (uint32_t *)((char *)s + to_last);

         if (memcmp(s, l, 32) == 0)
            continue;
         memcpy(l, s, 32);
      }
      c2p_32(s, planes, offset);
   }
}

#endif

void c2p_8(const uint8_t *pixels, int row, uint8_t *const planes[8], int plane_row, int w, int h, uint32_t *last)
{
   uint8_t *l = (uint8_t *)last;

   for (int y = 0; y < h; y++, pixels += row) {
      c2p_row((const uint32_t *)pixels, planes, y * plane_row, l != NULL ? l - pixels : 0, w / 32);
      if (l != NULL)
         l += w;
   }
}
