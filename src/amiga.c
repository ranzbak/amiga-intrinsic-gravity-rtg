/* Intrinsic Gravity on the Amiga: a Picasso96 screen of 16 bits with the OS alive, the music from a CIA timer, and the way out.
   From amiga-ink and mesh-amiga. */
#pragma pack(push, 2)                           /* -malign-int is for our own: the system's structures have longs at any even address */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <intuition/intuition.h>
#include <devices/timer.h>
#include <hardware/custom.h>
#include <hardware/cia.h>
#include <hardware/dmabits.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cia.h>
#include <proto/timer.h>
#pragma pack(pop)
#include "draw.h"
#include "show.h"
#include "copy.h"
#include "player.h"
#include "has_ammx.h"

#define custom ((volatile struct Custom *)0xdff000)
#define ciab   ((volatile struct CIA *)0xbfd000)

struct ExecBase *SysBase;
struct DosLibrary *DOSBase;
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Device *TimerBase;
static struct Library *P96Base;

__attribute__((used)) static const char ver[] = "$VER: Intrinsic 1.0 (27.12.2026) Intrinsic Gravity by Still: pixtur, hoffman. Amiga port by Kloot";
static const char credits[] =
	"Intrinsic Gravity, a PC demo by Still (2014)\n"
	"design and programming: pixtur, soundtrack: hoffman; licence: CC-BY 2.5\n"
	"Amiga port by Kloot (2026), not made or endorsed by the original authors\n";

__asm__(".section .rodata\n.balign 4\nmodule: .incbin \"music/intrinsic.mod\"\nmodule_end: .balign 4\n.text");
extern const u8 module[], module_end[];

void *memset(void *d, int v, unsigned long n) { u8 *p = d; while (n--) { *p++ = v; __asm__ volatile(""); } return d; }
void *memcpy(void *d, const void *s, unsigned long n) { u8 *p = d; const u8 *q = s; while (n--) { *p++ = *q++; __asm__ volatile(""); } return d; }

/* ----------------------------------------------- the three Picasso96 calls */
struct RenderInfo { UBYTE *Memory; WORD BytesPerRow, pad; ULONG RGBFormat; };
#define TAG_P96(n) (TAG_USER + 96 + (n))
static ULONG p96BestModeIDTagList(struct TagItem *t)
{
	register ULONG d0 __asm("d0"); register void *a0 __asm("a0") = t; register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x3c(%%a6)" : "=r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory");
	return d0;
}
static LONG p96LockBitMap(struct BitMap *b, struct RenderInfo *r)
{
	register LONG d0 __asm("d0") = sizeof *r; register void *a0 __asm("a0") = b; register void *a1 __asm("a1") = r;
	register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x30(%%a6)" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory");
	return d0;
}
static void p96UnlockBitMap(struct BitMap *b, LONG lock)
{
	register LONG d0 __asm("d0") = lock; register void *a0 __asm("a0") = b; register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x36(%%a6)" : "+r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory");
}

/* ----------------------------------------------------------------- the clock */
static struct timerequest treq;
static ULONG efreq;                             /* E clock ticks a second: the CIA timers count the same clock, so the picture stays with the music */
static ULONG eclock(void) { struct EClockVal v; efreq = ReadEClock(&v); return v.ev_lo; }

/* ----------------------------------------------------------------- the music */
/* One CIA-B timer runs a cycle of three periods, a tick of the module long: tick and
   DMA off, DMA on, then the loop pointers. The CIA takes a new latch value at
   the next underflow, so each interrupt sets the period after the next. */
#define SHORTP  500                             /* 0.7 ms: a word at the lowest note */
static struct Library *ciares;
static struct Interrupt ciaint;
static int timer = -1;                          /* 0 A, 1 B */
static UWORD period;
static u8 *chipmod;
static volatile int playing;                    /* 0: the timer runs, the module waits */

static void latch(unsigned v)
{
	if (timer) { ciab->ciatblo = v; ciab->ciatbhi = v >> 8; }
	else       { ciab->ciatalo = v; ciab->ciatahi = v >> 8; }
}

