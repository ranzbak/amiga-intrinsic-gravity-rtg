#include "draw.h"
#include "ammx.h"
#ifdef BENCH
void stamp(void);
#endif

/* A record is an edge, or a disc (col & DISC). It hangs in the list of the band where it starts, and moves on to the
   next band with what is left of it. */
typedef struct { int x, dx; s16 y0, y1; u16 next, col; } Rec;   /* x: 1/4096 pixel, dx: a row; y: 1/16 row; disc: dx its radius, y1 its middle */
enum { DISC = 0x8000, NCOL = 64 };

int W, H;
static int bs;                          /* a band is 1 << bs lines: 21 KB, to fit the data cache beside the rest */
void draw_size(int w, int h) { W = w; H = h; bs = w > MAXW / 2 ? 1 : 2; }
u16 curve[1024][2][4] __attribute__((aligned(16)));
int ammx;                               /* 1: the loops in AMMX */
int draw_lost;
#ifdef TALLY                            /* the work: records x bands, discs x bands, rows of edges, flat ones, their pixels, cells of 8 pixels */
long tally[6];
#define COUNT(i) tally[i]++
#else
#define COUNT(i)
#endif
static Rec *rec;
u32 *draw_line;                         /* a line of the picture, on a multiple of 16: Amiga static data are not */
static Px *band;                        /* a band's lines of sums, all zero between uses */
static u8 dirty[BAND][STRIDE / 8 + 3] __attribute__((aligned(4)));  /* a byte for each 8 pixels: something was added there */
static u16 head[MAXH / 2 + 1];
static int nrec;
static Px pal[NCOL * 2];                /* a colour, and the same negative */

void draw_init(void *mem, int big)
{
	draw_size(big ? MAXW : MAXW / 2, big ? MAXH : MAXH / 2);
	rec = mem;
	draw_line = (u32 *)(rec + MAXREC);
	band = (Px *)(draw_line + MAXW / 2 + 4);
	nrec = 1;
}
void colour(int n, int a, int r, int g, int b)
{
	Px *p = pal + 2 * n;
	int i;
	p->c[0] = a; p->c[1] = r; p->c[2] = g; p->c[3] = b;
	for (i = 0; i < 4; i++) p[1].c[i] = -p->c[i];
}

INLINE Rec *new_rec(int y0)
{
	Rec *r;
	if (nrec == MAXREC) { draw_lost++; return 0; }
	r = rec + nrec;
	r->next = head[y0 >> bs + 4];
	head[y0 >> bs + 4] = nrec++;
	return r;
}
/* What an edge does left of the screen is the same for all of the line, so it costs nothing a row: its colour from
   y0 to y1 as differences from line to line */
