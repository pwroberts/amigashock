; SPDX-License-Identifier: GPL-3.0-or-later
; The two loops of loops.h for the 68020 and up. Each step of op_loop is unrolled four times, which still fits the
; 256 bytes of a 68020's instruction cache.

	section	code,code

	xdef	_op_loop
	xdef	_filter_loop

; offsets in struct op_loop
PHASE	equ	0
STEP	equ	4
SHAPE	equ	8
LOUD	equ	12
IN	equ	16
OUT	equ	20
ADDTO	equ	24
NOW	equ	28
BEFORE	equ	32
SHIFT	equ	36
COARSE	equ	38
N	equ	40

; One sample. \1: 0 plain, 1 bent by (a2)+, 2 feedback, 3 feedback of the last one only. \2: 1 to add it to (a4)+ too.
ONE	macro
	add.l	d1,d0
	bfextu	d0{0:10},d2
	ifeq	\1-1
	add.w	(a2)+,d2
	and.w	d3,d2
	endc
	ifeq	\1-2
	add.w	d5,d6
	asr.w	d7,d6
	add.w	d6,d2
	move.w	d5,d6
	and.w	d3,d2
	endc
	ifeq	\1-3
	move.w	d5,d6
	asr.w	d7,d6
	add.w	d6,d2
	and.w	d3,d2
	endc
	move.w	(a0,d2.w*2),d2
	ifge	\1-2
	move.w	(a1,d2.w*2),d5
	move.w	d5,(a3)+
	ifne	\2
	move.w	d5,d2
	ext.l	d2
	add.l	d2,(a4)+
	endc
	else
	ifne	\2
	move.w	(a1,d2.w*2),d2
	move.w	d2,(a3)+
	ext.l	d2
	add.l	d2,(a4)+
	else
	move.w	(a1,d2.w*2),(a3)+
	endc
	endc
	endm

; d4: how many
ALL	macro
	move.l	d4,-(sp)
	lsr.l	#2,d4
	beq	.few\@
	subq.l	#1,d4
	cnop	0,4
.four\@	ONE	\1,\2
	ONE	\1,\2
	ONE	\1,\2
	ONE	\1,\2
	dbra	d4,.four\@
.few\@	move.l	(sp)+,d4
	and.w	#3,d4
	beq	done
	subq.w	#1,d4
.one\@	ONE	\1,\2
	dbra	d4,.one\@
	bra	done
	endm

_op_loop
	move.l	4(sp),a0
	movem.l	d2-d7/a2-a5,-(sp)
	move.l	a0,a5
	move.l	PHASE(a5),d0
	move.l	STEP(a5),d1
	move.w	#1023,d3
	move.l	N(a5),d4
	move.l	NOW(a5),d5
	move.l	BEFORE(a5),d6
	move.w	SHIFT(a5),d7
	move.l	LOUD(a5),a1
	move.l	OUT(a5),a3
	move.l	SHAPE(a5),a0
	move.l	IN(a5),d2
	beq.s	.not_bent
	move.l	d2,a2
	move.l	ADDTO(a5),d2
	beq	bent
	move.l	d2,a4
	bra	bent_add
.not_bent
	tst.w	d7
	beq.s	.plain
	tst.w	COARSE(a5)
	bne.s	.coarse
	move.l	ADDTO(a5),d2
	beq	feedback
	move.l	d2,a4
	bra	feedback_add
.coarse	subq.w	#1,d7
	move.l	ADDTO(a5),d2
	beq	coarse
	move.l	d2,a4
	bra	coarse_add
.plain	move.l	ADDTO(a5),d2
	beq	plain
	move.l	d2,a4
	bra	plain_add

plain	ALL	0,0
plain_add
	ALL	0,1
bent	ALL	1,0
bent_add
	ALL	1,1
feedback
	ALL	2,0
feedback_add
	ALL	2,1
coarse	ALL	3,0
coarse_add
	ALL	3,1

; The last two are where they were written.
done	move.l	d0,PHASE(a5)
	move.w	-(a3),d0
	ext.l	d0
	move.l	NOW(a5),d1
	move.l	d0,NOW(a5)
	cmp.l	#1,N(a5)
	beq.s	.was
	move.w	-(a3),d1
	ext.l	d1
.was	move.l	d1,BEFORE(a5)
	movem.l	(sp)+,d2-d7/a2-a5
	rts

; offsets in struct filter_loop
F_IN	equ	0
F_ROWS	equ	4
F_OUT	equ	8
F_PART	equ	12
F_STEP	equ	16
F_TAPS	equ	20
F_SLOW	equ	24
F_N	equ	28
MOST	equ	72

_filter_loop
	move.l	4(sp),a0
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	a0,-(sp)
	move.l	F_IN(a0),a2
	move.l	F_ROWS(a0),a4
	move.l	F_OUT(a0),a3
	move.l	F_PART(a0),d3
	moveq	#0,d5
	move.w	F_STEP(a0),d5		; whole samples
	move.w	F_STEP+2(a0),d4		; and the rest
	move.l	F_SLOW(a0),d2
	move.l	F_N(a0),d7
	moveq	#MOST,d0
	sub.l	F_TAPS(a0),d0
	lea	.taps(pc),a5
	move.l	d0,d1
	add.l	d1,d1
	add.l	d0,d1			; each tap is 6 bytes
	lea	(a5,d1.l*2),a5
	moveq	#7,d6
	cnop	0,4
.next	bfextu	d3{16:4},d1
	move.l	a2,a0
	move.l	(a4,d1.l*4),a1
	moveq	#0,d0
	jmp	(a5)
	cnop	0,4
.taps	rept	MOST
	move.w	(a0)+,d1
	muls.w	(a1)+,d1
	add.l	d1,d0
	endr
	asr.l	#8,d0
	asr.l	#2,d0
	move.l	d0,d1
	sub.l	d2,d1
	asr.l	d6,d1
	add.l	d1,d2
	sub.l	d2,d0
	move.l	d0,(a3)+
	moveq	#0,d1
	add.w	d4,d3
	addx.l	d5,d1
	lea	(a2,d1.l*2),a2
	subq.l	#1,d7
	bne	.next
	move.l	(sp)+,a0
	move.l	a2,F_IN(a0)
	move.l	a3,F_OUT(a0)
	and.l	#$ffff,d3
	move.l	d3,F_PART(a0)
	move.l	d2,F_SLOW(a0)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
