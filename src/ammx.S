/* The hot loops of src/draw.c in AMMX. No assembler of ours knows the instructions as the core has them, so they are words
   here: am OP,a,b,d is "OP a,b,d". A register is a number: 0-7 D0-D7, 8-31 E0-E23. ('|' starts a comment for this
   assembler: + stands for or.) */
#define E(n) (8+(n))
#define LOAD   0x01
#define TRANSHI 0x02                           /* am TRANSHI,a,0,d: words 0 and 1 of a to a+3 in d and d+1 */
#define TRANSLO 0x03                           /* words 2 and 3 */
#define STORE  0x04
#define PACKUSWB 0x06                           /* am PACKUSWB,to,b,d */
#define PACK3216 0x07
#define PAND   0x08
#define POR    0x09
#define PADDW  0x11
#define PSUBW  0x13                             /* d = b - a */
#define PSUBUSB 0x16                            /* d = b - a, 0 at least */
#define PMULH  0x1a                             /* a b >> 16 */
#define PMULL  0x1b                             /* a b, the low word */
#define PMUL88 0x18                             /* a b >> 8 */
#define PMINSW 0x31
#define PMAXSW 0x35
/* <ea> fields */
#define AI(n) (0x10+(n))
#define AP(n) (0x18+(n))
#define DIRTY 164                               /* bytes from a line of dirty[] to the next */

	.macro am op,a,b,d                      /* a: a register */
	.short 0xfe00+((\a)&16)*16+((\b)&16)*8+((\d)&16)*4+((\a)&15), ((\b)&15)*4096+((\d)&15)*256+\op
	.endm
	.macro amm op,ea,b,d                    /* a in memory */
	.short 0xfe00+((\b)&16)*8+((\d)&16)*4+\ea, ((\b)&15)*4096+((\d)&15)*256+\op
	.endm
	.macro amx op,ea,ix,b,d
	amm \op,\ea,\b,\d
	.short \ix
	.endm
	.macro amw n,d                          /* LOAD #n.W,d: four times n */
	.short 0xff3c+((\d)&16)*4, ((\d)&15)*256+LOAD, \n
	.endm
	.macro ami op,n,b,d                     /* a: #n.W */
	.short 0xff3c+((\b)&16)*8+((\d)&16)*4, ((\b)&15)*4096+((\d)&15)*256+\op, \n
	.endm
	.macro amd op,an,disp,b,d               /* a: disp(An) */
	amm \op,0x28+\an,\b,\d
	.short \disp
	.endm
	.macro vperm hi,lo,a,b,d
	.short 0xfe3f+((\a)&16)*16+((\b)&16)*8+((\d)&16)*4, ((\b)&15)*4096+((\d)&15)*256+((\a)&15), \hi, \lo
	.endm
	.macro amq n0,n1,n2,n3,d                /* LOAD #n.Q,d */
	.short 0xfe3c+((\d)&16)*4, ((\d)&15)*256+LOAD, \n0, \n1, \n2, \n3
	.endm
	.macro splat a,d                        /* VPERM: the low word of Da, four times */
	.short 0xfe3f+((\d)&16)*4, (\a)*4096+((\d)&15)*256+\a, 0x6767, 0x6767
	.endm

	.text
	.globl	am_stamp, am_edge, am_sides, am_tri, am_dot, am_light, am_grey, am_xor, am_masked, am_layers, am_curves, am_poster

/* one row of an edge: from d3 (left) to d4, 1/4096 pixel, both on the screen; E0 the colour, E1 the colour times the row's
   height, E5 the height times 256; d7 = 12; the line's sums at (a0), its dirty bytes at (a1).
   full: the height is 16 and a4 is 2^24 / (d4 - d3); else it is in a5, and a4 is found here */
	.macro	therow full
	move.l	%d3,%d5
	lsr.l	%d7,%d5
	move.l	%d4,%d6
	lsr.l	%d7,%d6
	cmp.l	%d5,%d6
	bne	5f
	/* all in one pixel */
	add.l	%d4,%d3
	and.w	#8191,%d3
	move.w	#8192,%d4
	sub.w	%d3,%d4
	.if	\full
	lsr.w	#1,%d4
	.else
	move.l	%a5,%d3
	mulu.w	%d3,%d4
	lsr.l	#5,%d4
	.endif
	lea	(%a0,%d5.l*8),%a2
	addq.l	#1,%d5
	splat	4,E(2)
	lsr.l	#3,%d6
	lsr.l	#3,%d5
	am	PMUL88,E(2),E(0),E(2)
	amd	LOAD,2,8,0,E(4)
	am	PSUBW,E(2),E(1),E(3)
	st	(%a1,%d6.l)
	amm	PADDW,AI(2),E(2),E(2)
	st	(%a1,%d5.l)
	am	PADDW,E(4),E(3),E(3)
	amm	STORE,AP(2),E(2),0
	amm	STORE,AI(2),E(3),0
	bra	9f
