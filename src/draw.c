#include "draw.h"
#include "ammx.h"
#ifdef BENCH
void stamp(void);
#endif

/* A record is an edge, or a disc (col & DISC). It hangs in the list of the band where it starts, and moves on to the
   next band with what is left of it. */
typedef struct { int x, dx; s16 y0, y1; u16 next, col; } Rec;   /* x: 1/4096 pixel, dx: a row; y: 1/16 row; disc: dx its radius, y1 its middle */
enum { DISC = 0x8000, STAMP = 0x4000, NCOL = 64 };
/* A small disc is drawn once for each size, in 1/16 pixel, and place within a pixel, in 1/8, and kept as what it adds: for each row a
   count, then for each pixel its place from 8 pixels left of the middle on, in bytes, << 16, and the difference, 4096 = 1.0, a multiple of 64. Its
   record: x: the middle's pixel, | the first and the last pixel << 16 and << 24; dx: the next row in pool[]; y0, y1: whole rows */
enum { SMALL_R = 120, POOL = 1 << 19 };
static int *pool;
static int pooled = 1, stamps[SMALL_R + 1][8][8];

int W, H;
static int low;                         /* the lines to draw: H, or half of them */
static int bs;                          /* a band is 1 << bs lines: 21 KB, to fit the data cache beside the rest */
void draw_size(int w, int h) { W = w; H = low = h; bs = w > MAXW / 2 ? 1 : 2; }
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
static u16 circle[257];                 /* half a chord: by the square of the height over the radius */
static Px *band;                        /* a band's lines of sums, all zero between uses */
static u8 dirty[BAND][STRIDE / 8 + 3] __attribute__((aligned(4)));  /* a byte for each 8 pixels: something was added there */
static u16 head[MAXH / 2 + 1];
static int nrec;
static Px pal[NCOL * 2];                /* a colour, and the same negative */
static signed char only[NCOL];          /* the one channel it has, or -1 */

