/* steps: each AMMX instruction and each loop of src/ammx.S by itself, many times over; its number and name go out before it starts,
   a checksum after it, over the serial line (RawPutChar) and in the shell. Where an Amiga stands still, the last line tells the step.
       Steps [first step]
   With BENCH: on the simulated core (bench.sh), the checksums to its log: what they should be. */
#include "draw.h"
#include "ammx.h"
typedef void Step(u32 *);
Step s_loadstore, s_imm, s_arith, s_mul, s_trans, s_vperm, s_packus, s_pack, s_splat, s_todata, s_sum;
static u32 room[4096 + 8];
static u8 marks[2 * 164 + 16] __attribute__((aligned(4)));
static u16 table[1024][2][4] __attribute__((aligned(8)));
static u32 seed;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
#ifndef TURNS
#define TURNS 40
#endif
static const struct { const char *name; Step *f; Line *line; int kind; } steps[] = {
	{ "load, store", s_loadstore, 0, 0 }, { "load #", s_imm, 0, 0 }, { "add, sub, and, or, min, max", s_arith, 0, 0 }, { "pmul88", s_mul, 0, 0 },
	{ "transhi, translo", s_trans, 0, 0 }, { "vperm", s_vperm, 0, 0 }, { "packuswb", s_packus, 0, 0 }, { "pack3216", s_pack, 0, 0 },
	{ "splat from D", s_splat, 0, 0 }, { "to D", s_todata, 0, 0 }, { "sum and clear", s_sum, 0, 0 },
	{ "am_grey, no marks", 0, am_grey, 1 }, { "am_grey", 0, am_grey, 2 }, { "am_xor", 0, am_xor, 2 }, { "am_masked", 0, am_masked, 2 },
	{ "am_layers", 0, am_layers, 2 }, { "am_curves", 0, am_curves, 2 }, { "am_poster", 0, am_poster, 2 },
	{ "am_sides, one pixel", 0, 0, 3 }, { "am_sides, two pixels", 0, 0, 4 }, { "am_sides, many", 0, 0, 5 }, { "am_edge, steep", 0, 0, 6 }, { "am_edge, flat", 0, 0, 7 },
	{ "am_dot", 0, 0, 8 }, { "am_tri", 0, 0, 9 } };
static u32 one(int n)           /* a step; its checksum */
{
	u32 *const p = (u32 *)((u32)room + 15 & ~15), sum = 0;
	Px c = { { 256, -256, 100, -37 } }, bg = { { 0, 4096, 0, 0 } };
	int t, i;
	seed = 12345;
	for (i = 0; i < 1024 * 2 * 4; i++) table[0][0][i] = i * 77;
	for (t = 0; t < TURNS; t++) {
		const int kind = steps[n].kind;
		if (!kind) {
			for (i = 0; i < 32; i++) p[i] = rnd();
			steps[n].f(p);
			for (i = 0; i < 80; i++) sum = (sum << 1 | sum >> 31) + p[i];
		} else {
			Px *const q = (Px *)p; u32 *const out = p + 2 * 2 * 330;
			for (i = 0; i < 2 * 330; i++) q[i].l[0] = q[i].l[1] = 0;
			for (i = 0; i < 2 * 164; i++) marks[i] = 0;
			if (kind == 2) for (i = 0; i < 320; i += rnd() & 63) { marks[i >> 3] = 255; q[i].c[rnd() & 3] = (s16)rnd() >> 3; }
			if (kind <= 2) { const struct am_line a = { q, marks, out, &bg, 40, table[0][0], table[0][1], (s16 *)table[1][0] }; steps[n].line(&a); }
			else {
				const int x = 4096 * 8 + (rnd() & 0x7ffff), h = 1 + (rnd() & 15);
				if (kind == 3) { const Side s = { h, x & ~4095, (x & ~4095) + (rnd() & 4095), q, marks, &c }; am_sides(&s, 1); }
				else if (kind == 4) { const Side s = { h, x, (x | 4095) + 1 + (rnd() & 4095), q, marks, &c }; am_sides(&s, 1); }
				else if (kind == 5) { const Side s = { h, x, x + 9000 + (rnd() & 0x3ffff), q, marks, &c }; am_sides(&s, 1); }
				else if (kind >= 8) {   /* off white, 1 to 5 cells wide */
					const s16 a = rnd() & 511, b = rnd() & 511;
					const struct am_dot d = { -(8 * a), -(4 * b), 300 + a, 256 + 2 * b, 1 + (b >> 1) };
					const struct am_tri i3 = { { 4 * a - 500, 4 * b - 500, 700 }, { a - 256, b - 256, a - b }, { b - 256, 256 - a, 99 }, 256, 1 + (a >> 1) };
					u8 *const to = (u8 *)p + (rnd() & 7);
					for (i = 0; i < 2 * 330; i++) p[i] = -1;
					if (kind == 8) am_dot(&d, to, h, 1 + t % 5, 64); else am_tri(&i3, to, h, 1 + t % 5, 64);
				}
				else { Rec e = { x, kind == 6 ? 1 + (rnd() & 1023) : 5000 + (rnd() & 0xffff), 0, 32, 0, 0 }; am_edge(&e, q, marks, &c, 32, 328 * 8); }
			}
			for (i = 0; i < 2 * 2 * 330 + 160; i++) sum = (sum << 1 | sum >> 31) + p[i];
			for (i = 0; i < 2 * 164; i++) sum = (sum << 1 | sum >> 31) + marks[i];
		}
	}
	return sum;
}
enum { STEPS = sizeof steps / sizeof *steps };
#ifdef BENCH
#include "bench_start.h"
__attribute__((used, externally_visible)) int main(void)
{
	int n;
	stamp();
	for (n = 0; n < STEPS; n++) { *(volatile u32 *)0x0100F104 = one(n); }
	return 0;
}
#else
#include <exec/exec.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
struct ExecBase *SysBase;
struct DosLibrary *DOSBase;
static const u32 expected[STEPS] = {
#include "steps_expected.h"
};
static void raw(const char *s)
{
	register struct ExecBase *a6 __asm("a6") = SysBase;
	PutStr((STRPTR)s); Flush(Output());
	for (; *s; s++) { register ULONG d0 __asm("d0") = (UBYTE)*s; __asm__ volatile("jsr -516(%%a6)" : "+d"(d0) : "a"(a6) : "d1", "a0", "a1", "cc", "memory"); }
}
static void hex(u32 v, int digits) { char b[10]; int i; for (i = 0; i < digits; i++) b[i] = "0123456789abcdef"[v >> 4 * (digits - 1 - i) & 15]; b[digits] = 0; raw(b); }
static int go(void)
{
	LONG arg[1] = { 0 };
	struct RDArgs *ra;
	int n;
	if (!(DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 39))) return 20;
	if ((ra = ReadArgs((STRPTR)"FROM/N", arg, NULL))) {
		for (n = arg[0] ? *(LONG *)arg[0] : 0; n < STEPS; n++) {
			const u32 want = expected[n];
			u32 sum = 0; int i;
			raw("step "); hex(n / 10 * 16 + n % 10, 2); raw(" "); raw(steps[n].name); raw(" ... "); Delay(5);
			for (i = 0; i < 100 && (sum = one(n)) == want; i++);
			hex(sum, 8); raw(sum == want ? " ok\n" : " WRONG\n");
		}
		raw("all steps done\n");
		FreeArgs(ra);
	}
	CloseLibrary((struct Library *)DOSBase);
	return 0;
}
__attribute__((used, section(".text.unlikely"))) int _start(void) { SysBase = *(struct ExecBase *volatile *)4; return go(); }
#endif
