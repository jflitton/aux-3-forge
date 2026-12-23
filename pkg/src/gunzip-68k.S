/*
 * gunzip's two loops for A/UX's 68020, 68030 and 68040: gunzip.c has the slower C they
 * take the place of.
 */

/*
 *	uint32_t crc32_bytes(uint32_t crc, const unsigned char *p, size_t n,
 *		const uint32_t table[256]);
 *
 * crc32()'s loop, without its complements before and after.
 */
	.macro	CRC
	move.b	(%a0)+, %d2
	eor.b	%d0, %d2
	lsr.l	#8, %d0
	move.l	(%a1,%d2.l*4), %d3
	eor.l	%d3, %d0
	.endm

	.text
	.balignw 4, 0x4e71
	.globl	crc32_bytes
	.type	crc32_bytes, @function
crc32_bytes:
	movem.l	%d2-%d4, -(%sp)
	move.l	16(%sp), %d0
	movea.l	20(%sp), %a0
	move.l	24(%sp), %d1
	movea.l	28(%sp), %a1
	moveq	#0, %d2
	move.l	%d1, %d4
	lsr.l	#4, %d4			/* sixteen at a time */
	beq.w	2f
	.balignw 4, 0x4e71
1:	.rept	16
	CRC
	.endr
	subq.l	#1, %d4
	bne.w	1b
2:	moveq	#15, %d4		/* then the rest */
	and.l	%d4, %d1
	beq.s	4f
3:	CRC
	subq.l	#1, %d1
	bne.s	3b
4:	movem.l	(%sp)+, %d2-%d4
	rts

/*
 *	int inflate_fast(struct fast *f);
 *
 * Decodes symbols while there are 8 bytes of input left, the most one symbol and its
 * distance can use, and room before the end of the window for the longest match. Returns
 * FAST_MORE when there aren't, FAST_END after the block's end code, or FAST_BADCODE or
 * FAST_BADDIST. The tables' entries are gunzip.c's:
 *
 *	bit 31		a literal
 *	bits 16-30	the literal, a length's or distance's base, or a second table's index
 *	bits 8-15	how many extra bits follow, or LINK + the second table's bits, END, BAD
 *	bits 0-7	how many bits the code takes
 *
 * A shift takes its count from the low six bits of a register, so an entry is itself the
 * count of its code's bits.
 *
 * d7 has the input's next bits, from the bottom, and d6 how many: always more than 16
 * where a code is looked up. a0 is the input, a1 the output, a2 and a3 the length and
 * distance tables, a5 masks[], a6 f.
 */
	.set	F_IN, 0			/* struct fast, in gunzip.c */
	.set	F_INLIM, 4
	.set	F_OUT, 8
	.set	F_OUTLIM, 12
	.set	F_WIN, 16
	.set	F_HOLD, 20
	.set	F_BITS, 24
	.set	F_LEN, 28
	.set	F_DIST, 32
	.set	F_FULL, 36

	.set	WSIZE, 32768
	.set	LENMASK, 0x1ff		/* LENROOT's 9 bits */
	.set	DISTMASK, 0xff		/* DISTROOT's 8 */
	.set	LINK, 0x10
	.set	ENDBIT, 5		/* END is 0x20 */
	.set	BADBIT, 6		/* BAD is 0x40 */

	.set	FAST_MORE, 0
	.set	FAST_END, 1
	.set	FAST_BADCODE, 2
	.set	FAST_BADDIST, 3

/* 16 more bits: there are 16 or fewer. d5 is 16. */
	.macro	REFILL
	moveq	#0, %d4
	move.w	(%a0)+, %d4
	rol.w	#8, %d4
	lsl.l	%d6, %d4
	or.l	%d4, %d7
	add.l	%d5, %d6
	.endm

	.macro	NEED17
	cmp.l	%d5, %d6
	bhi.s	8f
	REFILL
8:
	.endm

/* to = the entry d0's base and its d1 extra bits */
	.macro	EXTRA to
	cmp.l	%d1, %d6
	bhs.s	8f
	REFILL
8:	move.l	(%a5,%d1.l*4), \to
	and.l	%d7, \to
	lsr.l	%d1, %d7
	sub.l	%d1, %d6
	swap	%d0
	add.w	%d0, \to
	.endm

	.balignw 4, 0x4e71
	.globl	inflate_fast
	.type	inflate_fast, @function
inflate_fast:
	movem.l	%d2-%d7/%a2-%a6, -(%sp)
	movea.l	48(%sp), %a6
	movea.l	F_IN(%a6), %a0
	movea.l	F_OUT(%a6), %a1
	movea.l	F_LEN(%a6), %a2
	movea.l	F_DIST(%a6), %a3
	lea	masks, %a5
	move.l	F_HOLD(%a6), %d7
	move.l	F_BITS(%a6), %d6
	moveq	#16, %d5
	bra.s	.Lnext

	.balignw 4, 0x4e71
.Lliteral:
	lsr.l	%d0, %d7
	sub.b	%d0, %d6
	swap	%d0
	move.b	%d0, (%a1)+
