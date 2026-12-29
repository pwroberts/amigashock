/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Chunky to planar, for 8 bitplanes.

   32 pixels are 8 longs of 4 bytes. The bit we want is at (long: L2 L1 L0; place in it:
   B1 B0 b2 b1 b0), where L and B are the number of the pixel and b the plane, counted
   from the top. It must go to (long: b2 b1 b0; place: L2 L1 L0 B1 B0). Each pass
   exchanges one bit of the first group with one of the second.

   Writing to chip RAM is slow, and much of the screen stays the same from one frame to
   the next. So a copy of the last picture is kept, and only what differs is converted.

   On a 68030 two things count besides the number of instructions. A loop has to fit in the
   256 bytes of the instruction cache, so looking for differences and converting are apart. And after a write to chip RAM the processor goes
   on until it needs memory again, so between two of those there is work on registers. */

#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/timer.h>
#include "c2p.h"

#define BLIND 6
#define GROUPS 80       /* of 32 pixels: 8 lines */

/* A group of 32 pixels, and where it goes in the first plane. */
typedef struct {
   const uint8_t *from;
   uint8_t *to;
} group;

/* Makes a list, with a 0 at its end, of the groups that aren't the same `to_last` bytes further
   on, and copies them there. Returns where the 0 is. */
group *c2p_scan(const uint8_t *pixels, long to_last, long groups, group *list, uint8_t *to) __asm__("c2p_scan");

/* Converts groups that are next to each other. to: where the first one goes in the first plane.
   half: 16 bytes for each group, and 4 more. */
void c2p_run(const uint8_t *pixels, uint8_t *to, long groups, uint8_t *half) __asm__("c2p_run");

asm("	.text\n	.balign 16\n	.globl c2p_scan\n"
   "c2p_scan:\n"
   "	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
   "	movem.l 48(%sp),%d0/%a5\n"
   "	move.l %d0,%a3\n"                    /* the pixels */
   "	move.l 56(%sp),%a4\n"
   "	move.l 60(%sp),%a2\n"
   "	move.l 64(%sp),%a6\n"
   "1:	move.l %a3,%a0\n"
   "	lea (%a3,%a5.l),%a1\n"
   "	cmpm.l (%a0)+,(%a1)+\n	jne 2f\n"
   "	cmpm.l (%a0)+,(%a1)+\n	jne 2f\n"
   "	cmpm.l (%a0)+,(%a1)+\n	jne 2f\n"
   "	cmpm.l (%a0)+,(%a1)+\n	jne 2f\n"
   "	cmpm.l (%a0)+,(%a1)+\n	jne 2f\n"
   "	cmpm.l (%a0)+,(%a1)+\n	jne 2f\n"
   "	cmpm.l (%a0)+,(%a1)+\n	jne 2f\n"
   "	cmpm.l (%a0)+,(%a1)+\n	jeq 3f\n"
   "2:	move.l %a3,(%a2)+\n"
   "	move.l %a6,(%a2)+\n"
   "	movem.l (%a3),%d0-%d7\n"
   "	movem.l %d0-%d7,(%a3,%a5.l)\n"
   "3:	lea 32(%a3),%a3\n"
   "	addq.l #4,%a6\n"
   "	subq.l #1,%a4\n"
   "	tst.l %a4\n"
   "	jne 1b\n"
   "	clr.l (%a2)\n"
   "	move.l %a2,%d0\n"
   "	movem.l (%sp)+,%d2-%d7/%a2-%a6\n"
   "	rts\n");

/* This is c2p1x1_8_c5_030_2 by Mikael Kalms, from his collection of these routines, which is in the
   public domain (https://github.com/Kalmalyzer/kalms-c2p), for our bitplanes and for a run of groups.

   The pass over 4 bits comes first, and splits the pixels in two halves with four planes each. The first
   loop converts one half and keeps the other in fast RAM for the second loop, so both loops fit the
   instruction cache. Results wait in d5, d7, a4 and a5, and are written one at a time in the middle of the
   work on the next group, with at least 28 clocks on registers after each: so long a write to chip RAM
   takes at 50 MHz. All 32 pixels take about 480 clocks. */

/* exchanges the bits of mask in x with those `shift` higher in y, t is lost */
#define EXCHANGE(x, y, shift, mask, t) \
   "	move.l " y "," t "\n	lsr.l #" shift "," t "\n" \
   "	eor.l " x "," t "\n	and.l " mask "," t "\n	eor.l " t "," x "\n" \
   "	lsl.l #" shift "," t "\n	eor.l " t "," y "\n"
/* the same over 4 bits, up to where x is still to be done with t */
#define SPLIT(x, y) \
   "	move.l " x ",%d7\n	lsl.l #4,%d7\n	eor.l " y ",%d7\n	and.l %d6,%d7\n	eor.l %d7," y "\n"