static void waves(void);
void draw_init(void *mem, int big)
{
	int i;
	for (i = 0; i < 257; i++) circle[i] = 32768 * sqrt_(1 - minf(i + .5f, 256) / 256.f) + .5f;
	waves();
	draw_size(big ? MAXW : MAXW / 2, big ? MAXH : MAXH / 2);
	rec = mem;
	draw_line = (u32 *)(rec + MAXREC);
	band = (Px *)(draw_line + MAXW / 2 + 4);
	pool = (int *)(band + BAND * STRIDE + 2);
	nrec = 1;
}
void colour(int n, int a, int r, int g, int b)
{
	Px *p = pal + 2 * n;
	int i;
	p->c[0] = a; p->c[1] = r; p->c[2] = g; p->c[3] = b;
	only[n] = !r && !g && !b ? 0 : !a && !g && !b ? 1 : !a && !r && !b ? 2 : !a && !r && !g ? 3 : -1;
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
	if (by <= 0 || ay >= low) return;
	y0 = ay <= 0 ? 0 : (int)(ay * 16 + .5f);
	y1 = by >= low ? low * 16 : (int)(by * 16 + .5f);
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
void poly_edge(V2 a, V2 b, int col) { edge(a.x, a.y, b.x, b.y, 2 * (col & 63) + 1 - (col >> 6)); }
/* a small shape at n places, in 1 << FX: at x, y, then dx, dy on, each its own colour from col on. The slopes are worked out once */
void poly_fixed(const Pi *p, int np, int x, int y, int dx, int dy, int n, int col)
{
	struct { int x, y, end, s, back; } e[4];
	int l = 0, r = 0, t = 0, b = 0, i;
	for (i = 0; i < np; i++) {
		const Pi *a = p + i, *c = p + (i + 1 < np ? i + 1 : 0);
		int w, h;
		if (a->x < l) l = a->x; if (a->x > r) r = a->x;
		if (a->y < t) t = a->y; if (a->y > b) b = a->y;
		e[i].back = a->y > c->y;
		if (e[i].back) { const Pi *q = a; a = c; c = q; }
		e[i].x = a->x; e[i].y = a->y + 128; e[i].end = c->y + 128;
		w = c->x - a->x; h = c->y - a->y;
		if (w >= 1 << 19 || w <= -(1 << 19)) { w >>= 6; h >>= 6; }
		w = h ? w * (1 << FX) / h : 0;
		e[i].s = w > 2000 << FX ? 2000 << FX : w < -(2000 << FX) ? -(2000 << FX) : w;
	}
	for (; n; n--, x += dx, y += dy, col++) {
		const int c = 2 * (col & 63) + 1 - (col >> 6);
		if (x + l < 0 || x + r > W << FX || y + t < 0 || y + b > low << FX) {   /* over the screen's side */
			V2 q[4];
			for (i = 0; i < np; i++) { q[i].x = (p[i].x + x) * (1.f / (1 << FX)); q[i].y = (p[i].y + y) * (1.f / (1 << FX)); }
			poly(q, np, col);
			continue;
		}
		for (i = 0; i < np; i++) {
			const int from = y + e[i].y, y0 = from >> FX - 4, y1 = y + e[i].end >> FX - 4;
			Rec *d;
			if (y0 >= y1 || !(d = new_rec(y0))) continue;
			d->x = x + e[i].x + (e[i].s * (128 - (from & 255)) >> FX);
			d->dx = e[i].s; d->y0 = y0; d->y1 = y1; d->col = c ^ e[i].back;
		}
	}
}
void disc(float x, float y, float r, int col)
{
	if (r < .05f || x - r >= W || x + r <= 0 || y - r >= low || y + r <= 0) return;
	r += .09f / (r + .2f);          /* a disc of few rows loses a little of its area at the chords */
	disc_fixed((int)(x * (1 << FX)), (int)(y * (1 << FX)), (int)(r * (1 << FX)), col);
}
/* the records' numbers end somewhere: a polygon instead. A function of its own, so that small discs need not save the FPU's registers */
static __attribute__((noinline)) void big_disc(int x, int y, int r, int col)
{
	static V2 p[96];
	const float k = r * (1.0004f / (1 << FX));
	int i;
	for (i = 0; i < 96; i++) { p[i].x = x * (1.f / (1 << FX)) + k * cos_(i * (2 * PI / 96)); p[i].y = y * (1.f / (1 << FX)) + k * sin_(i * (2 * PI / 96)); }
	poly(p, 96, col);
}
static int new_stamp(int r, int fx, int fy);
void disc_fixed(int x, int y, int r, int col)
{
	enum { ONE = 1 << FX };
	const Px *c = pal + 2 * (col & 63);
	int y0;
	Rec *d;
	if (r <= SMALL_R << FX - 4 && x - r >= ONE && y - r >= ONE && x + r <= W - 1 << FX && y + r <= low - 2 << FX && !((c->l[0] | c->l[1]) & 0x30003)) {
		const int R = r + 128 >> FX - 4, X = x + 256 >> FX - 3, Y = y + 256 >> FX - 3;
		int at = stamps[R][Y & 7][X & 7];
		if (at || (at = new_stamp(R, X & 7, Y & 7))) {
			const int *s = pool + at;       /* its first row, its rows, its first and last pixel */
			y0 = (Y >> 3) + s[0] << 4;
			if (!(d = new_rec(y0))) return;
			d->x = X >> 3 | s[2] << 16 | s[3] << 24; d->dx = at + 4; d->y0 = y0; d->y1 = y0 + (s[1] << 4); d->col = 2 * (col & 63) + (col >> 6) | STAMP;
			return;
		}
	}
	if (x - r >= W << FX || x + r <= 0 || y - r >= low << FX || y + r <= 0) return;
	if (r > 250 << FX) { big_disc(x, y, r, col); return; }
	y0 = y <= r ? 0 : y - r >> FX - 4;
	if (!(d = new_rec(y0))) return;
	d->x = x; d->dx = r; d->y0 = y0; d->y1 = y + (1 << FX - 5) >> FX - 4; d->col = 2 * (col & 63) + (col >> 6) | DISC;
}

/* ------------------------------------------------------------------ the loops, in C */
/* what a mode looks at: the grey ones only r, the colours not a. The loops in C leave the other channels alone */
INLINE int first_of(int mode) { return mode == LAYERS || mode == POSTER ? 0 : 1; }
INLINE int last_of(int mode) { return mode == GREY || mode == XOR ? 1 : mode == MASKED ? 2 : 3; }
/* part of an edge within one row: h sixteenths high, from x to nx; channels k0 to k1 */
INLINE void put(Px *p, u8 *m, int x, int nx, int h, const Px *c, int k0, int k1)
{
	int xa = x < nx ? x : nx, xb = x < nx ? nx : x, ia, ib, i, k;
	COUNT(2);
	if (xa >= W << FX) return;
#ifdef __mc68000__
	if (ammx) {
		if (xa >= 0 && xb < W << FX) { am_put(p, m, xa, xb, h, c); return; }
		if (xb <= 0) { m[0] = 1; for (k = k0; k <= k1; k++) p->c[k] += c->c[k] * h; return; }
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
		for (k = k0; k <= k1; k++) { const int v = c->c[k] * f >> 8; p[0].c[k] += v; p[1].c[k] += c->c[k] * h - v; }
	} else {
		const int step = (h << 20) / (xb - xa), a = 4096 - (xa & 4095), b = xb & 4095;
		int cov, last[4] = { 0, 0, 0, 0 }, t = (int)((u32)step * a >> 12);
		cov = t * a >> 13;
		t += step >> 1;
		COUNT(3);
		for (i = ia; ; i++, p++) {
			COUNT(4);
			m[i >> 3] = 1;
			for (k = k0; k <= k1; k++) { const int v = c->c[k] * cov >> 8; p->c[k] += v - last[k]; last[k] = v; }
			if (i == ib + 1) break;
			if (i + 1 < ib) { cov = t; t += step; }
			else if (i + 1 == ib) cov = (h << 8) - ((int)((u32)step * b >> 12) * b >> 13);
			else cov = h << 8;
			if (cov > h << 8) cov = h << 8;
		}
	}
}
/* The same without AMMX for what is wholly on the screen, nearly everything: few numbers at a time, so that they stay in registers.
   p: the first channel of the row's first pixel; col: n colours; step: (h << 20) / (xb - xa) where that is known, or 0 */
INLINE void put_in(s16 *p, u8 *m, int xa, int xb, int h, const int *col, int n, int step)
{
	const int ia = xa >> FX, ib = xb >> FX;
	int k;
	p += 4 * ia;
	if (ia == ib) {
		const int f = h * (8192 - (xa & 4095) - (xb & 4095)) >> 5;
		m[ia >> 3] = 1; m[(ia + 1) >> 3] = 1;
		for (k = 0; k < n; k++) { const int v = col[k] * f >> 8; p[k] += v; p[k + 4] += col[k] * h - v; }
	} else {
		const int a = 4096 - (xa & 4095), b = xb & 4095, full = h << 8;
		int last[3], t, cov, i;
		if (!step) step = (h << 20) / (xb - xa);
		for (i = ia >> 3; i <= (ib + 1) >> 3; i++) m[i] = 1;
		t = (int)((u32)step * a >> 12); cov = t * a >> 13; t += step >> 1;
		if (cov > full) cov = full;
		for (k = 0; k < n; k++) p[k] += last[k] = col[k] * cov >> 8;
		for (i = ib - ia - 1; i; i--, t += step) {
			cov = t > full ? full : t;
			p += 4;
			for (k = 0; k < n; k++) { const int v = col[k] * cov >> 8; p[k] += v - last[k]; last[k] = v; }
		}
		p += 4; cov = full - ((int)((u32)step * b >> 12) * b >> 13);
		for (k = 0; k < n; k++) { const int v = col[k] * cov >> 8; p[k] += v - last[k]; p[k + 4] += col[k] * h - v; }
	}
}
INLINE int edge_in(s16 *p, u8 *m, int x, int dx, int y, int till, const s16 *c, int n)
{
	const int col[3] = { c[0], n > 1 ? c[1] : 0, n > 1 ? c[2] : 0 }, stride = 4 * (W + 8), whole = dx ? (16 << 20) / (dx < 0 ? -dx : dx) : 0;
	while (y < till) {
		int h = 16 - (y & 15), nx;
		if (y + h > till) h = till - y;
		nx = x + (h == 16 ? dx : (dx >> 4) * h);
		put_in(p, m, x < nx ? x : nx, x < nx ? nx : x, h, col, n, h == 16 ? whole : 0);
		x = nx; y += h; p += stride; m += sizeof dirty[0];
	}
	return x;
}
static __attribute__((noinline)) int edge_in1(s16 *p, u8 *m, int x, int dx, int y, int till, const s16 *c) { return edge_in(p, m, x, dx, y, till, c, 1); }
static __attribute__((noinline)) int edge_in3(s16 *p, u8 *m, int x, int dx, int y, int till, const s16 *c) { return edge_in(p, m, x, dx, y, till, c, 3); }
static __attribute__((noinline)) int disc_in(const Rec *r, s16 *p, u8 *m, int stride, int y, int till, int col)   /* one of less than 16 pixels, in one channel */
{
	const int R = r->dx, R16 = R >> FX - 4, inv2 = (256 << 16) / (R16 * R16 | !R16), x = r->x, mid = r->y1;
	const int neg = -col;
	int w;
	#define CHORD_IN(y) ({ const int d_ = (y) - mid, i_ = (int)((u32)(d_ * d_) * inv2 >> 16); i_ >= 256 ? 0 : (int)((R >> 4) * circle[i_] >> 11); })
	w = CHORD_IN(y);
	while (y < till) {
		int h = 16 - (y & 15), nw, a, b, step;
		if (y < mid && y + h > mid) h = mid - y;
		if (y + h > till) h = till - y;
		nw = CHORD_IN(y + h);
		a = w < nw ? w : nw; b = w < nw ? nw : w;
		step = b - a > 1024 ? (h << 20) / (b - a) : 0;      /* a steep one mostly stays in a pixel and needs none */
		put_in(p, m, x - b, x - a, h, &col, 1, step); put_in(p, m, x + a, x + b, h, &neg, 1, step);
		y += h; w = nw;
		if (!(y & 15)) { p += stride; m += sizeof dirty[0]; }
	}
	return y;
}
static __attribute__((noinline)) int new_stamp(int r, int fx, int fy)
{
	enum { WIDE = 20 };
	static s16 sums[18][WIDE * 4];
	static u8 marks[18][sizeof dirty[0]];
	const Rec d = { (8 << FX) + (fx << FX - 3), r << FX - 4, 0, 8 * 16 + fy * 2, 0, 0 };
	const int from = d.y1 - r, till = d.y1 + r + 1, top = from >> 4, end = till + 15 >> 4;
	int *s = pool + pooled, *q = s + 4;
	int x, y, a = WIDE, b = 0;
	if (pooled > POOL - 18 * (1 + WIDE) - 4) return 0;
	disc_in(&d, sums[top], marks[0], WIDE * 4, from, till, 256);
	for (y = top; y < end; y++) {
		int *const n = q++;
		int sum = 0, was = 0;
		*n = 0;
		for (x = 7 - (r >> 4); x < 11 + (r >> 4); x++) {
			const int now = (sum += sums[y][4 * x]) + 32 & ~63;
			sums[y][4 * x] = 0;
			if (now == was) continue;
			*q++ = (int)sizeof(Px) * x << 16 | (u16)(now - was); was = now; ++*n;
			if (x < a) a = x;
			if (x > b) b = x;
		}
	}
	s[0] = top - 8; s[1] = end - top; s[2] = a; s[3] = b;
	x = pooled; pooled = q - pool;
	return stamps[r][fy][fx] = x;
}
INLINE const int *stamp_in(const int *s, s16 *p, int rows, int stride, int c)
{
	for (; rows; rows--, p += stride) {
		int n = *s++;
		for (; n; n--) { const int v = *s++; *(s16 *)((char *)p + (v >> 16)) += (s16)v * (s16)c >> 8; }
	}
	return s;
}
/* PUT: a colour with one channel costs only that one */
#define PUT(p, m, x, nx, h, c) do { if (k0 < k1 && one >= 0) put(p, m, x, nx, h, c, one, one); else put(p, m, x, nx, h, c, k0, k1); } while (0)
INLINE void band_of(int b, int k0, int k1)
{
	const int end = b + 1 << bs + 4, bm = (1 << bs) - 1, stride = W + 8;
	int n = head[b];
	while (n) {
		Rec *r = rec + n;
		const int next = r->next, stop = r->col & DISC ? r->y1 + (r->dx >> (FX - 4)) + 1 : r->y1, till = stop < end ? stop : end;
		const Px *c = pal + (r->col & 2 * NCOL - 1);
		const int one = only[(r->col & 2 * NCOL - 1) >> 1];
		const int ch = k0 == k1 ? k0 : one;      /* its only channel, or -1 */
		int y = r->y0;
		Px *q = band + (y >> 4 & bm) * stride;  /* the row */
		u8 *m = dirty[y >> 4 & bm];
		COUNT(0);
		if (r->col & STAMP) {
			const int rows = till - y >> 4, x = r->x & 0xffff, a = x - 8 + (r->x >> 16 & 255), e = x - 8 + (r->x >> 24), i = a >> 3, j = a + e >> 4, l = e >> 3;
			const int *s = pool + r->dx, *to = s;
			int k;
			for (k = 0; k < rows; k++, m += sizeof dirty[0]) m[i] = m[j] = m[l] = 1;
			q += x - 8;
#ifdef __mc68000__
			if (ammx) to = am_stamp(s, q, rows, stride * 8, c); else
#endif
			for (k = ch < 0 ? k0 : ch; k <= (ch < 0 ? k1 : ch); k++) to = stamp_in(s, q->c + k, rows, 4 * stride, c->c[k]);
			r->dx = to - pool; y = till;
		} else if (r->col & DISC) {
			/* rows from chord to chord; a cut at the middle, the widest place */
			const int R = r->dx, R16 = R >> FX - 4, little = R16 < 256;     /* most are little: whole numbers will do */
			const float inv = little ? 0 : 16.f / R16;
			const int inv2 = little ? (256 << 16) / (R16 * R16 | !R16) : 0;
			int w;
			if (!ammx && little && ch >= 0 && r->x >= R && r->x + R < W << FX) y = disc_in(r, q->c + ch, m, 4 * stride, y, till, c->c[ch]);
			#define CHORD(y) ({ const int d_ = (y) - r->y1; const float q_ = little ? 0 : d_ * inv; \
				const int i_ = little ? (int)((u32)(d_ * d_) * inv2 >> 16) : (int)(q_ * q_); i_ >= 256 ? 0 : (int)((R >> 4) * circle[i_] >> 11); })
			w = CHORD(y);
			COUNT(1);
			while (y < till) {
				int h = 16 - (y & 15), nw;
				if (y < r->y1 && y + h > r->y1) h = r->y1 - y;
				if (y + h > till) h = till - y;
				nw = CHORD(y + h);
				PUT(q, m, r->x - w, r->x - nw, h, c);
				PUT(q, m, r->x + w, r->x + nw, h, (const Px *)((const char *)pal + (((const char *)c - (const char *)pal) ^ sizeof(Px))));
				y += h; w = nw;
				if (!(y & 15)) { q += stride; m += sizeof dirty[0]; }
			}
		} else {
			int x = r->x;
			if (!ammx && (ch >= 0 || k0 == 1 || !c->c[0]) && x >= 0 && x < W << FX && r->dx < 1 << 24 && r->dx > -(1 << 24)) {
				const int far_ = ((r->dx < 0 ? -r->dx : r->dx) >> 4) + 1 << bs + 4;     /* it goes no farther in a band */
				if (x >= far_ && x + far_ < W << FX) { x = ch >= 0 ? edge_in1(q->c + ch, m, x, r->dx, y, till, c->c + ch) : edge_in3(q->c + 1, m, x, r->dx, y, till, c->c + 1); y = till; }
			}
			while (y < till) {
				int h = 16 - (y & 15), nx;
#ifdef __mc68000__
				if (ammx && h == 16 && y + 16 <= till) {        /* all whole rows at once, when they are on the screen */
					struct am_edge e;
					e.n = till - y >> 4; nx = x + e.n * r->dx;
					if (x >= 0 && nx >= 0 && x < W << FX && nx < W << FX) {
						e.p = q; e.m = m; e.x = x; e.dx = r->dx; e.c = c;
						e.step = r->dx ? (16u << 20) / (u32)(r->dx < 0 ? -r->dx : r->dx) : 0; e.stride = stride * 8;
						am_edge(&e);
						y += e.n * 16; x = nx; q += e.n * stride; m += e.n * sizeof dirty[0];
						continue;
					}
				}
#endif
				if (y + h > till) h = till - y;
				nx = x + (h == 16 ? r->dx : (r->dx >> 4) * h);
				PUT(q, m, x, nx, h, c);
				y += h; x = nx; q += stride; m += sizeof dirty[0];
			}
			r->x = x;
		}
		if (y < stop && b + 1 < low >> bs) { r->y0 = y; r->next = head[b + 1]; head[b + 1] = n; }
		n = next;
	}
}