.Lnext:
	cmpa.l	F_INLIM(%a6), %a0
	bhi.w	.Lmore
	cmpa.l	F_OUTLIM(%a6), %a1
	bhi.w	.Lmore
	NEED17
	move.l	%d7, %d0
	and.l	#LENMASK, %d0
	move.l	(%a2,%d0.l*4), %d0
	bmi.s	.Lliteral

.Llength:
	lsr.l	%d0, %d7
	sub.b	%d0, %d6
	moveq	#0, %d1
	move.w	%d0, %d1
	lsr.w	#8, %d1
	beq.s	1f
	cmp.w	#LINK, %d1
	bhs.w	.Llenlink
	EXTRA	%d2
	bra.s	2f
1:	swap	%d0
	moveq	#0, %d2
	move.w	%d0, %d2
2:
	NEED17
	move.l	%d7, %d0
	and.l	#DISTMASK, %d0
	move.l	(%a3,%d0.l*4), %d0
.Ldistance:
	lsr.l	%d0, %d7
	sub.b	%d0, %d6
	moveq	#0, %d1
	move.w	%d0, %d1
	lsr.w	#8, %d1
	beq.s	1f
	cmp.w	#LINK, %d1
	bhs.w	.Ldistlink
	EXTRA	%d3
	bra.s	2f
1:	swap	%d0
	moveq	#0, %d3
	move.w	%d0, %d3
2:
	movea.l	%a1, %a4
	suba.l	%d3, %a4
	cmpa.l	F_WIN(%a6), %a4
	blo.s	.Lwrap

/* the match: d2 bytes from a4, which is d3 back */
.Lcopy:
	cmp.l	%d5, %d2
	bhi.s	.Llong
.Lshort:
	neg.l	%d2
	jmp	(.Lcopied,%pc,%d2.l*2)
	.rept	16
	move.b	(%a4)+, (%a1)+
	.endr
.Lcopied:
	bra.w	.Lnext

/* more than 16 bytes: by longs, unless it repeats what it's writing */
.Llong:
	subq.l	#4, %d3
	blo.s	.Lrepeat
	move.l	%d2, %d4
	lsr.l	#2, %d4
	subq.l	#1, %d4
1:	move.l	(%a4)+, (%a1)+
	dbra	%d4, 1b
	and.l	#3, %d2
	bra.w	.Lshort
.Lrepeat:
	.rept	16
	move.b	(%a4)+, (%a1)+
	.endr
	sub.l	%d5, %d2
	cmp.l	%d5, %d2
	bhi.s	.Lrepeat
	bra.w	.Lshort

/* It starts before the window's first byte, so near its end, if that has been filled */
.Lwrap:
	moveq	#FAST_BADDIST, %d0
	tst.l	F_FULL(%a6)
	beq.s	.Lreturn
	adda.l	#WSIZE, %a4
	move.l	F_WIN(%a6), %d4
	add.l	#WSIZE, %d4
	sub.l	%a4, %d4		/* what's left before the end */
	cmp.l	%d4, %d2
	bls.w	.Lcopy
	sub.l	%d4, %d2
1:	move.b	(%a4)+, (%a1)+
	subq.l	#1, %d4
	bne.s	1b
	movea.l	F_WIN(%a6), %a4
	bra.w	.Lcopy

/* a code longer than the first table's: d1 is LINK + the second's bits */
.Llenlink:
	btst	#ENDBIT, %d1
	bne.s	.Lend
	btst	#BADBIT, %d1
	bne.s	.Lbad
	sub.w	%d5, %d1
	move.l	(%a5,%d1.l*4), %d4
	and.l	%d7, %d4
	swap	%d0
	add.w	%d0, %d4
	move.l	(%a2,%d4.l*4), %d0
	bmi.w	.Lliteral
	bra.w	.Llength
.Ldistlink:
	btst	#BADBIT, %d1
	bne.s	.Lbad
	sub.w	%d5, %d1
	move.l	(%a5,%d1.l*4), %d4
	and.l	%d7, %d4
	swap	%d0
	add.w	%d0, %d4
	move.l	(%a3,%d4.l*4), %d0
	bra.w	.Ldistance

.Lend:
	moveq	#FAST_END, %d0
	bra.s	.Lreturn
.Lbad:
	moveq	#FAST_BADCODE, %d0
	bra.s	.Lreturn
.Lmore:
	moveq	#FAST_MORE, %d0
.Lreturn:
	move.l	%a0, F_IN(%a6)
	move.l	%a1, F_OUT(%a6)
	move.l	%d7, F_HOLD(%a6)
	move.l	%d6, F_BITS(%a6)
	movem.l	(%sp)+, %d2-%d7/%a2-%a6
	rts

	.section .rodata
	.align	4
masks:	.long	0, 1, 3, 7, 0xf, 0x1f, 0x3f, 0x7f, 0xff
	.long	0x1ff, 0x3ff, 0x7ff, 0xfff, 0x1fff, 0x3fff, 0x7fff
