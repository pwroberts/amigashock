; SPDX-License-Identifier: GPL-3.0-or-later
; 16.16 fixed-point multiply, as the engine does it. Args on the stack, result in d0.
	xdef	_fix_mul_asm
	section	code,code
_fix_mul_asm:
	ifd	CPU020
	move.l	4(sp),d0
	muls.l	8(sp),d1:d0		; 32x32 to 64; traps on a 68060
	move.w	d1,d0
	swap	d0
	rts
	else
	; From 16x16 parts. With ah, bh signed and al, bl unsigned:
	; (a*b)>>16 = ah*b + al*bh + ((al*bl)>>16), all modulo 2^32
	movem.l	d2-d3,-(sp)
	move.l	12(sp),d0		; a
	move.l	16(sp),d1		; b
	move.l	d0,d2
	swap	d2
	ext.l	d2			; ah
	muls.l	d1,d2			; ah*b
	move.w	d0,d3
	mulu.w	d1,d3			; al*bl
	clr.w	d3
	swap	d3
	swap	d1
	ext.l	d1			; bh
	and.l	#$ffff,d0		; al
	muls.l	d1,d0			; al*bh
	add.l	d2,d0
	add.l	d3,d0
	movem.l	(sp)+,d2-d3
	rts
	endc