static void irq(void)
{
	static int phase;
	static UWORD on;
	int i;

	switch (phase) {
	case 0:
		if (playing) mod_tick();
		for (on = i = 0; i < 4; i++) if (mod_ch[i].trig) on |= 1 << i;
		custom->dmacon = on;
		for (i = 0; i < 4; i++) {
			Chan *c = mod_ch + i;
			if (c->trig) { custom->aud[i].ac_ptr = (UWORD *)c->ptr; custom->aud[i].ac_len = c->len; }
			if (c->per) custom->aud[i].ac_per = c->per;
			custom->aud[i].ac_vol = c->vol;
		}
		latch(SHORTP);
		break;
	case 1:
		custom->dmacon = DMAF_SETCLR | on;
		latch(period - 2 * SHORTP);
		break;
	case 2:
		for (i = 0; i < 4; i++) if (on >> i & 1) {
			custom->aud[i].ac_ptr = (UWORD *)mod_ch[i].lptr;
			custom->aud[i].ac_len = mod_ch[i].llen ? mod_ch[i].llen : 1;
		}
		latch(SHORTP);
	}
	if (++phase == 3) phase = 0;
}

static int music_start(void)
{
	int t;
	ciaint.is_Node.ln_Type = NT_INTERRUPT;
	ciaint.is_Node.ln_Name = "Intrinsic music";
	ciaint.is_Code = (void (*)())irq;
	period = (efreq * 5 / 2 + MOD_TEMPO / 2) / MOD_TEMPO;
	if (!(ciares = OpenResource((STRPTR)"ciab.resource"))) return 0;
	Disable();
	for (t = 0; t < 2 && timer < 0; t++)
		if (!AddICRVector(ciares, t ? CIAICRB_TB : CIAICRB_TA, &ciaint)) timer = t;
	if (timer >= 0) {
		custom->dmacon = DMAF_AUDIO;
		custom->adkcon = 0xff;                  /* no modulation between channels */
		if (timer) ciab->ciacrb = ciab->ciacrb & 0x80;
		else ciab->ciacra = ciab->ciacra & 0xc0;
		latch(SHORTP);
		if (timer) ciab->ciacrb |= CIACRBF_LOAD | CIACRBF_START;
		else ciab->ciacra |= CIACRAF_LOAD | CIACRAF_START;
	}
	Enable();
	return timer >= 0;
}

static void music_stop(void)
{
	int i;
	if (timer < 0) return;
	Disable();
	if (timer) ciab->ciacrb &= ~CIACRBF_START; else ciab->ciacra &= ~CIACRAF_START;
	RemICRVector(ciares, timer ? CIAICRB_TB : CIAICRB_TA, &ciaint);
	custom->dmacon = DMAF_AUDIO;
	for (i = 0; i < 4; i++) custom->aud[i].ac_vol = 0;
	timer = -1;
	Enable();
}

/* ---------------------------------------------------------------- the screen */
static struct Screen *scr;
static struct Window *win;
static struct ScreenBuffer *sb[3];
static UWORD *blank;
static void *mem[16];
static int mems;

static void *big(unsigned long n)
{
	void *p = mems < 16 ? AllocVec(n + 15, MEMF_ANY | MEMF_CLEAR) : 0;
	if (!p) return 0;
	mem[mems++] = p;
	return (void *)(((ULONG)p + 15) & ~15UL);
}

/* F1: the pictures a second in the top right corner, over the last second: "12.3" in digits of 3 x 5 on black, a dot of them
   4 pixels wide, or 8 with HIRES */
static int fps_on;
static u32 fps_bits[7];                         /* 16 dots a line; the first and the last line stay empty */
static void fps_set(int n)                      /* in tenths */
{
	static const UWORD digit[10] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717 };
	int k;
	if (n > 999) n = 999;
	for (k = 0; k < 5; k++) {
		u32 b = 0;
		if (n >= 100) b |= (u32)(digit[n / 100] >> (12 - 3 * k) & 7) << 12;
		b |= (u32)(digit[n / 10 % 10] >> (12 - 3 * k) & 7) << 8;
		if (k == 4) b |= 1 << 6;                /* the point */
		b |= (u32)(digit[n % 10] >> (12 - 3 * k) & 7) << 2;
		fps_bits[k + 1] = b;
	}
}

static UBYTE *to; static long tobpr; static int pc;
static u8 *was[3], *to_was;                     /* copy.h: what each screen shows */
static int timed; static ULONG copying;         /* STATS: E clock ticks spent on the way to the screen */
static void row_rtg(int y, const u32 *s)        /* a line to the card; pc: its 16 bit pixels are little endian */
{
	ULONG *d = (ULONG *)(to + y * tobpr);
	const int wide = W / 320, line = y / (2 * wide) - 1;    /* longs a dot; the counter's line */
	const int timing = timed && !(y & 7);           /* one line of 8: reading the clock takes a while itself */
	const ULONG t0 = timing ? eclock() : 0;
	int n, i;
	if (pc) for (n = W / 2; n; n--) { ULONG v = *s++; __asm__("rol%.w #8,%0\n swap %0\n rol%.w #8,%0\n swap %0" : "+d"(v)); *d++ = v; }
	else to_card((u32 *)d, s, to_was + y * (W / 8), W / 8);
	if (fps_on && (unsigned)line < 7) {
		d = (ULONG *)(to + y * tobpr) + W / 2 - 17 * wide;
		for (n = 15; n >= 0; n--) for (i = 0; i < wide; i++) *d++ = fps_bits[line] >> n & 1 ? ~0UL : 0;
		for (i = W / 8 - 5 * wide; i < W / 8; i++) to_was[y * (W / 8) + i] = 0;
	}
	if (timing) copying += 8 * (eclock() - t0);
}

