/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* The inner loops of the lit texture mappers in 68020 assembly. See span.h.

   The light rarely changes from one pixel to the next: only 256 (in practice about 16)
   steps are told apart, and most spans keep one. So a span is cut into stretches of the
   same light, whose loop has nothing to do for it, and is unrolled.

   Each function is small enough for the 256 bytes of instruction cache of a 68020 or
   68030, and without instructions that the 68060 lacks. */

#if defined(__mc68000__)

/* d0 u, d1 v, d2 light, later the pixels of the stretch, d3 scratch, d4 index into the shade
   table, d5 pixels left, d6 mask, d7 mask of the row's number, a0 texture, a1 shade table,
   a2 where to, a3 du, a4 dv, a5 di, a6 bytes per row; (sp) di, 4(sp) the next stretch's light */
#define ENTER(name) \
   "	.even\n	.globl " name "\n" name ":\n" \
   "	movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
   "	move.l 48(%sp),%a0\n" \
   "	movem.l (%a0),%d0-%d7/%a0-%a6\n" \
   "	subq.l #4,%sp\n" \
   "	move.l %a5,-(%sp)\n"

#define SPAN(pixel) \
   "1:	move.l %a5,%d3\n" \
   "	jeq 5f\n"                          /* one light all the way */ \
   "	moveq #0,%d4\n" \
   "	move.w %d2,%d4\n"                  /* how far it is to the light below */ \
   "	tst.l %d3\n" \
   "	jmi 2f\n" \
   "	not.w %d4\n"                       /* or above */ \
   "	jra 3f\n" \
   "2:	neg.l %d3\n" \
   "3:	swap %d3\n" \
   "	tst.w %d3\n" \
   "	jne 4f\n"                          /* more than one light per pixel */ \
   "	swap %d3\n" \
   "	divu.w %d3,%d4\n" \
   "	swap %d4\n" \
   "	clr.w %d4\n" \
   "	swap %d4\n" \
   "	addq.l #1,%d4\n" \
   "	cmp.l %d5,%d4\n" \
   "	jcc 5f\n" \
   "	jra 6f\n" \
   "4:	moveq #1,%d4\n" \
   "	cmp.l %d5,%d4\n" \
   "	jcc 5f\n" \
   "6:	sub.l %d4,%d5\n"                   /* part of the span */ \
   "	move.l %d4,%d3\n" \
   "	muls.l (%sp),%d3\n" \
   "	add.l %d2,%d3\n" \
   "	move.l %d3,4(%sp)\n" \
   "	exg %d2,%d4\n" \
   "	jra 7f\n" \
   "5:	move.l %d2,%d4\n"                  /* all that is left of it */ \
   "	move.l %d5,%d2\n" \
   "	moveq #0,%d5\n" \
   "7:	lsr.l #8,%d4\n" \
   "	moveq #3,%d3\n"                    /* the first round may be a part of one */ \
   "	and.w %d2,%d3\n" \
   "	subq.l #1,%d2\n" \
   "	lsr.l #2,%d2\n" \
   "	move.w 8f(%pc,%d3.w*2),%d3\n" \
   "	jmp 9f(%pc,%d3.w)\n" \
   "8:	.word 0,3*(10f-9f)/4,2*(10f-9f)/4,(10f-9f)/4\n" \
   "9:\n" pixel pixel pixel pixel \
   "10:	dbra %d2,9b\n" \
   "	tst.l %d5\n" \
   "	jeq 11f\n" \
   "	move.l 4(%sp),%d2\n" \
   "	jra 1b\n" \
   "11:\n"

#define LEAVE \
   "	addq.l #8,%sp\n" \
   "	movem.l (%sp)+,%d2-%d7/%a2-%a6\n" \
   "	rts\n"

#define TEXEL \
   "	move.l %d1,%d3\n" \
   "	and.l %d7,%d3\n" \
   "	add.l %d0,%d3\n" \
   "	swap %d3\n" \
   "	and.l %d6,%d3\n" \
   "	add.l %a3,%d0\n" \
   "	move.b (%a0,%d3.l),%d4\n" \
   "	add.l %a4,%d1\n"