5:	/* over several */
	.if	\full == 0
	move.l	%d4,%d0
	sub.l	%d3,%d0
	move.l	%a5,%d1
	swap	%d1
	lsl.l	#4,%d1
	divu.l	%d0,%d1
	move.l	%d1,%a4
	.else
	move.l	%d0,%a5
	move.l	%d1,%a6
	.endif
	and.l	#4095,%d3
	lea	(%a0,%d5.l*8),%a2
	neg.l	%d3
	and.l	#4095,%d4               /* of the last pixel */
	add.l	#4096,%d3               /* of the first */
	move.l	%a4,%d0
	move.l	%a4,%d1
	mulu.l	%d3,%d0                 /* the two ends side by side: a product takes 4 clocks */
	mulu.l	%d4,%d1
	lsr.l	%d7,%d0
	lsr.l	%d7,%d1
	mulu.l	%d0,%d3
	mulu.l	%d1,%d4
	move.l	%d5,%d1                 /* the marks */
	lsl.l	#3,%d3                  /* >> 13, in the upper half */
	lsl.l	#3,%d4
	lsr.l	#3,%d1
	vperm	0x4545,0x4545,3,3,E(2)
	vperm	0x4545,0x4545,4,4,E(6)
	move.l	%d6,%d3
	addq.l	#1,%d3
	am	PMINSW,E(5),E(2),E(2)
	lsr.l	#3,%d3
	am	PSUBW,E(6),E(5),E(6)
	st	(%a1,%d1.l)
	am	PMUL88,E(2),E(0),E(4)
	st	(%a1,%d3.l)
	am	PMUL88,E(6),E(0),E(2)   /* all but the last pixel's */
	sub.l	%d1,%d3
	amm	PADDW,AI(2),E(4),E(3)
	sub.l	%d5,%d6
	subq.l	#2,%d3
	bge	7f
6:	amm	STORE,AP(2),E(3),0
	subq.l	#2,%d6
	bge	8f
5:	am	PSUBW,E(4),E(2),E(3)
	am	PSUBW,E(2),E(1),E(4)
	amm	PADDW,AI(2),E(3),E(3)
	amd	PADDW,2,8,E(4),E(4)
	amm	STORE,AP(2),E(3),0
	amm	STORE,AI(2),E(4),0
	.subsection 1
7:	lea	1(%a1,%d1.l),%a3        /* more marks between */
4:	st	(%a3)+
	dbra	%d3,4b
	bra	6b
8:	move.l	%a4,%d3                 /* the pixels between */
	am	POR,E(2),E(2),E(6)
	lsr.l	#1,%d3
	add.l	%d3,%d0
4:	splat	0,E(2)
	add.l	%a4,%d0
	am	PMINSW,E(5),E(2),E(2)
	am	PMUL88,E(2),E(0),E(2)
	am	PSUBW,E(4),E(2),E(3)
	am	POR,E(2),E(2),E(4)
	amm	PADDW,AI(2),E(3),E(3)
	amm	STORE,AP(2),E(3),0
	dbra	%d6,4b
	am	POR,E(6),E(6),E(2)
	bra	5b
	.previous
	.if	\full
	move.l	%a5,%d0
	move.l	%a6,%d1
	.endif
9:
	.endm

	/* (struct Rec *r, Px *p, u8 *m, const Px *c, int till, int stride): an edge from r->y0 to till, 1/16 row, all of it on the
	   screen; its x goes on in r. d0 x, d1 dx, d2 y, or in whole rows how many: y is then where c was */
	.balignw 16,0x4e71