#define SPLIT2(x) \
   "	lsr.l #4,%d7\n	eor.l %d7," x "\n"
/* exchanges the low half of x with the high half of y */
#define WORDS(x, y) \
   "	move.w " y ",%d7\n	move.w " x "," y "\n	swap " y "\n	move.w " y "," x "\n"

/* In the first loop a1 is in plane 1, in the second in plane 5. */
asm("	.balign 16\n	.globl c2p_run\n"
   "c2p_run:\n"
   "	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
   "	movem.l 48(%sp),%a0-%a3\n"           /* pixels, to, groups, half */
   "	move.l %a2,%d0\n"
   "	jeq 9f\n"
   "	lsl.l #5,%d0\n"
   "	lea 4(%a0,%d0.l),%a2\n"              /* the loops have read a long ahead at their ends */
   "	lea 8000(%a1),%a1\n"
   "	move.l #0x00ff00ff,%a6\n"
   "	move.l #0xf0f0f0f0,%d6\n"
   "	move.l (%a0)+,%d2\n	move.l (%a0)+,%d0\n	move.l (%a0)+,%d3\n	move.l (%a0)+,%d1\n"
   SPLIT("%d2", "%d0") SPLIT2("%d2")
   SPLIT("%d3", "%d1") SPLIT2("%d3")
   "	move.l %d2,(%a3)+\n	move.l %d3,(%a3)+\n"
   "	move.l (%a0)+,%d4\n	move.l (%a0)+,%d2\n	move.l (%a0)+,%d5\n	move.l (%a0)+,%d3\n"
   SPLIT("%d4", "%d2") SPLIT2("%d4")
   SPLIT("%d5", "%d3") SPLIT2("%d5")
   "	move.l %d4,(%a3)+\n	move.l %d5,(%a3)+\n"
   WORDS("%d0", "%d2") "	move.w %d7,%d2\n"
   WORDS("%d1", "%d3") "	move.w %d7,%d3\n"
   "	jra 2f\n"
   "	.balign 16\n"
   "1:	move.l (%a0)+,%d0\n	move.l (%a0)+,%d3\n	move.l (%a0)+,%d1\n"
   "	move.l %d7,8000(%a1)\n"
   SPLIT("%d2", "%d0") SPLIT2("%d2")
   SPLIT("%d3", "%d1")
   "	move.l %d2,(%a3)+\n"
   SPLIT2("%d3")
   "	move.l %d3,(%a3)+\n"
   "	move.l %d5,%a5\n"
   "	move.l (%a0)+,%d4\n	move.l (%a0)+,%d2\n	move.l (%a0)+,%d5\n	move.l (%a0)+,%d3\n"
   "	move.l %a4,(%a1)+\n"
   SPLIT("%d4", "%d2") SPLIT2("%d4")
   SPLIT("%d5", "%d3") SPLIT2("%d5")
   WORDS("%d0", "%d2")
   "	move.l %d4,(%a3)+\n"
   "	move.w %d7,%d2\n"
   WORDS("%d1", "%d3")
   "	move.l %d5,(%a3)+\n"
   "	move.w %d7,%d3\n"
   "	move.l %a5,-8004(%a1)\n"
   "2:	move.l #0x33333333,%d5\n"
   EXCHANGE("%d0", "%d2", "2", "%d5", "%d7")
   EXCHANGE("%d1", "%d3", "2", "%d5", "%d7")
   "	move.l %a6,%d4\n"
   "	move.l #0x55555555,%d5\n"
   EXCHANGE("%d0", "%d1", "8", "%d4", "%d7")
   "	move.l %d1,%d7\n	lsr.l #1,%d7\n	eor.l %d0,%d7\n	and.l %d5,%d7\n	eor.l %d7,%d0\n"
   "	move.l %d0,16000(%a1)\n"
   "	add.l %d7,%d7\n	eor.l %d1,%d7\n"
   EXCHANGE("%d2", "%d3", "8", "%d4", "%d1")
   "	move.l %d3,%d1\n	lsr.l #1,%d1\n	eor.l %d2,%d1\n	and.l %d1,%d5\n	eor.l %d5,%d2\n"
   "	move.l %d2,%a4\n"
   "	move.l (%a0)+,%d2\n"
   "	add.l %d5,%d5\n	eor.l %d3,%d5\n"
   "	cmp.l %a0,%a2\n"
   "	jne 1b\n"
   "	move.l %d7,8000(%a1)\n	move.l %a4,(%a1)+\n	move.l %d5,-8004(%a1)\n"

   /* the other half, for planes 4 to 7 */
   "	movem.l 52(%sp),%a1-%a2\n"
   "	move.l 60(%sp),%a0\n"
   "	move.l %a2,%d0\n"
   "	lsl.l #4,%d0\n"
   "	lea 4(%a0,%d0.l),%a2\n"
   "	add.l #40000,%a1\n"
   "	move.l #0x55555555,%d4\n"
   "	move.l #0x33333333,%d5\n"
   "	move.l %a6,%d6\n"
   "	move.l (%a0)+,%d0\n	move.l (%a0)+,%d1\n	move.l (%a0)+,%d2\n	move.l (%a0)+,%d3\n"
   WORDS("%d0", "%d2") "	move.w %d7,%d2\n"
   WORDS("%d1", "%d3") "	move.w %d7,%d3\n"
   EXCHANGE("%d0", "%d2", "2", "%d5", "%d7")
   EXCHANGE("%d1", "%d3", "2", "%d5", "%d7")
   "	jra 4f\n"
   "	.balign 16\n"
   "3:	move.l (%a0)+,%d1\n	move.l (%a0)+,%d2\n	move.l (%a0)+,%d3\n"
   "	move.l %d7,8000(%a1)\n"
   WORDS("%d0", "%d2") "	move.w %d7,%d2\n"
   WORDS("%d1", "%d3") "	move.w %d7,%d3\n"
   "	move.l %d2,%d7\n	lsr.l #2,%d7\n	eor.l %d0,%d7\n"
   "	move.l %a4,(%a1)+\n"
   "	and.l %d5,%d7\n	eor.l %d7,%d0\n	lsl.l #2,%d7\n	eor.l %d7,%d2\n"
   EXCHANGE("%d1", "%d3", "2", "%d5", "%d7")
   "	move.l %a5,-8004(%a1)\n"
   "4:\n"
   EXCHANGE("%d0", "%d1", "8", "%d6", "%d7")
   "	move.l %d1,%d7\n	lsr.l #1,%d7\n	eor.l %d0,%d7\n	and.l %d4,%d7\n	eor.l %d7,%d0\n"
   "	add.l %d7,%d7\n	eor.l %d1,%d7\n"
   "	move.l %d0,16000(%a1)\n"
   EXCHANGE("%d2", "%d3", "8", "%d6", "%d1")
   "	move.l %d3,%d1\n	lsr.l #1,%d1\n	eor.l %d2,%d1\n	and.l %d4,%d1\n	eor.l %d1,%d2\n"
   "	add.l %d1,%d1\n	eor.l %d1,%d3\n"
   "	move.l (%a0)+,%d0\n"
   "	move.l %d2,%a4\n"
   "	move.l %d3,%a5\n"
   "	cmp.l %a0,%a2\n"
   "	jne 3b\n"
   "	move.l %d7,8000(%a1)\n	move.l %a4,(%a1)+\n	move.l %a5,-8004(%a1)\n"
   "9:	movem.l (%sp)+,%d2-%d7/%a2-%a6\n"
   "	rts\n");