#define TEXEL_1D \
   "	move.l %d1,%d3\n" \
   "	swap %d3\n" \
   "	add.l %a4,%d1\n" \
   "	and.l %d6,%d3\n" \
   "	move.b (%a0,%d3.l),%d4\n" \
   "	move.b (%a1,%d4.w),(%a2)\n" \
   "	add.l %a6,%a2\n"

asm("	.text\n"
   ENTER("fl8_span_row")
   SPAN(TEXEL
      "	move.b (%a1,%d4.w),(%a2)+\n")
   LEAVE

   ENTER("fl8_span_col")
   SPAN(TEXEL
      "	move.b (%a1,%d4.w),(%a2)\n"
      "	add.l %a6,%a2\n")
   LEAVE

   /* the texture's pointer has u in it already */
   ENTER("fl8_span_col_1d")
   "	swap %d7\n"
   "	and.l %d7,%d6\n"
   SPAN(TEXEL_1D)
   LEAVE
);

/* The same for a perspective scan, along a line of equal depth that isn't quite a row or a column.
   d5 is the fraction of the line's other coordinate and a5 what it grows by per pixel; its carry is a
   step aside. (sp) di, 4(sp) the next stretch's light, 8(sp) pixels left.
   u can be outside the texture here, so its upper bits must not reach v: the two eors choose
   v's bits where the mask of the row's number has them, and u's elsewhere. */
#define ENTER_PER(name) \
   "	.even\n	.globl " name "\n" name ":\n" \
   "	movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
   "	move.l 48(%sp),%a0\n" \
   "	move.l 20(%a0),-(%sp)\n" \
   "	subq.l #4,%sp\n" \
   "	move.l 52(%a0),-(%sp)\n" \
   "	move.l 12(%a0),-(%sp)\n" \
   "	move.l 16(%a0),-(%sp)\n" \
   "	movem.l (%a0),%d0-%d7/%a0-%a6\n" \
   "	move.l (%sp)+,%a5\n" \
   "	move.l (%sp)+,%d5\n"

#define SPAN_PER(pixel) \
   "1:	move.l (%sp),%d3\n" \
   "	jeq 5f\n" \
   "	moveq #0,%d4\n" \
   "	move.w %d2,%d4\n" \
   "	tst.l %d3\n" \
   "	jmi 2f\n" \
   "	not.w %d4\n" \
   "	jra 3f\n" \
   "2:	neg.l %d3\n" \
   "3:	swap %d3\n" \
   "	tst.w %d3\n" \
   "	jne 4f\n" \
   "	swap %d3\n" \
   "	divu.w %d3,%d4\n" \
   "	swap %d4\n" \
   "	clr.w %d4\n" \
   "	swap %d4\n" \
   "	addq.l #1,%d4\n" \
   "	jra 6f\n" \
   "4:	moveq #1,%d4\n" \
   "6:	cmp.l 8(%sp),%d4\n" \
   "	jcc 5f\n" \
   "	sub.l %d4,8(%sp)\n" \
   "	move.l %d4,%d3\n" \
   "	muls.l (%sp),%d3\n" \
   "	add.l %d2,%d3\n" \
   "	move.l %d3,4(%sp)\n" \
   "	exg %d2,%d4\n" \
   "	jra 7f\n" \
   "5:	move.l %d2,%d4\n" \
   "	move.l 8(%sp),%d2\n" \
   "	clr.l 8(%sp)\n" \
   "7:	lsr.l #8,%d4\n" \
   "	moveq #3,%d3\n" \
   "	and.w %d2,%d3\n" \
   "	subq.l #1,%d2\n" \
   "	lsr.l #2,%d2\n" \
   "	move.w 8f(%pc,%d3.w*2),%d3\n" \
   "	jmp 9f(%pc,%d3.w)\n" \
   "8:	.word 0,3*(10f-9f)/4,2*(10f-9f)/4,(10f-9f)/4\n" \
   "9:\n" pixel pixel pixel pixel \
   "10:	dbra %d2,9b\n" \
   "	move.l 4(%sp),%d2\n" \
   "	tst.l 8(%sp)\n" \
   "	jne 1b\n" \
   "	lea 12(%sp),%sp\n" \
   "	movem.l (%sp)+,%d2-%d7/%a2-%a6\n" \
   "	rts\n"