am_edge:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a2
	movem.l	52(%sp),%a0-%a1
	move.l	60(%sp),%a4
	movem.l	(%a2),%d0-%d1
	move.w	8(%a2),%d2
	moveq	#12,%d7
	ext.l	%d2
	amm	LOAD,AI(4),0,E(0)
.Lrows:
	move.l	64(%sp),%d3
	moveq	#15,%d4
	sub.l	%d2,%d3
	ble	.Ledge_end
	and.l	%d2,%d4
	bne	.Lpart
	moveq	#16,%d5
	cmp.l	%d5,%d3
	blt	.Lpart
	/* whole rows */
	lsr.l	#4,%d3
	move.l	%d3,%d4
	lsl.l	#4,%d4
	add.l	%d2,%d4
	move.l	%d4,60(%sp)
	move.l	%d3,%d2
	subq.l	#1,%d2
	move.l	%d1,%d4
	beq.s	2f
	bpl.s	1f
	neg.l	%d4
1:	move.l	#1<<24,%d5
	divu.l	%d4,%d5
	move.l	%d5,%a4
2:	amw	4096,E(5)
	am	PMUL88,E(5),E(0),E(1)           /* 16 of 16 rows */
3:	move.l	%d0,%d3
	add.l	%d1,%d0
	move.l	%d0,%d4
	tst.l	%d1
	bpl.s	4f
	exg	%d3,%d4
4:	therow	1
	add.l	68(%sp),%a0
	lea	DIRTY(%a1),%a1
	dbra	%d2,3b
	move.l	60(%sp),%d2
	bra	.Lrows
.Lpart:                                         /* part of a row: d5 its height */
	moveq	#16,%d5
	sub.l	%d4,%d5
	cmp.l	%d3,%d5
	ble.s	1f
	move.l	%d3,%d5
1:	move.l	%d1,%d6
	move.l	%d0,%d3
	asr.l	#4,%d6
	add.l	%d5,%d2
	muls.l	%d5,%d6
	move.l	%d5,%a5
	add.l	%d6,%d0
	lsl.l	#8,%d5
	move.l	%d0,%d4
	splat	5,E(5)
	tst.l	%d1
	bpl.s	2f
	exg	%d3,%d4
2:	move.l	%d0,56(%sp)
	am	PMUL88,E(5),E(0),E(1)
	move.l	%d1,60(%sp)
	therow	0
	movem.l	56(%sp),%d0-%d1
	add.l	68(%sp),%a0
	lea	DIRTY(%a1),%a1
	bra	.Lrows
.Ledge_end:
	move.l	48(%sp),%a2
	move.l	%d0,(%a2)
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

	/* (const int *s, Px *p, int rows, int stride, const Px *c): rows of a small disc; gives the next row's s */
	.balignw 16,0x4e71
am_stamp:
	movem.l	%d2/%d4/%a2,-(%sp)
	movem.l	16(%sp),%a0-%a1
	movem.l	24(%sp),%d0/%d4
	move.l	32(%sp),%a2
	amm	LOAD,AI(2),0,E(0)
1:	move.l	(%a0)+,%d1
	subq.w	#1,%d1
	bmi.s	3f
2:	move.l	(%a0)+,%d2              /* its place, the difference */
	splat	2,E(2)
	swap	%d2
	am	PMUL88,E(2),E(0),E(2)
	lea	(%a1,%d2.w),%a2
	amm	PADDW,AI(2),E(2),E(2)
	amm	STORE,AI(2),E(2),0
	dbra	%d1,2b
3:	add.l	%d4,%a1
	subq.l	#1,%d0
	bne.s	1b
	move.l	%a0,%d0
	movem.l	(%sp)+,%d2/%d4/%a2
	rts

	/* (const Side *s, int n) */
	.balignw 16,0x4e71
am_sides:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a6
	moveq	#12,%d7