/* The groups of a list. Starting a run takes longer than converting one group more, so a single one
   between two others is converted with them: it is the same as before. */
static void convert(const group *list)
{
   static uint8_t half[16 * GROUPS + 4] __attribute__((aligned(4)));

   while (list->from != 0) {
      const group *first = list;
      long groups;

      do
         groups = ((list++)->from - first->from) / 32 + 1;
      while (list->from != 0 && list->from - first->from <= 32 * (groups + 1));
      c2p_run(first->from, first->to, groups, half);
   }
}

/* The CD32's Akiko chip does it too: 8 longs of pixels written to it come back as one long for each
   plane. Its port isn't kept in the data cache; if it is on some machine, c2p_find_akiko sees that
   the result is wrong. */
#define AKIKO_ID ((volatile UWORD *)0xb80002)

static bool akiko, works;
static ULONG cpu_time, akiko_time;

static void convert_akiko(const group *list)
{
   register const group *l asm("a0") = list;

   asm volatile("	movem.l %%a2-%%a3,-(%%sp)\n"
                "	lea 0xb80038,%%a1\n"
                "	jra 2f\n"
                "1:	move.l (%%a0)+,%%a3\n"
                "	move.l %%d0,%%a2\n"
                "	move.l (%%a2)+,(%%a1)\n	move.l (%%a2)+,(%%a1)\n"
                "	move.l (%%a2)+,(%%a1)\n	move.l (%%a2)+,(%%a1)\n"
                "	move.l (%%a2)+,(%%a1)\n	move.l (%%a2)+,(%%a1)\n"
                "	move.l (%%a2)+,(%%a1)\n	move.l (%%a2)+,(%%a1)\n"
                "	lea 32000(%%a3),%%a2\n"
                "	move.l (%%a1),(%%a3)\n	move.l (%%a1),8000(%%a3)\n"
                "	move.l (%%a1),16000(%%a3)\n	move.l (%%a1),24000(%%a3)\n"
                "	move.l (%%a1),(%%a2)\n	move.l (%%a1),8000(%%a2)\n"
                "	move.l (%%a1),16000(%%a2)\n	move.l (%%a1),24000(%%a2)\n"
                "2:	move.l (%%a0)+,%%d0\n"
                "	jne 1b\n"
                "	movem.l (%%sp)+,%%a2-%%a3\n"
                : "+a" (l) : : "d0", "a1", "cc", "memory");
}