static const struct { float from; const char *name; } scenes[] = { SHOW_SCENES };
enum { SCENES = sizeof scenes / sizeof *scenes };

/* not inlined: it saves FPU registers before its first line, so go() looks for the FPU */
static __attribute__((noinline)) const char *run(int hires, int stats, long from, long secs, int noammx)
{
	struct TagItem mt[] = {
		{ TAG_P96(3), hires ? 1280 : 640 }, { TAG_P96(4), hires ? 720 : 480 }, { TAG_P96(5), 16 },     /* width, height, depth */
		{ TAG_P96(1), 1UL << 10 | 1UL << 4 }, { TAG_DONE, 0 } };        /* RGBFB_R5G6B5, or its PC order */
	static struct RastPort rp;
	static ULONG took[SCENES], count[SCENES];
	const ULONG smp = module_end - module;
	ULONG id, t0, t1, begin = 0, ft = 0, drawing = 0, showing = 0, all = 0;
	long drawn = 0, fn = 0, i;
	int b = 0, quit = 0, start = secs != 0 || from != 0, card = 1, scene = 0, high;
	float t = 0;

	ammx = !noammx && has_ammx();
	if (!(P96Base = OpenLibrary((STRPTR)"Picasso96API.library", 2)) || (id = p96BestModeIDTagList(mt)) == (ULONG)INVALID_ID)
		return hires ? "HIRES needs Picasso96 with a 1280x720 mode of 16 bits." : "Intrinsic needs Picasso96 with a 640x480 mode of 16 bits.";
	if (OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, &treq.tr_node, 0)) return "No timer.";
	TimerBase = treq.tr_node.io_Device;
	eclock();
	if (!(chipmod = AllocMem(smp, MEMF_CHIP))) return "Not enough chip RAM for the music: it takes 1.2 MB in one piece.";
	CopyMem((APTR)module, chipmod, smp);
	if (!mod_init(chipmod, smp)) return "Bad module.";
	if (!show_init(big, hires)) return "Not enough memory.";
	for (b = 0; b < 3; b++) {
		if (!(was[b] = big(W * H / 8))) return "Not enough memory.";
	}
	b = 0;
	blank = AllocVec(12, MEMF_CHIP | MEMF_CLEAR);

	high = hires ? 720 : 480;
	scr = OpenScreenTags(NULL, SA_DisplayID, id, SA_Width, W, SA_Height, high, SA_Depth, 16, SA_Type, CUSTOMSCREEN,
			     SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Draggable, FALSE, SA_Title, (ULONG)"Intrinsic Gravity", TAG_DONE);
	if (!scr) return "Cannot open the screen.";
	win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)scr, WA_Left, 0, WA_Top, 0, WA_Width, W, WA_Height, high,
			     WA_Borderless, TRUE, WA_Backdrop, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_NoCareRefresh, TRUE,
			     WA_SimpleRefresh, TRUE, WA_IDCMP, IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS, TAG_DONE);
	if (!win) return "Cannot open the window.";
	if (blank) SetPointer(win, blank, 1, 16, 0, 0);
	sb[0] = AllocScreenBuffer(scr, NULL, SB_SCREEN_BITMAP);
	sb[1] = AllocScreenBuffer(scr, NULL, 0);
	sb[2] = AllocScreenBuffer(scr, NULL, 0);
	if (!sb[0] || !sb[1] || !sb[2]) return "Not enough memory on the graphics card for three screens.";
	{
		struct RenderInfo ri;
		LONG lock = p96LockBitMap(sb[0]->sb_BitMap, &ri);
		if (lock) p96UnlockBitMap(sb[0]->sb_BitMap, lock);
		if (!lock || (ri.RGBFormat != 10 && ri.RGBFormat != 4)) return "The screen is not RGB565.";
		pc = ri.RGBFormat == 4;
	}
	InitRastPort(&rp);                      /* black round the picture */
	for (i = 0; i < 3; i++) {
		struct RenderInfo ri;
		LONG lock;
		int y, x;
		if (!(lock = p96LockBitMap(sb[i]->sb_BitMap, &ri))) continue;
		for (y = 0; y < high; y++) for (x = 0; x < W / 2; x++) ((ULONG *)(ri.Memory + y * (long)ri.BytesPerRow))[x] = 0;
		p96UnlockBitMap(sb[i]->sb_BitMap, lock);
	}
	SetTaskPri(FindTask(NULL), 5);
	if (!music_start()) return "Both CIA-B timers are in use.";
	timed = stats;

	while (!quit) {
		struct IntuiMessage *m;
		struct RenderInfo ri;
		LONG lock;
		if (card == 2 && !start) {              /* the start card stands: nothing to do but wait */
			if (Wait(1UL << win->UserPort->mp_SigBit | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) break;
		}
		if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) break;
		while ((m = (struct IntuiMessage *)GetMsg(win->UserPort))) {
			if (m->Class == IDCMP_RAWKEY) {
				if (m->Code == 0x59 || m->Code == 0x45) quit = 1;       /* F10, Esc */
				else if (m->Code == 0x50) { if (!(m->Qualifier & IEQUALIFIER_REPEAT)) fps_on ^= 1; }
				else if (m->Code < 0x60) start = 1;
			}
			if (m->Class == IDCMP_MOUSEBUTTONS && !(m->Code & IECODE_UP_PREFIX)) start = 1;
			ReplyMsg((struct Message *)m);
		}
		if (quit) break;
		t0 = eclock();
		if (start && !playing && card) {
			for (i = from * MOD_TEMPO * 2 / 5; i > 0; i--) mod_tick();
			for (i = 0; i < 4; i++) mod_ch[i].trig = 0;
			playing = 1; ft = t0; begin = t0 - from * efreq; card = 0;
		}
		if (playing) {
			t = (float)(t0 - begin) / efreq;
			if (t > SHOW_LEN + 3 || (secs && t >= from + secs)) break;
			if (t0 - ft >= efreq) { fps_set((drawn - fn) * 10. * efreq / (t0 - ft) + .5); ft = t0; fn = drawn; }
		}
		b = b == 2 ? 0 : b + 1;
		if (!(lock = p96LockBitMap(sb[b]->sb_BitMap, &ri))) { WaitTOF(); continue; }
		to = ri.Memory + (high - H) / 2 * (long)ri.BytesPerRow; tobpr = ri.BytesPerRow; to_was = was[b];
		if (!playing) show_card(0, 1, row_rtg);
		else if (t < SHOW_END) show_frame(t, row_rtg);
		else show_card(1, minf(1, minf(t - SHOW_END, SHOW_LEN + 3 - t)), row_rtg);
		t1 = eclock(); drawing += t1 - t0;
		p96UnlockBitMap(sb[b]->sb_BitMap, lock);
		while (!ChangeScreenBuffer(scr, sb[b])) WaitTOF();
		t1 = eclock() - t1;
		if (!playing) { if (card == 1) show_ahead(); card = 2; drawing = copying = 0; continue; }
		showing += t1; t1 = eclock() - t0; all += t1; drawn++;
		while (scene + 1 < SCENES && t >= scenes[scene + 1].from) scene++;
		took[scene] += t1; count[scene]++;
	}
	music_stop();
	if (stats && drawn) {
		LONG a[5];
		#define TENTHS(at, n) (a[at] = (n), a[at + 1] = a[at] % 10, a[at] /= 10)
		for (i = 0; i < SCENES; i++) if (count[i]) {
			a[0] = scenes[i].from; a[1] = a[0] % 60; a[0] /= 60; a[2] = (LONG)scenes[i].name;
			TENTHS(3, (LONG)(10. * efreq * count[i] / took[i] + .5));
			VPrintf((STRPTR)"%ld:%02ld  %-22s %3ld.%ld pictures a second\n", a);
		}
		a[0] = W; a[1] = H; a[2] = (LONG)(ammx ? "AMMX" : "without AMMX"); TENTHS(3, (LONG)(10. * efreq * drawn / all + .5));
		VPrintf((STRPTR)"%ldx%ld, %s: %ld.%ld pictures a second\n", a);
		TENTHS(0, (LONG)(1e4 * (drawing - copying) / efreq / drawn));
		VPrintf((STRPTR)"  drawing       %4ld.%ld ms a picture\n", a);
		TENTHS(0, (LONG)(1e4 * copying / efreq / drawn));
		VPrintf((STRPTR)"  to the screen %4ld.%ld ms\n", a);
		TENTHS(0, (LONG)(1e4 * showing / efreq / drawn));
		VPrintf((STRPTR)"  page flip     %4ld.%ld ms\n", a);
	}
	return 0;
}