1:	movem.l	(%a6)+,%d2-%d4/%a0-%a2
	move.l	%d2,%a5
	lsl.l	#8,%d2
	amm	LOAD,AI(2),0,E(0)
	splat	2,E(5)
	am	PMUL88,E(5),E(0),E(1)
	therow	0
	subq.l	#1,52(%sp)
	bne	1b
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

	/* (const struct am_tri *t, u8 *p, int rows, int cells, int stride)
	   E0-E2: how far inside, for the row's first four pixels; E3-E5: for four pixels more; E6-E8: for a row more */
	.macro	four d                          /* the darkness of four pixels, and on to the next four */
	am	PMINSW,E(9),E(12),E(15)
	am	PMINSW,E(10),E(13),E(16)
	am	PADDW,E(3),E(12),E(12)
	am	PMINSW,E(10),E(14),E(17)
	am	PADDW,E(15),E(16),E(15)
	am	PADDW,E(4),E(13),E(13)
	am	PADDW,E(15),E(17),E(15)
	am	PADDW,E(5),E(14),E(14)
	am	PMUL88,E(11),E(15),\d
	.endm
	.balignw 16,0x4e71
am_tri:
	movem.l	%d2-%d5,-(%sp)
	movem.l	20(%sp),%a0-%a1
	movem.l	28(%sp),%d2-%d4
	amq	0,1,2,3,E(18)
	.irp	i,0,1,2
	move.w	(%a0)+,%d0
	splat	0,E(\i)
	.endr
	.irp	i,0,1,2
	move.w	(%a0)+,%d0
	splat	0,E(3+\i)
	am	PMULL,E(18),E(3+\i),E(19)
	am	PADDW,E(3+\i),E(3+\i),E(3+\i)
	am	PADDW,E(19),E(\i),E(\i)
	am	PADDW,E(3+\i),E(3+\i),E(3+\i)
	.endr
	.irp	i,0,1,2
	move.w	(%a0)+,%d0
	splat	0,E(6+\i)
	.endr
	move.w	(%a0)+,%d0
	splat	0,E(10)
	neg.w	%d0
	splat	0,E(9)
	move.w	(%a0)+,%d0
	splat	0,E(11)
	subq.l	#2,%d3
	bmi	.Ltri1
	beq	.Ltri2
	addq.l	#2,%d3
	move.l	%d3,%d5
	lsl.l	#3,%d5
	sub.l	%d5,%d4                 /* from a row's end to the next */
	subq.l	#1,%d3
1:	am	POR,E(0),E(0),E(12)
	move.l	%d3,%d1
	am	POR,E(1),E(1),E(13)
	am	POR,E(2),E(2),E(14)
2:	four	E(18)
	amm	LOAD,AI(1),0,E(20)
	four	E(19)
	am	PACKUSWB,E(18),E(18),E(19)
	am	PSUBUSB,E(18),E(20),E(20)
	amm	STORE,AP(1),E(20),0
	dbra	%d1,2b
	am	PADDW,E(6),E(0),E(0)
	am	PADDW,E(7),E(1),E(1)
	am	PADDW,E(8),E(2),E(2)
	add.l	%d4,%a1
	subq.l	#1,%d2
	bne.s	1b
	movem.l	(%sp)+,%d2-%d5
	rts

	.macro	triangle n
1:	am	POR,E(0),E(0),E(12)
	am	POR,E(1),E(1),E(13)
	am	POR,E(2),E(2),E(14)
	four	E(18)
	am	PADDW,E(6),E(0),E(0)
	four	E(19)
	am	PADDW,E(7),E(1),E(1)
	.if	\n > 1
	four	E(20)
	four	E(21)
	.endif
	am	PADDW,E(8),E(2),E(2)
	am	PACKUSWB,E(18),E(18),E(19)
	amm	LOAD,AI(1),0,E(19)
	.if	\n > 1
	am	PACKUSWB,E(20),E(20),E(21)
	amd	LOAD,1,8,0,E(21)
	.endif
	am	PSUBUSB,E(18),E(19),E(19)
	.if	\n > 1
	am	PSUBUSB,E(20),E(21),E(21)
	.endif
	subq.l	#1,%d2
	amm	STORE,AI(1),E(19),0
	.if	\n > 1
	amd	STORE,1,8,E(21),0
	.endif
	add.l	%d4,%a1
	bne	1b
	movem.l	(%sp)+,%d2-%d5
	rts
	.endm
	.balignw 16,0x4e71
.Ltri1:	triangle 1
	.balignw 16,0x4e71
