/* bench: whole pictures of the show on the AP68080's RTL bench (tb_ap68080.sv, its memory 8 MB); see bench.sh.
   For each time in TIMES a stamp before and after; with CHECK the AMMX loops against those in C; -1 is the start card, -2 the end card.
   IRQ=1: with random interrupts, in user mode. */
#ifndef HIRES
#define HIRES 0
#endif
#include "draw.h"
#include "show.h"
#include "copy.h"
#ifndef TIMES
#define TIMES 13
#endif
#include "bench_start.h"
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
#ifndef CHECK_W    /* 640 for the ribbons, 135 to 157 s: they enlarge a picture 320 wide */
#define CHECK_W 160
#endif
static u32 kept[2][64][CHECK_W / 2], differ;
static void row(int y, const u32 *s) { int n; for (n = 0; n < W / 2; n++) kept[ammx][y][n] = s[n]; }
__attribute__((used, externally_visible)) int main(void)
{
	unsigned i, n;
	if (!show_init(big, 0)) return 1;
	draw_size(CHECK_W, 64);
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
#ifndef NOAMMX
	ammx = 1;
#endif
	for (i = 0; i < W * H / 8; i++) was[i] = MIXED;
	for (i = 0; i < sizeof when_ / sizeof *when_; i++) { stamp(); if (when_[i] < 0) show_card(when_[i] < -1, 1, row); else show_frame(when_[i], row); stamp(); }
	return draw_lost ? 2 : 0;
}
#endif
