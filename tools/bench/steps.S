/* each kind of AMMX instruction of src/ammx.S by itself; for steps.c */
#include "../../src/ammx.S"
	.macro step name
	.globl \name
	.balignw 16,0x4e71
\name:	move.l 4(%sp),%a0                       /* 16 quads in, 16 quads out behind them */
	move.l %d2,-(%sp)
	.set i,8
	.rept 16
	amm LOAD,AP(0),0,i
	.set i,i+1
	.endr
	.endm
	.macro done
	.set i,8
	.rept 16
	amm STORE,AP(0),i,0
	.set i,i+1
	.endr
	move.l (%sp)+,%d2
	rts
	.endm
	step s_loadstore
	done
	step s_imm
	amw 8191,E(2)
	amw 16,E(4)
	done
	step s_arith
	am PADDW,E(0),E(1),E(8)
	am PSUBW,E(1),E(2),E(9)
	am PAND,E(2),E(3),E(10)
	am PMINSW,E(3),E(4),E(11)
	am PMAXSW,E(4),E(5),E(12)
	am POR,E(5),E(6),E(13)
	done
	step s_mul
	am PMUL88,E(0),E(1),E(8)
	am PMUL88,E(8),E(1),E(9)
	am PMUL88,E(3),E(4),E(10)
	done
	step s_trans
	am TRANSHI,E(0),0,E(8)
	am TRANSLO,E(0),0,E(10)
	am TRANSHI,E(4),0,E(12)
	am TRANSLO,E(4),0,E(14)
	done
	step s_vperm
	vperm 0x0123,0x4567,E(0),E(1),E(8)
	vperm 0x0000,0x1111,E(2),E(2),E(9)
	vperm 0x89ab,0xcdef,E(3),E(4),E(10)
	vperm 0x6666,0x7777,E(8),E(8),E(11)
	done
	step s_packus
	am PACKUSWB,E(8),E(0),E(1)
	am PACKUSWB,E(9),E(2),E(3)
	done
	step s_pack
	am PACK3216,E(8),E(0),E(1)
	am PACK3216,E(9),E(2),E(3)
	done
	step s_splat
	move.l #0x12345678,%d0
	splat 0,E(8)
	move.l #0x9abc,%d1
	splat 1,E(9)
	addq.l #1,%d0
	splat 0,E(10)
	done
	step s_todata                           /* to D0 and D1, and used there */
	am PAND,E(2),E(3),0
	vperm 0x0123,0x0123,0,0,1
	add.l %d1,%d0
	splat 0,E(8)
	done
	step s_sum                              /* read and clear */
	move.l 8(%sp),%a0
	amw 0,E(1)
	.rept 8
	next
	.endr
	lea 64(%a0),%a0
	done