static Px left[MAXH + 2];
static void left_of(int y0, int y1, int col)
{
	const Px *c = pal + col;
	int i;
	for (i = 0; i < 4; i++) {
		left[y0 >> 4].c[i] += c->c[i] * (16 - (y0 & 15)); left[(y0 >> 4) + 1].c[i] += c->c[i] * (y0 & 15);
		left[y1 >> 4].c[i] -= c->c[i] * (16 - (y1 & 15)); left[(y1 >> 4) + 1].c[i] -= c->c[i] * (y1 & 15);
	}
}
INLINE void edge(float ax, float ay, float bx, float by, int col)
{
	float s, x, end;
	int y0, y1, cut;
	Rec *r;
	if (ay > by) { float t = ax; ax = bx; bx = t; t = ay; ay = by; by = t; col ^= 1; }
	if (by <= 0 || ay >= H) return;
	y0 = ay <= 0 ? 0 : (int)(ay * 16 + .5f);
	y1 = by >= H ? H * 16 : (int)(by * 16 + .5f);
	if (y0 >= y1) return;
	s = (bx - ax) / (by - ay);
	x = ax + s * (y0 * (1 / 16.f) - ay);
	end = x + s * ((y1 - y0) * (1 / 16.f));
	if (x >= W && end >= W) return;         /* right of the screen: nothing to see */
	/* whole lines left or right of it, at the start and at the end: cut = where the edge comes in or goes out */
	if (x <= 0 || x >= W) {
		cut = x <= 0 && end <= 0 ? y1 : (int)minf(y1, y0 + ((x <= 0 ? 0 : W) - x) / s * 16) & ~15;
		if (cut > y0) {
			if (x <= 0) left_of(y0, cut, col);
			if (cut >= y1) return;
			y0 = cut; x = ax + s * (y0 * (1 / 16.f) - ay);
		}
	}
	if (end <= 0 || end >= W) {
		cut = (int)(y1 + ((end <= 0 ? 0 : W) - end) / s * 16) + 16 & ~15;
		if (cut < y1) {
			if (end <= 0) left_of(cut, y1, col);
			if (cut <= y0) return;
			y1 = cut;
		}
	}
	if (!(r = new_rec(y0))) return;
	r->x = (int)(clampf(x, -2e5f, 2e5f) * (1 << FX));
	r->dx = (int)(clampf(s, -1e5f, 1e5f) * (1 << FX));
	r->y0 = y0; r->y1 = y1; r->col = col;
}
void poly(const V2 *p, int n, int col)
{
	const V2 *q = p + n - 1;
	col = 2 * (col & 63) + 1 - (col >> 6);
	for (; n; n--, q = p++) edge(q->x, q->y, p->x, p->y, col);
}
void disc(float x, float y, float r, int col)
{
	if (r < .05f || x - r >= W || x + r <= 0 || y - r >= H || y + r <= 0) return;
	r += .09f / (r + .2f);          /* a disc of few rows loses a little of its area at the chords */
	disc_fixed((int)(x * (1 << FX)), (int)(y * (1 << FX)), (int)(r * (1 << FX)), col);
}
void disc_fixed(int x, int y, int r, int col)
{
	int y0;
	Rec *d;
	if (x - r >= W << FX || x + r <= 0 || y - r >= H << FX || y + r <= 0) return;
	if (r > 250 << FX) {            /* the records' numbers end somewhere: a polygon instead */
		static V2 p[96];
		const float k = r * (1.0004f / (1 << FX));
		int i;
		for (i = 0; i < 96; i++) { p[i].x = x * (1.f / (1 << FX)) + k * cos_(i * (2 * PI / 96)); p[i].y = y * (1.f / (1 << FX)) + k * sin_(i * (2 * PI / 96)); }
		poly(p, 96, col);
		return;
	}
	y0 = y <= r ? 0 : y - r >> FX - 4;
	if (!(d = new_rec(y0))) return;
	d->x = x; d->dx = r; d->y0 = y0; d->y1 = y + (1 << FX - 5) >> FX - 4; d->col = 2 * (col & 63) + (col >> 6) | DISC;
}

