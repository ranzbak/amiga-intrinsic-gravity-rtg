/* bench: whole pictures of the show on the AP68080's RTL bench (tb_ap68080.sv, its memory 8 MB); see bench.sh.
   For each time in TIMES a stamp before and after; with CHECK the AMMX loops against those in C; -1 is the start card, -2 the end card. */
#ifndef HIRES
#define HIRES 0
#endif
#include "draw.h"
#include "show.h"
#include "copy.h"
#ifndef TIMES
#define TIMES 13
#endif
void stamp(void);
__asm__(
".section .vectors,\"ax\"\n"
" .long 0x7F0000\n .long start\n .rept 254\n .long unexp\n .endr\n"
"start: move.l #0x80008000,%d0\n movec %d0,%cacr\n move.l #0x0000C020,%d0\n movec %d0,%dtt0\n"   /* 0-16 MB copyback */
" move.l #0x0100C040,%d0\n movec %d0,%dtt1\n"           /* $01000000: the same memory, not cached: the card and the bench's registers */
" jsr main\n tst.l %d0\n bne.s fail\n move.w #0x600D,0x0100F102\n1: bra.s 1b\n"
"fail: move.w %d0,0x0100F100\n move.w #0xBAD0,0x0100F102\n2: bra.s 2b\n"
"unexp: moveq #99,%d0\n bra.s fail\n"
" .globl stamp\nstamp: nop\n move.w #1,0x0100F108\n nop\n rts\n"
".text\n");
void *memset(void *d, int v, unsigned long n) { u8 *p = d; while (n--) { *p++ = v; __asm__ volatile(""); } return d; }
void *memcpy(void *d, const void *s, unsigned long n) { u8 *p = d; const u8 *q = s; while (n--) { *p++ = *q++; __asm__ volatile(""); } return d; }
static u32 *heap = (u32 *)0x200000;
static void *big(unsigned long n)
{
	u32 *p = heap, *e = p + ((n + 15) >> 4) * 4, *q;
	(void)q;                                /* the bench's memory is zero */
	heap = e;
	return p;
}
static const float when_[] = { TIMES };
#ifdef CHECK    /* a small picture of each time, by the loops in C and in AMMX: how many pairs of pixels differ */
static u32 kept[2][64][80], differ;
static void row(int y, const u32 *s) { int n; for (n = 0; n < W / 2; n++) kept[ammx][y][n] = s[n]; }
__attribute__((used, externally_visible)) int main(void)
{
	unsigned i, n;
	if (!show_init(big, 0)) return 1;
	W = 160; H = 64;
	for (i = 0; i < sizeof when_ / sizeof *when_; i++) {
		for (ammx = 0; ammx < 2; ammx++) if (when_[i] < 0) show_card(when_[i] < -1, .7f, row); else show_frame(when_[i], row);
		for (n = 0; n < sizeof kept[0] / 4; n++) if (kept[0][0][n] != kept[1][0][n]) if (!differ++) {       /* the first: where, the C one, the AMMX one */
			volatile u32 *const log = (u32 *)0x0100F104;
			*log = n; *log = kept[0][0][n]; *log = kept[1][0][n];
		}
		*(volatile u32 *)0x0100F104 = 0xc0000000 | differ;
	}
	return differ ? 3 : 0;
}
#else
static u32 was[MAXH * MAXW / 8];
static __attribute__((noinline)) void row(int y, const u32 *s)
{
#ifndef NOCOPY
	to_card((u32 *)(0x01600000 + y * W * 2), s, was + y * (W / 8), W / 8);
#endif
}
__attribute__((used, externally_visible)) int main(void)
{
	unsigned i;
	if (!show_init(big, HIRES + 0)) return 1;
#ifdef SMALL                                    /* a quarter of the picture's points, the same shapes: for PROFILE */
	draw_size(320, 176);
#endif
	ammx = 1;
	for (i = 0; i < W * H / 8; i++) was[i] = MIXED;
	for (i = 0; i < sizeof when_ / sizeof *when_; i++) { stamp(); show_frame(when_[i], row); stamp(); }
	return draw_lost ? 2 : 0;
}
#endif