.Ltri2:	triangle 2

	/* (const struct am_dot *t, u8 *p, int rows, int cells, int stride)
	   E0: y of the row, E1: a row, E2 the middle; E12 on: x x of each four pixels. The usual widths are written out: the end of a
	   short loop costs 17 clocks, and a store that waits for its number 4 */
	.macro	dotted n                        /* rows of \n * 8 pixels */
	.irp	i,0,1,2,3,4,5
	.if	\i < 2*\n
	am	PMULH,E(3),E(3),E(12+\i)
	am	PADDW,E(4),E(3),E(3)
	.endif
	.endr
1:	am	PMULH,E(0),E(0),E(5)
	am	PADDW,E(1),E(0),E(0)
	am	PSUBW,E(5),E(2),E(5)
	.irp	i,0,1,2,3,4,5
	.if	\i < 2*\n
	am	PSUBW,E(12+\i),E(5),E(18+\i)
	.endif
	.endr
	.irp	i,0,1,2,3,4,5
	.if	\i < 2*\n
	am	PMINSW,E(10),E(18+\i),E(18+\i)
	.endif
	.endr
	.irp	i,0,1,2
	.if	\i < \n
	am	PACKUSWB,E(18+2*\i),E(18+2*\i),E(19+2*\i)
	amd	LOAD,1,8*\i,0,E(19+2*\i)
	.endif
	.endr
	.irp	i,0,1,2
	.if	\i < \n
	am	PSUBUSB,E(18+2*\i),E(19+2*\i),E(19+2*\i)
	.endif
	.endr
	subq.l	#1,%d0
	.irp	i,0,1,2
	.if	\i < \n
	amd	STORE,1,8*\i,E(19+2*\i),0
	.endif
	.endr
	add.l	%d1,%a1                 /* leaves the flags */
	bne	1b
	movem.l	(%sp)+,%d2-%d3
	rts
	.endm
	.balignw 16,0x4e71
am_dot:
	movem.l	%d2-%d3,-(%sp)
	movem.l	12(%sp),%a0-%a1
	amq	0,1,2,3,E(18)
	move.w	(%a0)+,%d0
	move.w	(%a0)+,%d1
	splat	0,E(3)
	move.w	(%a0)+,%d2
	splat	1,E(0)
	move.w	(%a0)+,%d3
	splat	2,E(1)
	move.w	(%a0)+,%d0
	splat	3,E(2)
	splat	0,E(10)
	am	PMULL,E(18),E(1),E(19)
	movem.l	20(%sp),%d0-%d2
	am	PADDW,E(1),E(1),E(4)
	am	PADDW,E(19),E(3),E(3)   /* x of four pixels */
	am	PADDW,E(4),E(4),E(4)
	exg	%d1,%d2                 /* d0 rows, d1 the stride, d2 cells */
	subq.l	#2,%d2
	bmi	.Ldot1
	beq	.Ldot2
	subq.l	#1,%d2
	beq	.Ldot3
	addq.l	#3,%d2                  /* any width */
	move.l	%d2,%d3
	lsl.l	#3,%d3
	sub.l	%d3,%d1                 /* from a row's end to the next */
	am	PADDW,E(4),E(4),E(6)    /* 8 pixels */
	am	PADDW,E(4),E(3),E(4)
	subq.l	#1,%d2
1:	am	PMULH,E(0),E(0),E(5)
	am	PADDW,E(1),E(0),E(0)
	am	POR,E(3),E(3),E(12)
	am	PSUBW,E(5),E(2),E(5)
	am	POR,E(4),E(4),E(13)
	am	PMULH,E(3),E(3),E(15)
	move.l	%d2,%d3
	am	PMULH,E(4),E(4),E(16)
2:	am	PSUBW,E(15),E(5),E(15)
	am	PSUBW,E(16),E(5),E(16)
	am	PMINSW,E(10),E(15),E(15)
	am	PMINSW,E(10),E(16),E(16)
	am	PADDW,E(6),E(12),E(12)
	am	PACKUSWB,E(15),E(15),E(16)
	amm	LOAD,AI(1),0,E(20)
	am	PADDW,E(6),E(13),E(13)
	am	PSUBUSB,E(15),E(20),E(20)
	am	PMULH,E(12),E(12),E(15)
	am	PMULH,E(13),E(13),E(16)
	amm	STORE,AP(1),E(20),0
	dbra	%d3,2b
	add.l	%d1,%a1
	subq.l	#1,%d0
	bne	1b
	movem.l	(%sp)+,%d2-%d3
	rts
	.balignw 16,0x4e71