/* ------------------------------------------------------------------ the loops, in C */
/* part of an edge within one row: h sixteenths high, from x to nx */
static void put(Px *p, u8 *m, int x, int nx, int h, const Px *c)
{
	int xa = x < nx ? x : nx, xb = x < nx ? nx : x, ia, ib, i, k;
	COUNT(2);
	if (xa >= W << FX) return;
#ifdef __mc68000__
	if (ammx) {
		if (xa >= 0 && xb < W << FX) { am_put(p, m, xa, xb, h, c); return; }
		if (xb <= 0) { m[0] = 1; for (k = 0; k < 4; k++) p->c[k] += c->c[k] * h; return; }
	}
#endif
	if (xa < 0) xa = 0;
	if (xb > W << FX) xb = W << FX;
	if (xb < 0) xb = 0;
	ia = xa >> FX; ib = xb >> FX;
	p += ia;
	m[ia >> 3] = 1; m[(ia + 1) >> 3] = 1;
	if (ia == ib) {
		const int f = h * (8192 - (xa & 4095) - (xb & 4095)) >> 5;
		for (k = 0; k < 4; k++) { const int v = c->c[k] * f >> 8; p[0].c[k] += v; p[1].c[k] += c->c[k] * h - v; }
	} else {
		const int step = (h << 20) / (xb - xa), a = 4096 - (xa & 4095), b = xb & 4095;
		int cov, last[4] = { 0, 0, 0, 0 }, t = (int)((u32)step * a >> 12);
		cov = t * a >> 13;
		t += step >> 1;
		COUNT(3);
		for (i = ia; ; i++, p++) {
			COUNT(4);
			m[i >> 3] = 1;
			for (k = 0; k < 4; k++) { const int v = c->c[k] * cov >> 8; p->c[k] += v - last[k]; last[k] = v; }
			if (i == ib + 1) break;
			if (i + 1 < ib) { cov = t; t += step; }
			else if (i + 1 == ib) cov = (h << 8) - ((int)((u32)step * b >> 12) * b >> 13);
			else cov = h << 8;
			if (cov > h << 8) cov = h << 8;
		}
	}
}
static u16 circle[257];                 /* half a chord: by the square of the height over the radius */
static void one_band(int b)
{
	const int end = b + 1 << bs + 4, bm = (1 << bs) - 1, stride = W + 8;
	int n = head[b];
	while (n) {
		Rec *r = rec + n;
		const int next = r->next, stop = r->col & DISC ? r->y1 + (r->dx >> (FX - 4)) + 1 : r->y1, till = stop < end ? stop : end;
		const Px *c = pal + (r->col & ~DISC);
		int y = r->y0;
		COUNT(0);
		if (r->col & DISC) {
			/* rows from chord to chord; a cut at the middle, the widest place */
			const float inv = 16.f / (r->dx >> (FX - 4));
			const int R = r->dx;
			int w;
			#define CHORD(y) ({ const int d_ = ((y) - r->y1); const float q_ = d_ * inv; const int i_ = (int)(q_ * q_); i_ >= 256 ? 0 : (int)((R >> 4) * circle[i_] >> 11); })
			w = CHORD(y);
			COUNT(1);
			while (y < till) {
				int h = 16 - (y & 15), nw;
				if (y < r->y1 && y + h > r->y1) h = r->y1 - y;
				if (y + h > till) h = till - y;
				nw = CHORD(y + h);
				put(band + (y >> 4 & bm) * stride, dirty[y >> 4 & bm], r->x - w, r->x - nw, h, c);
				put(band + (y >> 4 & bm) * stride, dirty[y >> 4 & bm], r->x + w, r->x + nw, h, (const Px *)((const char *)pal + (((const char *)c - (const char *)pal) ^ sizeof(Px))));
				y += h; w = nw;
			}
		} else {
			int x = r->x;
			while (y < till) {
				int h = 16 - (y & 15), nx;
#ifdef __mc68000__
				if (ammx && h == 16 && y + 16 <= till) {        /* all whole rows at once, when they are on the screen */
					struct am_edge e;
					e.n = till - y >> 4; nx = x + e.n * r->dx;
					if (x >= 0 && nx >= 0 && x < W << FX && nx < W << FX) {
						e.p = band + (y >> 4 & bm) * stride; e.m = dirty[y >> 4 & bm]; e.x = x; e.dx = r->dx; e.c = c;
						e.step = r->dx ? (16u << 20) / (u32)(r->dx < 0 ? -r->dx : r->dx) : 0; e.stride = stride * 8;
						am_edge(&e);
						y += e.n * 16; x = nx;
						continue;
					}
				}
#endif
				if (y + h > till) h = till - y;
				nx = x + (h == 16 ? r->dx : (r->dx >> 4) * h);
				put(band + (y >> 4 & bm) * stride, dirty[y >> 4 & bm], x, nx, h, c);
				y += h; x = nx;
			}
			r->x = x;
		}
		if (y < stop && b + 1 < H >> bs) { r->y0 = y; r->next = head[b + 1]; head[b + 1] = n; }
		n = next;
	}
}