static __attribute__((noinline)) void band_1(int b) { band_of(b, 1, 1); }
static __attribute__((noinline)) void band_3(int b) { band_of(b, 1, 3); }
static __attribute__((noinline)) void band_4(int b) { band_of(b, 0, 3); }
static void one_band(int b, int mode) { if (first_of(mode) == 0) band_4(b); else if (last_of(mode) == 1) band_1(b); else band_3(b); }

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
		int r, g, b;
		if (!a) return curve[0][odd][0] | curve[0][odd][1] | curve[0][odd][2];
		if (a == 128) { r = c[1] >> 5; g = c[2] >> 5; b = c[3] >> 5; }         /* most of a poster is all there or not at all */
		else { r = c[1] * a >> 12; g = c[2] * a >> 12; b = c[3] * a >> 12; }
		r = r < 0 ? 0 : r > 1023 ? 1023 : r; g = g < 0 ? 0 : g > 1023 ? 1023 : g; b = b < 0 ? 0 : b > 1023 ? 1023 : b;
		return curve[r][odd][0] | curve[g][odd][1] | curve[b][odd][2]; }
	}
}
INLINE void line_in(int y, int mode, const Px *bg, u32 *out)
{
	const int l = y & (1 << bs) - 1, wide = last_of(mode) > 1, dither = mode >= CURVES;     /* else a pixel's place makes no difference */
	Px *p = band + l * (W + 8), s = *bg;
	u8 *m = dirty[l];
	u32 v[2], same, now;                         /* v: the colour at even and at odd places */
	int b, i, k;
	v[0] = resolve(&s, mode, y & 1); v[1] = resolve(&s, mode, ~y & 1); now = v[1]; same = v[0] << 16 | v[1];
	for (b = 0; b < W / 8; b++, p += 8, out += 4) {
		int old = 0;                    /* how many of v[] are from before the last change */
		if (!m[b]) { out[0] = out[1] = out[2] = out[3] = same; continue; }
		m[b] = 0;
		COUNT(5);
		for (i = 0; i < 8; i++) {
			const int o = i & 1;
			if (p[i].l[0] | (wide ? p[i].l[1] : 0)) {
				for (k = first_of(mode); k <= last_of(mode); k++) s.c[k] += p[i].c[k];
				p[i].l[0] = 0; if (wide) p[i].l[1] = 0;
				if (dither) old = 2; else now = resolve(&s, mode, 0);
			}
			if (!dither) v[o] = now;
			if (dither && old) { old--; v[o] = resolve(&s, mode, (o ^ y) & 1); }
			if (o) out[i >> 1] = v[0] << 16 | v[1];
		}
		if (!dither) v[0] = now; else if (old) v[0] = resolve(&s, mode, y & 1);
		same = v[0] << 16 | v[1];
	}
	m[b] = 0; p[0].l[0] = p[0].l[1] = p[1].l[0] = p[1].l[1] = 0;
}
static void one_line(int y, int mode, const Px *bg, u32 *out)
{
#ifdef __mc68000__
	if (ammx) {
		const int l = y & (1 << bs) - 1;
		u8 *m = dirty[l];
		Px *p = band + l * (W + 8);
		static Line *const how[] = { am_grey, am_xor, am_masked, am_layers, am_curves, am_poster };
		const struct am_line a = { p, m, out, bg, W / 8, curve[0][y & 1], curve[0][~y & 1] };
		how[mode](&a);
		m[W / 8] = 0; p[W].l[0] = p[W].l[1] = p[W + 1].l[0] = p[W + 1].l[1] = 0;
		return;
	}
#endif
	switch (mode) {                         /* a loop for each */
	case GREY: line_in(y, GREY, bg, out); break;
	case XOR: line_in(y, XOR, bg, out); break;
	case MASKED: line_in(y, MASKED, bg, out); break;
	case LAYERS: line_in(y, LAYERS, bg, out); break;
	case CURVES: line_in(y, CURVES, bg, out); break;
	default: line_in(y, POSTER, bg, out);
	}
}