static void cleanup(void)
{
	int i;
	music_stop();                                   /* a no-op unless it runs */
	if (scr && sb[0]) while (!ChangeScreenBuffer(scr, sb[0])) WaitTOF();
	WaitTOF(); WaitTOF();                           /* the other buffers are off the screen */
	for (i = 2; i >= 0; i--) if (sb[i]) FreeScreenBuffer(scr, sb[i]);
	if (win) CloseWindow(win);
	if (scr) CloseScreen(scr);
	if (chipmod) FreeMem(chipmod, module_end - module);
	if (blank) FreeVec(blank);
	while (mems) FreeVec(mem[--mems]);
	if (P96Base) CloseLibrary(P96Base);
	if (TimerBase) CloseDevice(&treq.tr_node);
}

int go(void)
{
	struct Process *pr;
	struct Message *wb = 0;
	struct RDArgs *ra = 0;
	LONG arg[5] = { 0 };
	const char *err = 0;
	int rc = 20;

	pr = (struct Process *)FindTask(NULL);
	if (!pr->pr_CLI) { WaitPort(&pr->pr_MsgPort); wb = GetMsg(&pr->pr_MsgPort); }
	DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 39);
	IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 39);
	GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 39);
	if (DOSBase && IntuitionBase && GfxBase) {
		if (!wb && !(ra = ReadArgs((STRPTR)"HIRES/S,STATS/S,FROM/N,TIME/N,NOAMMX/S", arg, NULL))) PrintFault(IoErr(), (STRPTR)"Intrinsic");
		else {
			const BYTE pri = pr->pr_Task.tc_Node.ln_Pri;
			const long from = arg[2] ? *(LONG *)arg[2] : 0, secs = arg[3] ? *(LONG *)arg[3] : 0;
			if (!wb) PutStr((STRPTR)credits);
			err = from < 0 || from >= SHOW_LEN || secs < 0 ? "FROM goes from 0 to 214 seconds, TIME from 1." :
			      /* bit 7: AFF_68060. FPU40: on a 68060 its library sets it, and switches the FPU on */
			      !(SysBase->AttnFlags & (AFF_68040 | 1 << 7)) || !(SysBase->AttnFlags & AFF_FPU40) ?
			      "Intrinsic needs a 68080, or a 68040 or 68060 with an FPU and its library." : run(arg[0], arg[1] && !wb, from, secs, arg[4]);
			cleanup();
			SetTaskPri((struct Task *)pr, pri);
			rc = err ? 10 : 0;
			if (err && !wb) { PutStr((STRPTR)err); PutStr((STRPTR)"\n"); }
			if (err && wb) {
				struct EasyStruct es = { sizeof es, 0, (STRPTR)"Intrinsic", (STRPTR)err, (STRPTR)"OK" };
				EasyRequestArgs(NULL, &es, NULL, NULL);
			}
		}
		if (ra) FreeArgs(ra);
	}
	if (GfxBase) CloseLibrary((struct Library *)GfxBase);
	if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
	if (DOSBase) CloseLibrary((struct Library *)DOSBase);
	if (wb) { Forbid(); ReplyMsg(wb); }
	return rc;
}

