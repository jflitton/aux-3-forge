/*
 * SHA-256's compression function for A/UX's 68020, 68030 and 68040:
 *
 *	void sha256_blocks(uint32_t h[8], const unsigned char *p, size_t n);
 *
 * puts the n 64-byte blocks at p (n > 0) through h. sha.c has the same in C, for this
 * machine's tests.
 *
 * What was "a" stays in one register for the four rounds it's a, b, c and d, and what was
 * "e" for the four it's e, f, g and h, so four rounds written out need no moves between
 * registers. Only e to h are in data registers, which can be rotated: a's copy in one is
 * the sum the round before made. A rotation by more than 8 is a swap (16) and a shorter
 * one the other way.
 */
	.set	W, 0			/* the message schedule, 64 longs, on the stack */
	.set	ARGS, 256 + 44 + 4	/* above it, 11 registers and the return address */

/*
 * w = s1(w2) + w7 + s0(w15) + w16, for the next word at a1. w16 and w2 come in
 * registers, from the words before; w15 is left for the next word, as its w16, and the
 * new word replaces w2.
 */
	.macro	SCHED w16, w15, w2
	move.l	-60(%a1), \w15
	move.l	\w15, %d0		/* s0: ror 7 ^ ror 18 ^ shift 3 */
	swap	%d0
	rol.l	#5, %d0
	eor.l	\w15, %d0
	ror.l	#7, %d0
	move.l	\w15, %d1
	lsr.l	#3, %d1
	eor.l	%d1, %d0
	add.l	%d0, \w16
	move.l	\w2, %d0		/* s1: ror 17 ^ ror 19 ^ shift 10 */
	ror.l	#2, %d0
	eor.l	\w2, %d0
	swap	%d0
	ror.l	#1, %d0
	lsr.l	#8, \w2
	lsr.l	#2, \w2
	eor.l	%d0, \w2
	add.l	\w16, \w2
	add.l	-28(%a1), \w2
	move.l	\w2, (%a1)+
	.endm

/*
 * A round. a (its copy in a data register) and x, which is b ^ c, come from the round
 * before; s and y are scratch, and leave the next round's a and x.
 */
	.macro	ROUND b, d, e, f, g, h, a, s, x, y
	move.l	\e, \s			/* S1: ror 6 ^ ror 11 ^ ror 25 */
	swap	\s
	rol.l	#2, \s
	eor.l	\e, \s
	ror.l	#5, \s
	eor.l	\e, \s
	ror.l	#6, \s
	add.l	(%a0)+, \h
	add.l	(%a1)+, \h
	add.l	\s, \h
	move.l	\f, \y			/* Ch: g ^ (e & (f ^ g)) */
	eor.l	\g, \y
	and.l	\e, \y
	eor.l	\g, \y
	add.l	\y, \h
	move.l	\a, \s			/* S0: ror 2 ^ ror 13 ^ ror 22 */
	swap	\s
	rol.l	#7, \s
	eor.l	\a, \s
	swap	\s
	rol.l	#5, \s
	eor.l	\a, \s
	ror.l	#2, \s
	move.l	\b, \y			/* Maj: b ^ ((a ^ b) & (b ^ c)) */
	eor.l	\a, \y
	and.l	\y, \x
	eor.l	\y, \x
	eor.l	\a, \x
	add.l	\x, \s
	add.l	\h, \s
	add.l	\d, \h
	movea.l	\s, \d
	.endm

	.text
	.balignw 4, 0x4e71
	.globl	sha256_blocks
	.type	sha256_blocks, @function
sha256_blocks:
	movem.l	%d2-%d7/%a2-%a6, -(%sp)
	lea	-256(%sp), %sp
.Lblock:
	movea.l	ARGS+4(%sp), %a0
	lea	W(%sp), %a1
	.rept	16
	move.l	(%a0)+, (%a1)+
	.endr
	move.l	%a0, ARGS+4(%sp)

	lea	256(%sp), %a2
	move.l	-64(%a1), %d2
	move.l	-8(%a1), %d4
	move.l	-4(%a1), %d5
	.balignw 4, 0x4e71
.Lsched:
	SCHED	%d2, %d3, %d4
	SCHED	%d3, %d2, %d5
	SCHED	%d2, %d3, %d4
	SCHED	%d3, %d2, %d5
	cmpa.l	%a2, %a1
	bne.w	.Lsched

	movea.l	ARGS(%sp), %a6
	movem.l	(%a6), %a2-%a5
	movem.l	16(%a6), %d4-%d7
	lea	W(%sp), %a0
	lea	K256, %a1
	lea	256(%a1), %a6
	move.l	%a2, %d2
	move.l	%a3, %d1
	move.l	%a4, %d0
	eor.l	%d0, %d1
	.balignw 4, 0x4e71
.Lround:
	/*	b    d    e    f    g    h    a    s    x    y */
	ROUND	%a3, %a5, %d4, %d5, %d6, %d7, %d2, %d0, %d1, %d3
	ROUND	%a2, %a4, %d7, %d4, %d5, %d6, %d0, %d2, %d3, %d1
	ROUND	%a5, %a3, %d6, %d7, %d4, %d5, %d2, %d0, %d1, %d3
	ROUND	%a4, %a2, %d5, %d6, %d7, %d4, %d0, %d2, %d3, %d1
	cmpa.l	%a6, %a1
	bne.w	.Lround

	movea.l	ARGS(%sp), %a6
	add.l	%d2, (%a6)+
	move.l	%a3, %d0
	add.l	%d0, (%a6)+
	move.l	%a4, %d0
	add.l	%d0, (%a6)+
	move.l	%a5, %d0
	add.l	%d0, (%a6)+
	add.l	%d4, (%a6)+
	add.l	%d5, (%a6)+
	add.l	%d6, (%a6)+
	add.l	%d7, (%a6)+
	subq.l	#1, ARGS+8(%sp)
	bne.w	.Lblock

	lea	256(%sp), %sp
	movem.l	(%sp)+, %d2-%d7/%a2-%a6
	rts

	.section .rodata
	.align	4
K256:
	.long	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1
	.long	0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3
	.long	0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786
	.long	0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da
	.long	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147
	.long	0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13
	.long	0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b
	.long	0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070
	.long	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a
	.long	0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208
	.long	0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