/* The best of some tries, each about 2 ms: 0 if there is no timer. */
static ULONG time_of(void (*how)(const group *), const group *list)
{
   ULONG best = ~0UL;

   if (TimerBase == NULL)
      return 0;
   for (int i = 0; i < 5; i++) {
      struct EClockVal from, to;

      Forbid();
      ReadEClock(&from);
      how(list);
      ReadEClock(&to);
      Permit();
      if (to.ev_lo - from.ev_lo < best)
         best = to.ev_lo - from.ev_lo;
   }
   return best;
}

/* Which one is faster depends on the processor and its fast RAM, so both are timed: a 68020 at 14 MHz
   needs Akiko, a fast 68030 doesn't. */
static bool akiko_faster(const uint8_t *pixels, uint8_t *planes)
{
   group list[GROUPS + 1];

   for (int i = 0; i < GROUPS; i++) {
      list[i].from = pixels + 32 * i;
      list[i].to = planes + 4 * i;
   }
   list[GROUPS].from = 0;
   cpu_time = time_of(convert, list);
   akiko_time = time_of(convert_akiko, list);
   for (int p = 0; p < 8; p++)
      for (int i = 0; i < GROUPS; i++)
         ((uint32_t *)(planes + p * C2P_PLANE))[i] = 0;
   return cpu_time == 0 || akiko_time < cpu_time;
}

bool c2p_find_akiko(uint8_t *planes, bool always)
{
   static uint8_t pixels[32 * GROUPS + 4] __attribute__((aligned(4)));
   group list[9];
   bool right = true;

   akiko = false;
   if (GfxBase->LibNode.lib_Version < 40 || *AKIKO_ID != 0xcafe)
      return false;
   for (int round = 0; round < 8 && right; round++) {
      uint32_t planar[8][8];

      for (int i = 0; i < 32 * 8; i++)
         pixels[i] = (i * (37 + 2 * round) >> 3) + 11 * round;
      for (int i = 0; i < 8; i++) {
         list[i].from = pixels + 32 * i;
         list[i].to = planes + 4 * i;
      }
      list[8].from = 0;
      convert(list);
      for (int p = 0; p < 8; p++)
         for (int i = 0; i < 8; i++) {
            uint32_t *to = (uint32_t *)(planes + p * C2P_PLANE + 4 * i);
            planar[p][i] = *to;
            *to = ~*to;
         }
      Forbid();
      convert_akiko(list);
      Permit();
      for (int p = 0; p < 8; p++)
         for (int i = 0; i < 8; i++) {
            uint32_t *to = (uint32_t *)(planes + p * C2P_PLANE + 4 * i);
            if (*to != planar[p][i])
               right = false;
            *to = 0;
         }
   }
   works = right;
   return akiko = right && (akiko_faster(pixels, planes) || always);
}

void c2p_times(unsigned long *cpu, unsigned long *chip)
{
   *cpu = cpu_time;
   *chip = akiko_time;
}

bool c2p_use_akiko(bool use)
{
   bool was = akiko;

   akiko = use && works;
   return was;
}

void c2p(const uint8_t *pixels, uint8_t *planes, uint8_t *last)
{
   group list[GROUPS + 1];
   /* Where nearly everything changes from one frame to the next, looking for differences costs more
      than it saves. There, all is converted for some frames, without keeping `last`. The last time it
      is kept again, to have a look in the frame after. */
   uint8_t *blind = last + C2P_W * C2P_LINES;

   for (int g = 0; g < C2P_W * C2P_LINES / 32; g += GROUPS, blind++) {
      const uint8_t *from = pixels + 32 * g;
      uint8_t *to = planes + 4 * g;

      if (last != 0 && *blind == 0) {
         if (c2p_scan(from, last - pixels, GROUPS, list, to) - list >= GROUPS * 3 / 4)
            *blind = BLIND;
      } else {
         if (last != 0 && --*blind == 0)
            CopyMemQuick((APTR)from, last + 32 * g, 32 * GROUPS);
         for (int i = 0; i < GROUPS; i++) {
            list[i].from = from + 32 * i;
            list[i].to = to + 4 * i;
         }
         list[GROUPS].from = 0;
      }
      if (akiko) {
         /* Others convert with it too, through graphics.library. Not for long at a time: about 1 ms */
         Forbid();
         convert_akiko(list);
         Permit();
      } else
         convert(list);
   }
}