#define TEXEL_PER \
   "	move.l %d1,%d3\n" \
   "	eor.l %d0,%d3\n" \
   "	and.l %d7,%d3\n" \
   "	eor.l %d0,%d3\n" \
   "	swap %d3\n" \
   "	and.l %d6,%d3\n" \
   "	add.l %a3,%d0\n" \
   "	move.b (%a0,%d3.l),%d4\n" \
   "	add.l %a4,%d1\n"

asm("	.text\n"
   ENTER_PER("fl8_span_per_row")
   SPAN_PER(TEXEL_PER
      "	move.b (%a1,%d4.w),(%a2)+\n"
      "	add.l %a5,%d5\n"
      "	bcc.s .+4\n"
      "	add.l %a6,%a2\n")

   ENTER_PER("fl8_span_per_col")
   SPAN_PER(TEXEL_PER
      "	move.b (%a1,%d4.w),(%a2)\n"
      "	add.l %a6,%a2\n"
      "	add.l %a5,%d5\n"
      "	bcc.s .+4\n"
      "	addq.l #1,%a2\n")
);

#if !defined(__mc68060__)

/* All the scans of a floor (rows) or of a wall with one u per column, with the arithmetic of the C
   versions in fl8lf.c and fl8lw.c to the last bit. The point is to fetch few instructions: what
   doesn't fit the cache of a 68030 costs more than the multiplications.

   From (sp) on: di, the next stretch's light, then the fl8_scan, then the saved registers.
   Before the pixels: d2 light, d3 du, d4 dv, d5 di, d6 u, d7 v, a2 the tmap_loop_info, a3 0xffff. */
#define ROW "24(%sp)"             /* in the fl8_scan, see span.h */
#define WLOG "28(%sp)"
#define BASE "32(%sp)"
#define DELTA "36(%sp)"

#define N "(%a2)"

/* reg = reg * by, rounded down; d0 is lost */
#define MUL(by, reg) \
   "	muls.l " by ",%d0:" reg "\n" \
   "	move.w %d0," reg "\n" \
   "	swap " reg "\n"
/* rounded towards 0 */
#define MUL_TO0(by, reg) \
   "	muls.l " by ",%d0:" reg "\n" \
   "	bpl.s 21f\n" \
   "	add.l %a3," reg "\n" \
   "	bcc.s 21f\n" \
   "	addq.l #1,%d0\n" \
   "21:	move.w %d0," reg "\n" \
   "	swap " reg "\n"
/* goes on along the edge, and divides by w: d1 is 1 / w. A result of -1 is looked at again, see fix_mul_asm_safe. */
#define ALONG(at, step, reg, odd) \
   "	move.l " at "(%a2)," reg "\n" \
   "	add.l " step "(%a2)," reg "\n" \
   "	move.l " reg "," at "(%a2)\n" \
   MUL("%d1", reg) \
   "	cmp.l %a4," reg "\n" \
   "	jeq " odd "f\n" \
   odd "0:\n"
#define ODD(at, reg, odd) \
   odd ":	move.l " at "(%a2)," reg "\n" \
   "	muls.l %d1," reg "\n" \
   "	cmp.l %a4," reg "\n" \
   "	jeq " odd "0b\n" \
   "	moveq #0," reg "\n" \
   "	jra " odd "0b\n"
/* the light is lifted by this much if it hardly changes */
#define LIFT(by) \
   "	move.l %d5,%d0\n" \
   "	add.l #256,%d0\n" \
   "	cmp.l #512,%d0\n" \
   "	bhi.s 22f\n" \
   "	add.l #" by ",%d2\n" \
   "22:\n"

/* right and left: the ends of the scan. Leaves the pixels << 16 in a1, the start (its integer << 16) in a5,
   how far that is from the left end in a0, and 256 / the length in d1. */