.Ldot1:	dotted	1
	.balignw 16,0x4e71
.Ldot2:	dotted	2
	.balignw 16,0x4e71
.Ldot3:	dotted	3

/* a finished line: struct { Px *p; u8 *m; u32 *out; const Px *bg; int cells; const void *even, *odd; const s16 *by; }. The sums from left to right,
   each 8 pixels that have a mark; their memory is cleared. E0 (grey: E15) the sum, E1 zero */
	.macro	fold s,d                        /* 1 + 1 = 0 */
	am	PAND,E(2),\s,\d
	am	PSUBW,\d,E(3),E(15)
	am	PMINSW,E(15),\d,\d
	.endm
	.macro	next                            /* a pixel's sum */
	amm	PADDW,AI(0),E(0),E(0)
	amm	STORE,AP(0),E(1),0
	.endm
	.macro	linestart
	move.l	4(%sp),%a0
	movem.l	%d2-%d3/%a2-%a4,-(%sp)
	movem.l	4(%a0),%a1-%a3
	move.l	16(%a0),%d1
	move.l	20(%a0),%d2
	move.l	24(%a0),%a4
	move.l	(%a0),%a0
	amm	LOAD,AI(3),0,E(0)
	move.l	%d2,%a3
	amw	0,E(1)
	amw	8191,E(2)
	amw	8192,E(3)
	amw	16,E(4)
	amw	4096,E(5)
	subq.l	#1,%d1
	.endm
/* grey, 8 pixels at a time. how: from the sums a, r, g, b of four pixels in E16-E19, and of four more in E20-E23, to light, 4096 = 1,
   in E17 and E21. two: an instruction for both; a register from E8 on is that of the first, the one 4 further that of the second */
	.macro	two op,a,b,d
	am	\op,\a,\b,\d
	am	\op,\a+4*(\a/16),\b+4*(\b/16),\d+4*(\d/16)
	.endm
	.macro	h_grey
	.endm
	.macro	h_xor
	two	PAND,E(2),E(17),E(17)
	two	PSUBW,E(17),E(3),E(8)
	two	PMINSW,E(8),E(17),E(17)
	.endm
	.macro	h_masked                        /* the larger of r, folded, and g */
	h_xor
	two	PMAXSW,E(18),E(17),E(17)
	.endm
	.macro	h_layers                        /* r, 1 at most, less g; b; and a, folded */
	two	PMINSW,E(5),E(17),E(17)
	two	PAND,E(2),E(16),E(16)
	two	PSUBW,E(18),E(17),E(17)
	two	PSUBW,E(16),E(3),E(8)
	two	PMAXSW,E(1),E(17),E(17)
	two	PMINSW,E(8),E(16),E(16)
	two	PADDW,E(19),E(17),E(17)
	two	PMINSW,E(5),E(17),E(17)
	two	PMAXSW,E(1),E(17),E(17)
	two	PADDW,E(16),E(17),E(17)
	.endm
	.macro	sum from,to
	amm	PADDW,AI(0),\from,\to
	amm	STORE,AP(0),E(1),0
	.endm
	.macro	spread b0,b1,d                  /* two bytes of E17 to two pixels */
	vperm	0x\b0\b0\b0\b0,0x\b1\b1\b1\b1,E(17),E(17),\d
	.endm
	.macro	greys how
	linestart
	am	POR,E(0),E(0),E(15)
1:	tst.b	(%a1)+
	beq	4f
2:	clr.b	-1(%a1)
	sum	E(15),E(8)
	sum	E(8),E(9)
	sum	E(9),E(10)
	sum	E(10),E(11)
	sum	E(11),E(12)
	sum	E(12),E(13)
	sum	E(13),E(14)
	sum	E(14),E(15)
	two	TRANSHI,E(8),0,E(16)
	two	TRANSLO,E(8),0,E(18)
	\how
	two	PMUL88,E(4),E(17),E(17)
	am	PACKUSWB,E(17),E(17),E(21)
	spread	0,1,E(8)
	spread	2,3,E(9)
	spread	4,5,E(10)
	am	PACK3216,E(8),E(8),E(9)
	spread	6,7,E(11)
	am	PACK3216,E(9),E(10),E(11)
	amm	STORE,AP(2),E(8),0
	amm	STORE,AP(2),E(9),0
	dbra	%d1,1b
	bra	9f