/* a shell gives 4 KB of stack: too little for the scenes, and for Picasso96 under them */
#define STACK 32768
int on_stack(struct StackSwapStruct *s, int (*f)(void));
__asm__(".text\n.balign 4\non_stack: move.l 4(%sp),%d0\n move.l 8(%sp),%d1\n movem.l %a2-%a3/%a6,-(%sp)\n move.l %d0,%a2\n move.l %d1,%a3\n"
	" move.l 4.w,%a6\n move.l %a2,%a0\n jsr -732(%a6)\n jsr (%a3)\n move.l %d0,%a3\n move.l 4.w,%a6\n move.l %a2,%a0\n jsr -732(%a6)\n" /* StackSwap */
	" move.l %a3,%d0\n movem.l (%sp)+,%a2-%a3/%a6\n rts\n");
__attribute__((used, section(".text.unlikely"))) int _start(void)
{
	struct StackSwapStruct s;
	int rc = 20;
	SysBase = *(struct ExecBase *volatile *)4;
	if ((s.stk_Lower = AllocMem(STACK, MEMF_ANY))) {
		s.stk_Upper = (ULONG)s.stk_Lower + STACK; s.stk_Pointer = (APTR)s.stk_Upper;
		rc = on_stack(&s, go);
		FreeMem(s.stk_Lower, STACK);            /* after the second swap this is ours again */
	}
	return rc;
}