#define SCAN_ENTER(name, left, right) \
   "	.even\n	.globl " name "\n" name ":\n" \
   "	movem.l %d2-%d7/%a2-%a6,-(%sp)\n" \
   "	move.l 48(%sp),%a0\n" \
   "	lea 68(%a0),%a0\n" \
   "	moveq #16,%d0\n" \
   "30:	move.l -(%a0),-(%sp)\n" \
   "	dbra %d0,30b\n" \
   "	subq.l #8,%sp\n" \
   "	movem.l 40(%sp),%a2-%a4\n" \
   "	movem.l 52(%sp),%d2-%d7\n" \
   "31:	move.l " right "(%a2),%d0\n" \
   "	add.l %a3,%d0\n" \
   "	clr.w %d0\n" \
   "	move.l " left "(%a2),%d1\n" \
   "	move.l %d1,%a0\n" \
   "	add.l %a3,%d1\n" \
   "	clr.w %d1\n" \
   "	sub.l %d1,%d0\n" \
   "	jle 33f\n" \
   "	move.l %d0,%a1\n" \
   "	move.l %d1,%a5\n" \
   "	sub.l %a0,%d1\n" \
   "	move.l %d1,%a0\n" \
   "	cmp.l #1024," DELTA "\n" \
   "	jle 34f\n" \
   "	move.l #256,%d0\n" \
   "	moveq #0,%d1\n" \
   "	divu.l " DELTA ",%d0:%d1\n" \
   "32:\n" \
   MUL("%d1", "%d5") \
   "	add.l #255,%d5\n" \
   "	asr.l #8,%d5\n" \
   "	asr.l #8,%d1\n"

/* w and 1 / w for the next scan */
#define SCAN_NEXT \
   "	movem.l 40(%sp),%a2-%a4\n" \
   "35:	move.l 24(%a2),%d1\n" \
   "	add.l 100(%a2),%d1\n" \
   "	move.l %d1,24(%a2)\n" \
   "	moveq #4,%d0\n" \
   "	cmp.l %d0,%d1\n" \
   "	jle 36f\n" \
   "	moveq #1,%d0\n" \
   "	moveq #0,%d2\n" \
   "	divu.l %d1,%d0:%d2\n" \
   "	move.l %d2,%d1\n" \
   "37:\n"

#define SCAN_LEAVE(left, right, step) \
   "	move.l " left "(%a2),%d0\n" \
   "	add.l 48(%a2),%d0\n" \
   "	move.l %d0," left "(%a2)\n" \
   "	move.l " right "(%a2),%d1\n" \
   "	add.l 84(%a2),%d1\n" \
   "	move.l %d1," right "(%a2)\n" \
   "	sub.l %d0,%d1\n" \
   "	move.l %d1," DELTA "\n" \
   step \
   "	subq.l #1," N "\n" \
   "	jgt 31b\n" \
   "	moveq #0,%d0\n" \
   "38:	lea 76(%sp),%sp\n" \
   "	movem.l (%sp)+,%d2-%d7/%a2-%a6\n" \
   "	rts\n" \
   "33:	jeq 35b\n"                          /* no pixels, or ends the wrong way around */ \
   "	moveq #1,%d0\n" \
   "	jra 38b\n" \
   "34:	movem.l %a0-%a1,-(%sp)\n"           /* the quotient may not fit */ \
   "	move.l 44(%sp),-(%sp)\n" \
   "	move.l #0x1000000,-(%sp)\n" \
   "	jsr _fix_div\n" \
   "	addq.l #8,%sp\n" \
   "	movem.l (%sp)+,%a0-%a1\n" \
   "	move.l %d0,%d1\n" \
   "	jra 32b\n" \
   "36:	move.l %d1,-(%sp)\n" \
   "	move.l #0x10000,-(%sp)\n" \
   "	jsr _fix_div\n" \
   "	addq.l #8,%sp\n" \
   "	move.l %d0,%d1\n" \
   "	jra 37b\n"