4:	vperm	0x0101,0x0101,E(15),E(15),E(16) /* nothing changes: this colour until the next mark */
	vperm	0x2323,0x2323,E(15),E(15),E(17)
	vperm	0x4545,0x4545,E(15),E(15),E(18)
	vperm	0x6767,0x6767,E(15),E(15),E(19)
	\how
	am	PMUL88,E(4),E(17),E(17)
	am	PACKUSWB,E(17),E(17),E(17)
	am	PACK3216,E(8),E(17),E(17)
5:	amm	STORE,AP(2),E(8),0
	lea	64(%a0),%a0
	amm	STORE,AP(2),E(8),0
	tst.b	(%a1)+
	dbne	%d1,5b
	beq.s	9f
	dbra	%d1,2b
9:	movem.l	(%sp)+,%d2-%d3/%a2-%a4
	rts
	.endm

	.balignw 16,0x4e71
am_grey:
	greys	h_grey
	.balignw 16,0x4e71
am_xor:
	greys	h_xor
	.balignw 16,0x4e71
am_masked:
	greys	h_masked
	.balignw 16,0x4e71
am_layers:
	greys	h_layers

/* with the tables, a3 for the even pixels, a4 for the odd ones: 16 bytes for each 1/16 of the sum, to 511: r, g, b */
	.macro	lookup an,to
	am	PMAXSW,E(1),E(0),E(8)
	am	PMINSW,E(2),E(8),E(8)
	am	PMUL88,E(6),E(8),E(8)
	am	PAND,E(7),E(8),0
	vperm	0x0123,0x0123,0,0,1
	move.w	(\an,%d1.w),\to
	or.w	4(\an,%d0.w),\to
	swap	%d0
	or.w	2(\an,%d0.w),\to
	.endm
	.balignw 16,0x4e71
am_curves:
	linestart
	move.l	%d1,%d3
	amw	256,E(6)
	amw	0xfff0,E(7)
1:	tst.b	(%a1)+
	beq	4f
2:	clr.b	-1(%a1)
	.rept	4
	next
	lookup	%a3,%d2
	swap	%d2
	next
	lookup	%a4,%d2
	move.l	%d2,(%a2)+
	.endr
	dbra	%d3,1b
	bra	9f
4:	lookup	%a3,%d2
	swap	%d2
	lookup	%a4,%d2
5:	move.l	%d2,(%a2)+
	move.l	%d2,(%a2)+
	lea	64(%a0),%a0
	move.l	%d2,(%a2)+
	move.l	%d2,(%a2)+
	tst.b	(%a1)+
	dbne	%d3,5b
	beq.s	9f
	dbra	%d3,2b
9:	movem.l	(%sp)+,%d2-%d3/%a2-%a4
	rts

/* tone: a sum times E5, and E6 or E7 (even and odd pixels), 0..255. Four pixels, their sums from \s on: */
	.macro	light4 s                        /* a shows all of them */
	.irp	i,0,1,2,3
	am	PMULH,E(5),E(\s+\i),E(16+\i)
	.endr
	.irp	i,0,1,2,3
	am	PADDW,E(6+(\i&1)),E(16+\i),E(16+\i)
	.endr
	.endm
	.macro	part4 s                         /* each times its own a, folded */
	light4	\s
	am	TRANSHI,E(\s),0,E(20)
	am	PAND,E(2),E(20),E(20)
	am	PSUBW,E(20),E(3),E(21)
	am	PMINSW,E(21),E(20),E(20)
	am	PMUL88,E(4),E(20),E(20)
	.irp	i,0,1,2,3
	am	PMINSW,E(0),E(16+\i),E(16+\i)
	.endr
	vperm	0x0101,0x0101,E(20),E(20),E(21)
	vperm	0x2323,0x2323,E(20),E(20),E(22)
	vperm	0x4545,0x4545,E(20),E(20),E(23)
	vperm	0x6767,0x6767,E(20),E(20),E(20)
	.irp	i,0,1,2,3
	am	PMAXSW,E(1),E(16+\i),E(16+\i)
	.endr
	am	PMUL88,E(21),E(16),E(16)
	am	PMUL88,E(22),E(17),E(17)
	am	PMUL88,E(23),E(18),E(18)
	am	PMUL88,E(20),E(19),E(19)
	.endm
	.macro	to565
	am	PACKUSWB,E(16),E(16),E(17)
	am	PACKUSWB,E(18),E(18),E(19)
	am	PACK3216,E(16),E(16),E(18)
	.endm
	.balignw 16,0x4e71