INLINE int unit(int v) { return v < 0 ? 0 : v > 4096 ? 4096 : v; }
INLINE int fold(int v) { v &= 8191; return v > 4096 ? 8192 - v : v; }
INLINE u32 grey(int v) { v >>= 4; if (v > 255) v = 255; return (v & 0xf8) << 8 | (v & 0xfc) << 3 | v >> 3; }
INLINE u32 resolve(const Px *s, int mode, int odd)
{
	const s16 *c = s->c;
	switch (mode) {
	case GREY: return grey(unit(c[1]));
	case XOR: return grey(fold(c[1]));
	case MASKED: { const int a = fold(c[1]), m = unit(c[2]); return grey(a > m ? a : m); }
	case LAYERS: { const int a = unit(c[1]) - c[2]; return grey(unit(fold(c[0]) + unit((a < 0 ? 0 : a) + c[3]))); }
	default: { const int a = mode == POSTER ? fold(c[0]) >> 5 : 128;
		int r = c[1] * a >> 12, g = c[2] * a >> 12, b = c[3] * a >> 12;
		r = r < 0 ? 0 : r > 1023 ? 1023 : r; g = g < 0 ? 0 : g > 1023 ? 1023 : g; b = b < 0 ? 0 : b > 1023 ? 1023 : b;
		return curve[r][odd][0] | curve[g][odd][1] | curve[b][odd][2]; }
	}
}
static void one_line(int y, int mode, const Px *bg, u32 *out)
{
	const int l = y & (1 << bs) - 1;
	Px *p = band + l * (W + 8), s = *bg;
	u8 *m = dirty[l];
	u32 e = resolve(&s, mode, y & 1), o = resolve(&s, mode, ~y & 1), same = e << 16 | o;
	int b, i, k;
#ifdef __mc68000__
	if (ammx) {
		static Line *const how[] = { am_grey, am_xor, am_masked, am_layers, am_curves, am_poster };
		const struct am_line a = { p, m, out, bg, W / 8, curve[0][y & 1], curve[0][~y & 1] };
		how[mode](&a);
		m[W / 8] = 0; p[W].l[0] = p[W].l[1] = p[W + 1].l[0] = p[W + 1].l[1] = 0;
		return;
	}
#endif
	for (b = 0; b < W / 8; b++, p += 8, out += 4) {
		if (!m[b]) { out[0] = out[1] = out[2] = out[3] = same; continue; }
		m[b] = 0;
		COUNT(5);
		for (i = 0; i < 8; i++) {
			u32 v;
			for (k = 0; k < 4; k++) s.c[k] += p[i].c[k];
			p[i].l[0] = p[i].l[1] = 0;
			v = resolve(&s, mode, (i ^ y) & 1);
			out[i >> 1] = i & 1 ? out[i >> 1] | v : v << 16;
		}
		e = resolve(&s, mode, y & 1); o = resolve(&s, mode, ~y & 1); same = e << 16 | o;
	}
	m[b] = 0; p[0].l[0] = p[0].l[1] = p[1].l[0] = p[1].l[1] = 0;
}

void draw_all(int mode, const Px *bg, Row *row)
{
	u32 *const line = draw_line;
	static Px sum;                          /* at the left end of the line */
	int b, y, i;
#ifdef BENCH
	stamp();                                /* tools/bench: the shapes are ready */
#endif
	sum = *bg;
	if (!circle[0]) for (b = 0; b < 257; b++) circle[b] = 32768 * sqrt_(1 - minf(b + .5f, 256) / 256.f) + .5f;
	for (b = 0; b < H >> bs; b++) {
		one_band(b);
		head[b] = 0;
		for (y = b << bs; y < b + 1 << bs; y++) {
			for (i = 0; i < 4; i++) sum.c[i] += left[y].c[i];
			left[y].l[0] = left[y].l[1] = 0;
			one_line(y, mode, &sum, line); row(y, line);
		}
	}
	left[H].l[0] = left[H].l[1] = 0; left[H + 1] = left[H];
	nrec = 1;
}

/* -------------------------------------------------------------------------- numbers */
float sin_(float x)
{
	float n = x * (1 / (2 * PI)), z;
	n -= (int)n; if (n < 0) n += 1;         /* 0..1 of a turn */
	if (n > .75f) n -= 1; else if (n > .25f) n = .5f - n;
	x = n * (2 * PI); z = x * x;
	return x * (1 + z * (-1 / 6.f + z * (1 / 120.f + z * (-1 / 5040.f + z * (1 / 362880.f)))));
}
float exp_(float x)
{
	union { float f; int i; } u;
	int n;
	x *= 1.44269504f;
	if (x < -120) return 0;
	if (x > 120) x = 120;
	n = (int)x; if (n > x) n--;
	x = (x - n) * .69314718f;
	u.i = (n + 127) << 23;
	return u.f * (1 + x * (1 + x * (.5f + x * (1 / 6.f + x * (1 / 24.f + x * (1 / 120.f + x * (1 / 720.f)))))));
}
float log_(float x)
{
	union { float f; int i; } u = { x };
	int e = (u.i >> 23) - 127;
	float z;
	u.i = (u.i & 0x7fffff) | 0x3f800000;
	if (u.f > 1.41421356f) { u.f *= .5f; e++; }
	x = (u.f - 1) / (u.f + 1); z = x * x;
	return e * .69314718f + 2 * x * (1 + z * (1 / 3.f + z * (1 / 5.f + z * (1 / 7.f))));
}
float atan2_(float y, float x)
{
	float a = fabs_(x), b = fabs_(y), r, z;
	if (a + b == 0) return 0;
	r = a > b ? b / a : a / b;
	z = r * r;
	r *= .99997726f + z * (-.33262347f + z * (.19354346f + z * (-.11643287f + z * (.05265332f + z * -.01172120f))));
	if (b > a) r = PI / 2 - r;
	if (x < 0) r = PI - r;
	return y < 0 ? -r : r;
}