asm("	.text\n"
   SCAN_ENTER("fl8_scan_floor", "28", "64")
   MUL_TO0("%d1", "%d3")
   MUL_TO0("%d1", "%d4")
   "	move.l %a0,%d1\n"
   "	move.l %d3,%a4\n"
   MUL_TO0("%d1", "%d3")
   "	add.l %d3,%d6\n"
   "	move.l %d4,%d3\n"
   MUL_TO0("%d1", "%d3")
   "	add.l %d3,%d7\n"
   "	move.l %d5,%d3\n"
   MUL("%d1", "%d3")
   "	add.l %d3,%d2\n"
   LIFT("256")
   "	move.l %a5,%d1\n"
   "	swap %d1\n"
   "	ext.l %d1\n"
   "	add.l " BASE ",%d1\n"
   "	move.l %d1,%a2\n"
   "	move.l %a4,%a3\n"
   "	move.l " WLOG ",%d0\n"
   "	lsl.l %d0,%d4\n"
   "	move.l %d4,%a4\n"
   "	lsl.l %d0,%d7\n"
   "	move.l %d7,%d1\n"
   "	move.l %d6,%d0\n"
   "	bchg #23,%d2\n"
   "	move.l %d5,%a5\n"
   "	move.l %d5,(%sp)\n"
   "	move.l %a1,%d5\n"
   "	swap %d5\n"
   "	movem.l 8(%sp),%d6-%d7/%a0-%a1\n"
   SPAN(TEXEL
      "	move.b (%a1,%d4.w),(%a2)+\n")
   SCAN_NEXT
   ALONG("36", "52", "%d6", "41")
   ALONG("72", "88", "%d3", "42")
   "	sub.l %d6,%d3\n"
   ALONG("40", "56", "%d7", "43")
   ALONG("76", "92", "%d4", "44")
   "	sub.l %d7,%d4\n"
   ALONG("44", "60", "%d2", "45")
   ALONG("80", "96", "%d5", "46")
   "	sub.l %d2,%d5\n"
   LIFT("256")
   SCAN_LEAVE("28", "64",
   "	move.l " ROW ",%d0\n"
   "	add.l %d0," BASE "\n")
   ODD("36", "%d6", "41")
   ODD("72", "%d3", "42")
   ODD("40", "%d7", "43")
   ODD("76", "%d4", "44")
   ODD("44", "%d2", "45")
   ODD("80", "%d5", "46")

   SCAN_ENTER("fl8_scan_wall_1d", "32", "68")
   "	move.l %d4,%d3\n"
   MUL("%d1", "%d4")
   "	cmp.l %a4,%d4\n"
   "	jeq 47f\n"
   "470:\n"
   "	move.l %a0,%d1\n"
   "	move.l %d4,%d3\n"
   MUL_TO0("%d1", "%d3")
   "	add.l %d3,%d7\n"
   "	move.l %d5,%d3\n"
   MUL("%d1", "%d3")
   "	add.l %d3,%d2\n"
   LIFT("512")
   "	move.l %a5,%d1\n"
   "	swap %d1\n"
   "	muls.w 26(%sp),%d1\n"               /* the row's bytes */
   "	add.l " BASE ",%d1\n"
   "	move.l %d1,%a2\n"
   "	move.l " WLOG ",%d0\n"
   "	lsl.l %d0,%d4\n"
   "	move.l %d4,%a4\n"
   "	lsl.l %d0,%d7\n"
   "	move.l %d7,%d1\n"
   "	bchg #23,%d2\n"
   "	move.l %d5,%a5\n"
   "	move.l %d5,(%sp)\n"
   "	move.l %a1,%d5\n"
   "	swap %d5\n"
   "	clr.w %d6\n"
   "	swap %d6\n"
   "	move.l %d6,%d3\n"
   "	movem.l 8(%sp),%d6-%d7/%a0-%a1/%a6\n"
   "	add.l %d3,%a0\n"
   SPAN(TEXEL_1D)
   SCAN_NEXT
   ALONG("36", "52", "%d6", "51")
   ALONG("40", "56", "%d7", "53")
   ALONG("76", "92", "%d4", "54")
   "	sub.l %d7,%d4\n"
   ALONG("44", "60", "%d2", "55")
   ALONG("80", "96", "%d5", "56")
   "	sub.l %d2,%d5\n"
   LIFT("512")
   "	move.l 88(%a2),%d0\n"
   "	add.l %d0,72(%a2)\n"
   SCAN_LEAVE("32", "68",
   "	addq.l #1," BASE "\n")
   "47:	muls.l %d1,%d3\n"
   "	cmp.l %a4,%d3\n"
   "	jeq 470b\n"
   "	moveq #0,%d4\n"
   "	jra 470b\n"
   ODD("36", "%d6", "51")
   ODD("40", "%d7", "53")
   ODD("76", "%d4", "54")
   ODD("44", "%d2", "55")
   ODD("80", "%d5", "56")
);

#endif

#endif
