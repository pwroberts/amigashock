/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Chunky to planar, for 8 bitplanes.

   32 pixels are 8 longs of 4 bytes. The bit we want is at (long: L2 L1 L0; place in it:
   B1 B0 b2 b1 b0), where L and B are the number of the pixel and b the plane, counted
   from the top. It must go to (long: b2 b1 b0; place: L2 L1 L0 B1 B0). Each pass
   exchanges one bit of the first group with one of the second.

   Writing to chip RAM is slow, and much of the screen stays the same from one frame to
   the next. So a copy of the last picture is kept, and only what differs is converted.

   On a 68030 two things count besides the number of instructions. A loop has to fit in the
   256 bytes of the instruction cache, so looking for differences and converting are two
   loops, and parts of the second run twice. And after a write to chip RAM the processor goes
   on until it needs memory again, so between two of those there is work on registers. */

#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/graphics.h>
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

/* Converts the groups of such a list. planes: the start of the first plane. */
void c2p_convert(const group *list, uint8_t *planes) __asm__("c2p_convert");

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

/* exchanges the bits of mask in x with those `shift` higher in y, d4 is lost */
#define EXCHANGE(x, y, shift, mask) \
   "	move.l " y ",%d4\n" \
   "	lsr.l #" shift ",%d4\n" \
   "	eor.l " x ",%d4\n" \
   "	and.l " mask ",%d4\n" \
   "	eor.l %d4," x "\n" \
   "	lsl.l #" shift ",%d4\n" \
   "	eor.l %d4," y "\n"

/* the pass over 4 bits, with x in an address register */
#define ACROSS(x, y) \
   "	move.l " x ",%d6\n" \
   EXCHANGE("%d6", y, "4", "%d5") \
   "	move.l %d6," x "\n"

/* (sp) is where the group goes, then the list and the masks. The last two of each four results wait in a2 and d7 until
   there is work to do meanwhile. */
asm("	.balign 16\n	.globl c2p_convert\n"
   "c2p_convert:\n"
   "	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
   "	move.l 48(%sp),%a0\n"
   "	move.l 52(%sp),%a1\n"
   "	move.l 8000(%a1),%a2\n"              /* nothing waits yet: writes what is there */
   "	move.l (%a1),%d7\n"
   "	move.l #0x55555555,-(%sp)\n"
   "	move.l #0x33333333,-(%sp)\n"
   "	move.l #0x0f0f0f0f,-(%sp)\n"
   "	move.l #0x00ff00ff,-(%sp)\n"
   "	move.l %a0,-(%sp)\n"
   "	clr.l -(%sp)\n"
   "	jra 1f\n"
   "9:	move.l %a2,8000(%a1)\n"
   "	move.l %d7,(%a1)\n"
   "	lea 24(%sp),%sp\n"
   "	movem.l (%sp)+,%d2-%d7/%a2-%a6\n"
   "	rts\n"
   "1:	move.l 4(%sp),%a0\n"
   "	move.l (%a0)+,%d0\n"
   "	jeq 9b\n"
   "	move.l (%a0)+,(%sp)\n"
   "	move.l %a0,4(%sp)\n"
   "	move.l %d0,%a0\n"
   "	move.l 8(%sp),%d5\n"
   "	moveq #0,%d6\n"
   /* longs 0 2 4 6, then 1 3 5 7: the passes over 16 bits, by how they are read, and 8 */
   "2:	move.l (%a0)+,%d0\n"
   "	move.w -2(%a0),%d2\n"
   "	move.w 12(%a0),%d0\n"
   "	swap %d2\n"
   "	move.l 4(%a0),%d1\n"
   "	move.w 14(%a0),%d2\n"
   "	move.w 6(%a0),%d3\n"
   "	move.w 20(%a0),%d1\n"
   "	swap %d3\n"
   "	move.w 22(%a0),%d3\n"
   EXCHANGE("%d0", "%d1", "8", "%d5")
   EXCHANGE("%d2", "%d3", "8", "%d5")
   "	not.l %d6\n"
   "	jeq 3f\n"
   "	move.l %d0,%a3\n"
   "	move.l %d1,%a4\n"
   "	move.l %d2,%a5\n"
   "	move.l %d3,%a6\n"
   "	jra 2b\n"
   "3:	move.l 12(%sp),%d5\n"
   ACROSS("%a3", "%d0")
   ACROSS("%a4", "%d1")
   ACROSS("%a5", "%d2")
   ACROSS("%a6", "%d3")
   "	movem.l 16(%sp),%d5-%d6\n"
   "	move.l (%sp),%a0\n"
   /* planes 3 to 0, then 7 to 4 */
   "4:\n"
   EXCHANGE("%d0", "%d2", "2", "%d5")
   "	move.l %a2,8000(%a1)\n"
   EXCHANGE("%d1", "%d3", "2", "%d5")
   "	move.l %d7,(%a1)\n"
   "	move.l %a0,%a1\n"
   EXCHANGE("%d0", "%d1", "1", "%d6")
   "	move.l %d0,24000(%a1)\n"
   EXCHANGE("%d2", "%d3", "1", "%d6")
   "	move.l %d1,16000(%a1)\n"
   "	move.l %d2,%a2\n"
   "	move.l %d3,%d7\n"
   "	cmp.l (%sp),%a0\n"
   "	jne 1b\n"
   "	lea 32000(%a1),%a0\n"
   "	move.l %a3,%d0\n"
   "	move.l %a4,%d1\n"
   "	move.l %a5,%d2\n"
   "	move.l %a6,%d3\n"
   "	jra 4b\n");

/* The CD32's Akiko chip does it too: 8 longs of pixels written to it come back as one long for each
   plane. Its port isn't kept in the data cache; if it is on some machine, c2p_find_akiko sees that
   the result is wrong. */
#define AKIKO_ID ((volatile UWORD *)0xb80002)

static bool akiko, works;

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

bool c2p_find_akiko(uint8_t *planes)
{
   static uint8_t pixels[32 * 8] __attribute__((aligned(4)));
   group list[9];
   bool right = true;

   akiko = false;
   if (GfxBase->LibNode.lib_Version < 40 || *AKIKO_ID != 0xcafe)
      return false;
   for (int round = 0; round < 8 && right; round++) {
      uint32_t planar[8][8];

      for (int i = 0; i < sizeof(pixels); i++)
         pixels[i] = (i * (37 + 2 * round) >> 3) + 11 * round;
      for (int i = 0; i < 8; i++) {
         list[i].from = pixels + 32 * i;
         list[i].to = planes + 4 * i;
      }
      list[8].from = 0;
      c2p_convert(list, planes);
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
   return akiko = works = right;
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
         c2p_convert(list, planes);
   }
}