void draw_half(void) { low = H / 2; }
void draw_all(int mode, const Px *bg, Row *row)
{
	u32 *const line = draw_line;
	static Px sum;                          /* at the left end of the line */
	int b, y, i;
#ifdef BENCH
	stamp();                                /* tools/bench: the shapes are ready */
#endif
	sum = *bg;
	for (b = 0; b < low >> bs; b++) {
		one_band(b, mode);
		head[b] = 0;
		for (y = b << bs; y < b + 1 << bs; y++) {
			for (i = 0; i < 4; i++) sum.c[i] += left[y].c[i];
			left[y].l[0] = left[y].l[1] = 0;
			one_line(y, mode, &sum, line); row(y, line);
			if (low < H) {          /* and the same turned half round; even the dither fits */
				u32 *p = line, *q = line + W / 2 - 1;
				for (; p < q; p++, q--) { const u32 v = *p, w = *q; *p = w << 16 | w >> 16; *q = v << 16 | v >> 16; }
				row(H - 1 - y, line);
			}
		}
	}
	left[low].l[0] = left[low].l[1] = 0; left[low + 1] = left[low];
	nrec = 1; low = H;
}

/* -------------------------------------------------------------------------- numbers */
float sin_fine(float x)
{
	float n = x * (1 / (2 * PI)), z;
	n -= (int)n; if (n < 0) n += 1;         /* 0..1 of a turn */
	if (n > .75f) n -= 1; else if (n > .25f) n = .5f - n;
	x = n * (2 * PI); z = x * x;
	return x * (1 + z * (-1 / 6.f + z * (1 / 120.f + z * (-1 / 5040.f + z * (1 / 362880.f)))));
}
static float wave[1025];                /* a turn; the straight lines between are off by 5 millionths at most */
static void waves(void) { int i; for (i = 0; i < 1025; i++) wave[i] = sin_fine(i * (PI / 512)); }
float sin_(float x)
{
	int i;
	const float *w;
	x *= 512 / PI;
	i = (int)x - (x < 0); x -= i; w = wave + (i & 1023);
	return w[0] + x * (w[1] - w[0]);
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