am_poster:
	linestart
	move.l	4+20(%sp),%a0
	move.l	28(%a0),%a3
	amm	LOAD,AI(4),0,E(7)
	move.l	(%a0),%a0
	am	POR,E(0),E(0),E(15)             /* the sum */
	amm	LOAD,AI(3),0,E(5)
	move.l	%d2,%a3
	amm	LOAD,AI(3),0,E(6)
	amw	255,E(0)
1:	tst.b	(%a1)+
	beq	4f
2:	clr.b	-1(%a1)
	amm	LOAD,AI(0),0,E(8)
	am	PAND,E(2),E(15),E(16)
	.irp	at,8,16,24
	amd	POR,0,\at,E(8),E(8)
	.endr
	am	PSUBW,E(16),E(3),E(17)
	.irp	at,32,40,48,56
	amd	POR,0,\at,E(8),E(8)
	.endr
	am	PMINSW,E(17),E(16),E(16)
	am	PMUL88,E(4),E(16),E(16)
	vperm	0x0189,0x0189,E(8),E(16),0      /* does a change here, and what is it before */
	sum	E(15),E(8)
	sum	E(8),E(9)
	sum	E(9),E(10)
	sum	E(10),E(11)
	sum	E(11),E(12)
	sum	E(12),E(13)
	sum	E(13),E(14)
	sum	E(14),E(15)
	tst.l	%d0
	beq.s	6f
	cmp.l	#256,%d0
	bne	3f
	light4	8
	to565
	amm	STORE,AP(2),E(16),0
	light4	12
	to565
	amm	STORE,AP(2),E(16),0
	dbra	%d1,1b
	bra	9f
6:	amm	STORE,AP(2),E(1),0              /* 8 pixels that a hides all, a third of a poster: only their sum counts */
	amm	STORE,AP(2),E(1),0
	dbra	%d1,1b
	bra	9f
3:	part4	8
	to565
	amm	STORE,AP(2),E(16),0
	part4	12
	to565
	amm	STORE,AP(2),E(16),0
	dbra	%d1,1b
	bra	9f
4:	.irp	i,8,9,10,11
	am	POR,E(15),E(15),E(\i)
	.endr
	part4	8
	to565
5:	amm	STORE,AP(2),E(16),0
	lea	64(%a0),%a0
	amm	STORE,AP(2),E(16),0
	tst.b	(%a1)+
	dbne	%d1,5b
	beq.s	9f
	dbra	%d1,2b
9:	movem.l	(%sp)+,%d2-%d3/%a2-%a4
	rts

	/* (u8 *p, const u8 *m, u32 *out, int cells) */
	.balignw 16,0x4e71
am_light:
	move.l	%a2,-(%sp)
	movem.l	8(%sp),%a0-%a2
	move.l	20(%sp),%d0
	moveq	#-1,%d1
	amw	-1,E(0)
	subq.l	#1,%d0
1:	tst.b	(%a1)+
	beq.s	2f
	amm	LOAD,AI(0),0,E(17)
	spread	0,1,E(8)
	spread	2,3,E(9)
	spread	4,5,E(10)
	am	PACK3216,E(8),E(8),E(9)
	spread	6,7,E(11)
	am	PACK3216,E(9),E(10),E(11)
	amm	STORE,AP(0),E(0),0
	amm	STORE,AP(2),E(8),0
	amm	STORE,AP(2),E(9),0
	dbra	%d0,1b
	move.l	(%sp)+,%a2
	rts
2:	addq.l	#8,%a0
	move.l	%d1,(%a2)+
	move.l	%d1,(%a2)+
	move.l	%d1,(%a2)+
	move.l	%d1,(%a2)+
	dbra	%d0,1b
	move.l	(%sp)+,%a2
	rts
