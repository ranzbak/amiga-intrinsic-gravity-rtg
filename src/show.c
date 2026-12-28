/* The scenes of Intrinsic Gravity (Still, 2014: pixtur, hoffman), after the original's own project files: the names
   and numbers are theirs, see docs/design.md. Units are the original's; the camera looks along z, y is up. */
#include "draw.h"
#include "show.h"
#include "data.h"
#include "ammx.h"
#ifdef BENCH
void stamp(void);
#endif

/* ------------------------------------------------------------------------- tools */
static float cv(const Curve *c, float t)
{
	const Key *k = c->k, *e = k + c->n - 1;
	float d, u, m0, m1;
	if (t <= k->u) return c->slope ? k->v + (t - k->u) * k->out : k->v;
	if (t >= e->u) return c->slope ? e->v + (t - e->u) * e->in : e->v;
	while (t >= k[1].u) k++;
	d = k[1].u - k->u; u = (t - k->u) / d;
	if (k->type == 0) return k->v;
	if (k->type == 1) return k->v + (k[1].v - k->v) * u;
	m0 = d * k->out; m1 = d * k[1].in;
	return k->v + u * (m0 + u * (3 * (k[1].v - k->v) - 2 * m0 - m1 + u * (2 * (k->v - k[1].v) + m0 + m1)));
}
#define C(name) cv(&name, t)
#define RAD (PI / 180)
#define COT 2.41421356f                         /* a field of view of 45 degrees */

typedef struct { float ox, oy, xx, xy, yx, yy; } View;          /* a plane on the screen: x = ox + X xx + Y yx ... */
static View view(float dist, float roll, float cx, float cy)    /* the plane at this distance; the camera over cx, cy */
{
	const float k = H / 2 * COT / dist, c = k * cos_(roll * RAD), s = k * sin_(roll * RAD);
	View v = { 0, 0, c, s, s, -c };
	v.ox = W / 2 - cx * v.xx - cy * v.yx; v.oy = H / 2 - cx * v.xy - cy * v.yy;
	return v;
}
static View turn(const View *v, float x, float y, float sx, float sy, float deg)  /* scaled, turned, then moved to x, y */
{
	const float c = cos_(deg * RAD), s = sin_(deg * RAD);
	View o;
	o.ox = v->ox + x * v->xx + y * v->yx; o.oy = v->oy + x * v->xy + y * v->yy;
	o.xx = sx * (c * v->xx + s * v->yx); o.xy = sx * (c * v->xy + s * v->yy);
	o.yx = sy * (-s * v->xx + c * v->yx); o.yy = sy * (-s * v->xy + c * v->yy);
	return o;
}
INLINE V2 at(const View *v, float x, float y)
{
	V2 p = { v->ox + x * v->xx + y * v->yx, v->oy + x * v->xy + y * v->yy };
	return p;
}
INLINE float size(const View *v) { return sqrt_(fabs_(v->xx * v->yy - v->xy * v->yx)); }

static void convex(V2 *p, int n, int col)       /* adds, whichever way round */
{
	int i, j;
	if ((p[1].x - p[0].x) * (p[2].y - p[0].y) < (p[1].y - p[0].y) * (p[2].x - p[0].x))
		for (i = 0, j = n - 1; i < j; i++, j--) { V2 t = p[i]; p[i] = p[j]; p[j] = t; }
	poly(p, n, col);
}
static void box(const View *v, float w, float h, int col)       /* round the middle */
{
	V2 p[4] = { at(v, -w / 2, h / 2), at(v, w / 2, h / 2), at(v, w / 2, -h / 2), at(v, -w / 2, -h / 2) };
	convex(p, 4, col);
}
static void ngon(const View *v, int n, float r, int col)        /* the first corner up: the original's flat torus */
{
	V2 p[96];
	int i;
	for (i = 0; i < n; i++) p[i] = at(v, r * sin_(i * 2 * PI / n), r * cos_(i * 2 * PI / n));
	convex(p, n, col);
}
static void round_disc(const View *v, float r, int col) { disc(v->ox, v->oy, r * size(v), col); }
/* a part of a ring, from a to b of a turn, clockwise from the top */
static void arc(const View *v, float r0, float r1, float a, float b, int col)
{
	V2 p[4];
	int i, n = 1 + (int)(fabs_(b - a) * 96);
	for (i = 0; i < n; i++) {
		const float f = (a + (b - a) * i / n) * 2 * PI, g = (a + (b - a) * (i + 1) / n) * 2 * PI;
		p[0] = at(v, r0 * sin_(f), r0 * cos_(f)); p[1] = at(v, r1 * sin_(f), r1 * cos_(f));
		p[2] = at(v, r1 * sin_(g), r1 * cos_(g)); p[3] = at(v, r0 * sin_(g), r0 * cos_(g));
		convex(p, 4, col);
	}
}
/* outlines from src/data.h; their numbers times s are the view's units */
static float shape_width(const s16 *q)
{
	int n, m = 0;
	while ((n = *q++)) for (; n; n--, q += 2) if (q[0] > m) m = q[0];
	return m;
}
static void shape(const View *v, const s16 *q, float s, int col)
{
	static V2 p[256];
	int n, i;
	while ((n = *q++)) {
		for (i = 0; i < n; i++, q += 2) p[i] = at(v, q[0] * s, q[1] * s);
		poly(p, n, col);
	}
}

/* moments of a frame: the original blurs what the camera's movement moves. Here the picture is drawn n times over
   the same span of time, each with a part of the light: moment k has colour WHITE + k */
enum { MOMENTS = 9, WHITE = 1, BLACK = WHITE + NEG, FREE = WHITE + MOMENTS, FIELD, HIDE, OVER, ALPHA, DIM, RAY, RGB };
static float when[MOMENTS];
static s16 part[64];                            /* the light of a colour, of 256 */
static void copies(float *at_, int slot, int n, float t, float half)    /* n moments, and their colours: they add up to one */
{
	int i, was = 0;
	float sum = 0, a = 0;
	for (i = 0; i < n; i++) sum += 1 - .8f * fabs_((2 * i + 1 - n) / (float)n);
	for (i = 0; i < n; i++) {
		int v;
		a += 1 - .8f * fabs_((2 * i + 1 - n) / (float)n);
		v = 4 * round_(64 * a / sum);           /* a multiple of 4: for the small discs, see draw.c */
		at_[i] = t + half * ((2 * i + 1 - n) / (float)n);
		colour(slot + i, v - was, v - was, v - was, v - was);   /* GREY and XOR look at r, but the AMMX loops do all four alike */
		part[slot + i] = v - was; was = v;
	}
}
INLINE int enough(float pixels) { return pixels < 1.5f ? 1 : pixels >= 2 * MOMENTS ? MOMENTS : 1 + (int)(pixels / 2) | 1; }     /* 1, 3 .. 9 */
static int moments(float t, float half, float pixels)           /* pixels: how far things move from -half to half */
{
	const int n = enough(pixels);
	copies(when, WHITE, n, t, half);
	return n;
}
/* where thousands of things move, each by its own way: sets of 1, 3 .. 9 moments; set s, of 2s + 1, starts at s * s */
enum { SETS = MOMENTS / 2 + 1, FINE = 64 - SETS * SETS };       /* their colours: the last ones, over some of RGB + i, which scenes set anew */
static float when_of[SETS * SETS];
static void sets(float t, float half) { int s; for (s = 0; s < SETS; s++) copies(when_of + s * s, FINE + s * s, 2 * s + 1, t, half); }

static void show(int mode, float r, float g, float b, Row *row)
{
	Px bg;
	bg.c[1] = 4096 * r; bg.c[2] = 4096 * g; bg.c[3] = 4096 * b;
	bg.c[0] = mode == GREY || mode == XOR ? bg.c[2] = bg.c[3] = bg.c[1] : 0;
	draw_all(mode, &bg, row);
}
/* the cells of a grid that the screen shows: columns and rows about X, Y, within r */
typedef struct { int c0, c1, r0, r1; } Range;
static Range range(const View *v, float cols, float rows, float sx, float sy, float margin)
{
	const float d = v->xx * v->yy - v->xy * v->yx, mx = W / 2 - v->ox, my = H / 2 - v->oy;
	const float X = (mx * v->yy - my * v->yx) / d, Y = (my * v->xx - mx * v->xy) / d, k = 1 / (d < 0 ? -d : d);
	const float hx = (W / 2 * fabs_(v->yy) + H / 2 * fabs_(v->yx)) * k + margin, hy = (W / 2 * fabs_(v->xy) + H / 2 * fabs_(v->xx)) * k + margin;
	Range o;
	o.c0 = maxf(0, (X - hx) / sx + cols / 2 - .5f); o.c1 = minf((int)cols - 1, (X + hx) / sx + cols / 2 + .5f);
	o.r0 = maxf(0, (Y - hy) / sy + rows / 2 - .5f); o.r1 = minf((int)rows - 1, (Y + hy) / sy + rows / 2 + .5f);
	return o;
}
/* the image op "Blob": 0 inside, 1 outside; x, y: from the image's middle, y down */
static float blob(float x, float y, float radius, float feather)
{
	float d = clampf((sqrt_(x * x + y * y) - radius + feather / 2) / feather, 0, 1);
	return d * d * d * (d * (d * 6 - 15) + 10);
}
static u32 seed;
static float rnd(void) { seed = seed * 1103515245 + 12345; return (seed >> 8 & 0xffff) * (1 / 65536.f); }

/* ------------------------------------------------------------------- solids */
typedef struct { float x, y, z; } V3;
typedef struct { V3 x, y, z, o; } M34;                          /* where the axes and the origin go */
INLINE V3 mul(const M34 *m, float x, float y, float z)
{
	V3 r = { m->o.x + x * m->x.x + y * m->y.x + z * m->z.x, m->o.y + x * m->x.y + y * m->y.y + z * m->z.y, m->o.z + x * m->x.z + y * m->y.z + z * m->z.z };
	return r;
}
static M34 euler(float rx, float ry, float rz)                  /* about z, then x, then y */
{
	const float sx = sin_(rx * RAD), cx = cos_(rx * RAD), sy = sin_(ry * RAD), cy = cos_(ry * RAD), sz = sin_(rz * RAD), cz = cos_(rz * RAD);
	M34 m = { { cz * cy + sz * sx * sy, sz * cx, -cz * sy + sz * sx * cy }, { -sz * cy + cz * sx * sy, cz * cx, sz * sy + cz * sx * cy },
		  { cx * sy, -sx, cx * cy }, { 0, 0, 0 } };
	return m;
}
static M34 look(V3 e, V3 a)                                     /* the camera at e that looks at a */
{
	V3 z = { a.x - e.x, a.y - e.y, a.z - e.z }, x, y;
	float l = 1 / sqrt_(z.x * z.x + z.y * z.y + z.z * z.z);
	M34 m;
	z.x *= l; z.y *= l; z.z *= l;
	l = 1 / sqrt_(z.z * z.z + z.x * z.x);
	x.x = z.z * l; x.y = 0; x.z = -z.x * l;
	y.x = z.y * x.z; y.y = z.z * x.x - z.x * x.z; y.z = -z.y * x.x;
	m.x.x = x.x; m.x.y = y.x; m.x.z = z.x; m.y.x = x.y; m.y.y = y.y; m.y.z = z.y; m.z.x = x.z; m.z.y = y.z; m.z.z = z.z;
	m.o.x = -(e.x * x.x + e.z * x.z); m.o.y = -(e.x * y.x + e.y * y.y + e.z * y.z); m.o.z = -(e.x * z.x + e.y * z.y + e.z * z.z);
	return m;
}
typedef struct { float x, y, z, v; } Corner;
typedef struct { int x, y, z, v; } Spot;                        /* x, y: 256 a pixel, z, v: 65536 = 1 */
/* The striped torus. A pixel is looked up by its place in a stripe, of 1024, and by how many stripes the distance changes over a pixel.
   All these colours have the lowest bit of green, INSIDE, but the background lacks it */
enum { INSIDE = 0x20, TWO = INSIDE * 0x10001, STEEP = 64, FINE_STEPS = 1024 };
static u16 shade[STEEP][1024];
static u8 steep[FINE_STEPS + 1];                                /* the row for so many 1/1024 stripe a pixel; the last one also for more */
INLINE u32 grey565(int v) { return (v & 0xf8) << 8 | (v & 0xfc) << 3 | v >> 3; }
static int wave_[1025];                                         /* sines, 32768 = 1 */
static void shades(void)
{
	int i, k, n = 0;
	for (i = 0; i <= 1024; i++) wave_[i] = round_(32768 * sin_fine(i * (PI / 512)));
	for (i = 0; i < STEEP; i++) {
		const float g = exp_((i - STEEP + 1) * (6.93f / (STEEP - 1)));                  /* 1/1024 to 1 */
		const float slope = 256 / g * (g > .5f ? .25f / g : 1);                         /* finer than the pixels: they fade */
		while (n <= FINE_STEPS && (n < g * (FINE_STEPS * 1.056f) || i == STEEP - 1)) steep[n++] = i;
		for (k = 0; k < 1024; k++) {
			const float at_ = (k + .5f) * (1 / 1024.f), d = at_ < .5f ? .25f - fabs_(at_ - .25f) : fabs_(at_ - .75f) - .25f;   /* from the stripe's side: white, then black */
			shade[i][k] = grey565(128 + (int)clampf(d * slope, -128, 127)) | INSIDE;
		}
	}
}
/* a triangle that faces us, into maps of w x h: near (1/z, the nearest wins) and val. Without near it is a piece of the striped torus
   that lies over what is there, and v counts stripes */
INLINE void solid(s16 *near, s16 *val, int w, int h, const Corner *a, const Corner *b, const Corner *c)
{
	const Corner *t;
	float d, zx, zy, vx, vy;
	int y, y1, mid, part, p, q, dp, dq, x0, dz, dv, dzy, dvy;
	u32 z0, v0;
	s16 *n, *o;
	const u16 *tab = 0;
	d = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
	if (d > -1e-3f) return;
	if (a->y > b->y) { t = a; a = b; b = t; d = -d; }
	if (b->y > c->y) { t = b; b = c; c = t; d = -d; }
	if (a->y > b->y) { t = a; a = b; b = t; d = -d; }
	d = 1 / d;                              /* over 0: b is right of the line from a to c */
	zx = ((b->z - a->z) * (c->y - a->y) - (c->z - a->z) * (b->y - a->y)) * d; zy = ((c->z - a->z) * (b->x - a->x) - (b->z - a->z) * (c->x - a->x)) * d;
	vx = ((b->v - a->v) * (c->y - a->y) - (c->v - a->v) * (b->y - a->y)) * d; vy = ((c->v - a->v) * (b->x - a->x) - (b->v - a->v) * (c->x - a->x)) * d;
	y = a->y < 0 ? 0 : (int)(a->y + .5f); y1 = c->y > h ? h : (int)(c->y + .5f);
	if (y >= y1) return;
	/* from row to row in whole numbers, 65536 = 1; what overflows comes back */
	#define FIXED(f) ((int)(clampf(f, -30000, 30000) * 65536))
	#define SIDE(x_, dx_, p, q) { const float k_ = ((q)->x - (p)->x) / ((q)->y - (p)->y); dx_ = FIXED(k_); x_ = FIXED((p)->x + (y + .5f - (p)->y) * k_); }
	#define TURNS(f) ({ float f_ = f; if (fabs_(f_) >= .5f) f_ -= round_(f_); (int)(f_ * 4294967040.f); })    /* 2^32 = a stripe: whole ones drop out */
	x0 = a->x;
	if (near) {
		dz = FIXED(zx); dv = FIXED(vx); dzy = FIXED(zy); dvy = FIXED(vy);
		z0 = FIXED(a->z + (x0 + .5f - a->x) * zx + (y + .5f - a->y) * zy); v0 = FIXED(a->v + (x0 + .5f - a->x) * vx + (y + .5f - a->y) * vy);
	} else {
		dz = dzy = z0 = 0; dv = TURNS(vx); dvy = TURNS(vy);
		v0 = (u32)(int)((a->v + (x0 + .5f - a->x) * vx + (y + .5f - a->y) * vy) * 65536) << 16;
		tab = shade[steep[(int)(minf(fabs_(vx) + fabs_(vy), 1) * FINE_STEPS)]];
	}
	SIDE(p, dp, a, c)
	mid = b->y + .5f; if (mid > y1) mid = y1;
	n = near ? near + y * w : 0; o = val + y * w;
	for (part = 0; part < 2; part++) {
		const int end = part ? y1 : mid;
		if (y >= end) continue;
		if (part) SIDE(q, dq, b, c) else SIDE(q, dq, a, b)
		for (; y < end; y++, p = (u32)p + dp, q = (u32)q + dq, z0 += dzy, v0 += dvy, n += near ? w : 0, o += w) {
			const int l = d > 0 ? p : q, r = d > 0 ? q : p;
			const int more = near ? 0 : 1024;       /* the small ones beside it round otherwise: no gaps */
			int x = l + 32768 - more >> 16, x1 = r + 32768 + more >> 16;
			u32 z, v;
			s16 *i, *j;
			if (x < 0) x = 0; if (x1 > w) x1 = w;
			if (x >= x1) continue;
			v = v0 + (u32)(x - x0) * dv; j = o + x; x1 -= x;
			if (!near) { for (; x1; x1--, v += dv) *j++ = tab[v >> 22]; continue; }
			z = z0 + (u32)(x - x0) * dz; i = n + x;
			for (; x1; x1--, i++, j++, z += dz, v += dv) if ((s16)(z >> 16) > *i) { *i = z >> 16; *j = v >> 16; }
		}
	}
}
static s16 *near, *val;                                         /* MAP x MAP; val is as large as a picture, for the triangles too */
static s16 *strip;                                              /* the lines top_ to end_ of the striped torus: they stay in the data cache */
static int top_, end_;
static void clear(s16 *p, int n) { u32 *q = (u32 *)p; for (n /= 8; n; n--) { *q++ = 0; *q++ = 0; *q++ = 0; *q++ = 0; } }

/* the few large triangles, on their own: or each small one would save the registers that this takes */
static __attribute__((noinline)) void large(const Spot *a, const Spot *b, const Spot *c)
{
	const Corner f[3] = { { a->x / 256.f, a->y / 256.f - top_, 0, a->v / 65536.f }, { b->x / 256.f, b->y / 256.f - top_, 0, b->v / 65536.f }, { c->x / 256.f, c->y / 256.f - top_, 0, c->v / 65536.f } };
	solid(0, strip, W, end_ - top_, f, f + 1, f + 2);
}
/* n pixels of stripes, v on by dv for each. The table's places are worked out two ahead: used at once, each would wait for its shift */
INLINE void stripes_(s16 *j, int n, u32 v, u32 dv, const u16 *tab)
{
#ifndef HOST
	u32 a, b, v1 = v + dv;
	const u32 dv2 = 2 * dv;
	for (; n > 1; n -= 2) __asm__ volatile("move.l %1,%3\n move.l %2,%4\n lsr.l %7,%3\n lsr.l %7,%4\n add.l %5,%1\n add.l %5,%2\n"
		" move.w (%6,%3.l*2),(%0)+\n move.w (%6,%4.l*2),(%0)+" : "+a"(j), "+d"(v), "+d"(v1), "=&d"(a), "=&d"(b) : "r"(dv2), "a"(tab), "d"(22) : "cc", "memory");
#endif
	for (; n; n--, v += dv) *j++ = tab[v >> 22];
}
/* solid() of the striped torus for a small triangle, in whole numbers but for the slope of v: thousands of them in a picture */
static void stripe(const Spot *a, const Spot *b, const Spot *c)
{
	enum { LARGE = 64 << 8 };
	const Spot *t;
	int bx = b->x - a->x, by = b->y - a->y, cx = c->x - a->x, cy = c->y - a->y;
	int d, y, y1, mid, part, p, q, dp, dq, vb, vc, dv, dvy, x0, slope;
	const u16 *tab;
	u32 v0;
	s16 *o;
	float k;
	#define FAR_(n) ((u32)((n) + LARGE) >= 2 * LARGE)
	if (FAR_(bx) | FAR_(by) | FAR_(cx) | FAR_(cy)) {
		large(a, b, c); return;
	}
	d = bx * cy - cx * by;
	if (d > -65) return;
	if (a->y > b->y) { t = a; a = b; b = t; d = -d; }
	if (b->y > c->y) { t = b; b = c; c = t; d = -d; }
	if (a->y > b->y) { t = a; a = b; b = t; d = -d; }
	y = a->y + 128 >> 8; if (y < top_) y = top_;
	y1 = c->y + 128 >> 8; if (y1 > end_) y1 = end_;
	if (y >= y1) return;
	bx = b->x - a->x; by = b->y - a->y; cx = c->x - a->x; cy = c->y - a->y;
	vb = b->v - a->v >> 4; vc = c->v - a->v >> 4;
	k = (float)(1 << 20) / d;                                               /* v a pixel, 2^24 = 1 */
	dv = (int)((vb * cy - vc * by) * k); dvy = (int)((vc * bx - vb * cx) * k);
	slope = ((dv < 0 ? 0u - dv : dv) >> 1) + ((dvy < 0 ? 0u - dvy : dvy) >> 1) >> 13;    /* a sliver's slope can be the largest there is */
	tab = shade[steep[slope > FINE_STEPS ? FINE_STEPS : slope]];
	x0 = a->x >> 8;
	v0 = ((u32)a->v << 16) + (u32)dv * (x0 * 256 + 128 - a->x) + (u32)dvy * (y * 256 + 128 - a->y);
	dv = (u32)dv << 8; dvy = (u32)dvy << 8;                                 /* 2^32 = 1: whole stripes drop out */
	/* a side's place at the middle of row y, and its step, 65536 a pixel */
	#define SIDE_(x_, dx_, p, q) { const int k_ = ((q)->x - (p)->x) * 32768 / ((q)->y - (p)->y); dx_ = 2 * k_; x_ = (p)->x * 256 + ((y * 256 + 128 - (p)->y) * k_ >> 7); }
	SIDE_(p, dp, a, c)
	mid = b->y + 128 >> 8; if (mid > y1) mid = y1;
	o = strip + (y - top_) * W;
	for (part = 0; part < 2; part++) {
		const int end = part ? y1 : mid;
		if (y >= end) continue;
		if (part) SIDE_(q, dq, b, c) else SIDE_(q, dq, a, b)
		for (; y < end; y++, p += dp, q += dq, v0 += dvy, o += W) {
			int x = (d > 0 ? p : q) + 32768 >> 16, x1 = (d > 0 ? q : p) + 32768 >> 16;
			u32 v;
			s16 *j;
			if (x < 0) x = 0; if (x1 > W) x1 = W;
			if (x >= x1) continue;
			v = v0 + (u32)(x - x0) * dv; j = o + x;
			stripes_(j, x1 - x, v, dv, tab);
		}
	}
}

INLINE int turned(u32 a) { const int *w = wave_ + (a >> 22); return w[0] + ((w[1] - w[0]) * (int)(a >> 14 & 255) >> 8); }
/* The sunflower's triangles and the dots: small, black, and as black where they overlap. So no edges and no sums over a line: from the
   place comes how much of a pixel one covers, 8 pixels at a time, and that goes off a band of brightness, a byte a pixel */
enum { BAND_H = 16, MARGIN = 8, SHIFT = 256, FINE_XY = 5, MAXTRI = 36000 };        /* MARGIN: pixels left and right of the screen; x, y are kept as 1/32, plus SHIFT */
typedef struct { u16 x, y, r, turn, next, light; } Tri;
static Tri *tris;
static int ntri;
static u16 tri_head[MAXH / BAND_H + 1];
static u8 *lit;                                                 /* the band */
static u8 lit_marks[MAXW / 8 + 4] __attribute__((aligned(4)));
INLINE void tri_put(int x, int y, int r, u32 turn_, int light)  /* the middle, 1 << FX a pixel; r: 256 a pixel */
{
	const int top = (y >> 4) - r;
	Tri *const p = tris + ntri + 1;
	if (x + (r << 4) < 0 || x - (r << 4) >= W << FX || top >= H << 8 || (y >> 4) + r < 0) return;
	if (ntri == MAXTRI) { draw_lost++; return; }
	p->x = (x >> FX - FINE_XY) + (SHIFT << FINE_XY); p->y = (y >> FX - FINE_XY) + (SHIFT << FINE_XY); p->r = r; p->turn = turn_ >> 16; p->light = light;
	{ u16 *const h = tri_head + (top < 0 ? 0 : top / (256 * BAND_H)); p->next = *h; *h = ++ntri; }
}
/* triangles: from the distances to the three sides (8.8 fixed point). It is an edge's width off at the corners only */
static void tri_rows(const struct am_tri *t, u8 *p, int rows, int cells, int stride)
{
	int x, y, i;
	for (y = 0; y < rows; y++, p += stride) for (x = 0; x < 8 * cells; x++) {
		int v = 0;
		for (i = 0; i < 3; i++) { const s16 d = t->v[i] + x * t->dx[i] + y * t->dy[i], most = i ? t->one : -t->one; v += d < most ? d : most; }
		v = (s16)v * t->light >> 8; v = p[x] - (v < 0 ? 0 : v > 255 ? 255 : v); p[x] = v < 0 ? 0 : v;
	}
}
#ifdef __mc68000__
#define TRI_ROWS (ammx ? am_tri : tri_rows)
#else
#define TRI_ROWS tri_rows
#endif
#define LEAST(a, b, c) ({ const int a_ = a, b_ = b, c_ = c, d_ = a_ < b_ ? a_ : b_; d_ < c_ ? d_ : c_; })
#define MOST(a, b, c) (-LEAST(-(a), -(b), -(c)))
static void tri_band(int b)
{
	enum { WIDE = 5 };                      /* cells of 8 pixels */
	const int stride = W + 2 * MARGIN;
	/* of the last triangle; the copies of one follow each other. To the corners, 32768 = 1: each looks away from a side; and the box */
	int ux[3] = { 0 }, uy[3] = { 0 }, left_ = 0, right_ = 0, top = 0, bottom = 0, half = 0, few = 0;
	u32 was = 0;
	int n = tri_head[b], i;
	struct am_tri t = { 0 };
	tri_head[b] = 0;
	while (n) {
		Tri *const p = tris + n;
		const int r = p->r, cx = (p->x << 8 - FINE_XY) - (SHIFT << 8), cy = (p->y << 8 - FINE_XY) - (SHIFT << 8), next = p->next;
		int y0, y1, x0, x1, px, py, cells;
		if (((u32)p->turn << 16 | r) != was) {
			const u32 a = (u32)p->turn << 16;
			was = a | r;
			ux[0] = -turned(a); uy[0] = -turned(a + (1u << 30));
			ux[1] = -(ux[0] >> 1) - (28378 * uy[0] >> 15); uy[1] = -(uy[0] >> 1) + (28378 * ux[0] >> 15);
			ux[2] = -ux[0] - ux[1]; uy[2] = -uy[0] - uy[1];
			left_ = LEAST(ux[0], ux[1], ux[2]) * r >> 15; right_ = MOST(ux[0], ux[1], ux[2]) * r >> 15;
			top = LEAST(uy[0], uy[1], uy[2]) * r >> 15; bottom = MOST(uy[0], uy[1], uy[2]) * r >> 15;
			half = (r >> 1) + 2048 / (r + 64) + 128;        /* small ones a little larger: their corners are cut */
			few = r < 28 << 8 ? 0 : r < 56 << 8 ? 1 : 2;    /* large ones in halves and quarters, to stay within 16 bits */
			for (i = 0; i < 3; i++) { t.dx[i] = ux[i] + (64 << few) >> 7 + few; t.dy[i] = uy[i] + (64 << few) >> 7 + few; }
			t.one = 256 >> few;
		}
		y0 = cy + top >> 8; y1 = (cy + bottom >> 8) + 1;
		if (y1 > (b + 1) * BAND_H) {
			if ((b + 1) * BAND_H < H) { p->next = tri_head[b + 1]; tri_head[b + 1] = n; }
			y1 = (b + 1) * BAND_H;
		}
		n = next;
		if (y0 < b * BAND_H) y0 = b * BAND_H;
		x0 = cx + left_ >> 8; x1 = cx + right_ >> 8;
		if (x0 < -MARGIN) x0 = -MARGIN;
		if (x1 >= W) x1 = W - 1;
		if (y0 >= y1 || x0 > x1) continue;
		px = x0 * 256 + 128 - cx; py = y0 * 256 + 128 - cy;
		t.v[0] = (px * ux[0] + py * uy[0] >> 15) + half - 512 >> few;
		t.v[1] = (px * ux[1] + py * uy[1] >> 15) + half >> few;
		t.v[2] = (px * ux[2] + py * uy[2] >> 15) + half >> few;
		t.light = p->light << few;
		cells = (x1 - x0 >> 3) + 1;
		for (i = x0 + MARGIN >> 3; i <= x0 + MARGIN + 8 * cells - 1 >> 3; i++) lit_marks[i] = 1;
		if (cells < WIDE) { TRI_ROWS(&t, lit + MARGIN + (y0 & BAND_H - 1) * stride + x0, y1 - y0, cells, stride); continue; }
		/* a wide one 4 lines at a time, and without what is left and right of it: half of its box. A pixel gets something only where all
		   three distances (the first without its 2 * one) are over 0 */
		for (; y0 < y1; y0 += 4) {
			const int rows = y1 - y0 < 4 ? y1 - y0 : 4;
			int c0 = 0, c1 = cells - 1;
			struct am_tri u = t;
			for (i = 0; i < 3; i++) {
				const int dx = t.dx[i], most = t.v[i] + (i ? 0 : 2 * t.one) + (t.dy[i] > 0 ? (rows - 1) * t.dy[i] : 0);
				t.v[i] += 4 * t.dy[i];
				if (dx > 0) { if (most <= 0) { const int c = -most / dx >> 3; if (c > c0) c0 = c; } }
				else if (most <= 0) c1 = -1;
				else if (dx < 0) { const int c = most / -dx >> 3; if (c < c1) c1 = c; }
			}
			if (c0 > c1) continue;
			for (i = 0; i < 3; i++) u.v[i] += 8 * c0 * u.dx[i];
			TRI_ROWS(&u, lit + MARGIN + (y0 & BAND_H - 1) * stride + x0 + 8 * c0, rows, c1 - c0 + 1, stride);
		}
	}
}
/* dots: 1/2 + (r r - d d) / 2 r at a distance d, 256 = 1 pixel: all of it a pixel's width further in, none further out, and the area is
   right. d d / 2 r is the sum of two squares: of x and y times 256 / sqrt(2 r). A pale dot has its light in that scale */
static u16 rate[4096], pale[257];                               /* by r / 16: 256 times that; the square root of a light, 256 = 1 */
INLINE void dot_put(int x, int y, int r, int light)             /* as tri_put() */
{
	enum { LEAST_R = 154 };
	int n;
	if (r < LEAST_R) { light = light * r * r / (LEAST_R * LEAST_R); r = LEAST_R; if (!light) return; }      /* less than a pixel: a paler one */
	if (r * light < 7 << 20) tri_put(x, y, r, 0, light);
	else for (light >>= 2, n = 4; n; n--) tri_put(x, y, r, 0, light);       /* four pale ones, to stay within 16 bits */
}
static void dot_rows(const struct am_dot *t, u8 *p, int rows, int cells, int stride)
{
	int x, y;
	for (y = 0; y < rows; y++, p += stride) {
		const s16 v = t->y + y * t->step, most = t->middle - (v * v >> 16);
		for (x = 0; x < 8 * cells; x++) {
			const s16 u = t->x + x * t->step;
			int d = most - (u * u >> 16);
			d = d < t->light ? d : t->light; d = p[x] - (d < 0 ? 0 : d > 255 ? 255 : d); p[x] = d < 0 ? 0 : d;
		}
	}
}
#ifdef __mc68000__
#define DOT_ROWS (ammx ? am_dot : dot_rows)
#else
#define DOT_ROWS dot_rows
#endif
static void dot_band(int b)
{
	const int stride = W + 2 * MARGIN, from = b * BAND_H, till = from + BAND_H;
	int n = tri_head[b], i;
	tri_head[b] = 0;
	while (n) {
		Tri *const p = tris + n;
		const int r = p->r, cx = (p->x << 8 - FINE_XY) - (SHIFT << 8), cy = (p->y << 8 - FINE_XY) - (SHIFT << 8);
		const int k = rate[r >> 4] * pale[p->light] + 128 >> 8;
		int y0 = cy - r >> 8, y1 = (cy + r - 1 >> 8) + 1, x0 = cx - r >> 8, x1 = cx + r - 1 >> 8, cells;
		struct am_dot t;
		n = p->next;
		if (y1 > till) {
			if (till < H) { p->next = tri_head[b + 1]; tri_head[b + 1] = p - tris; }
			y1 = till;
		}
		if (y0 < from) y0 = from;
		if (x0 < -MARGIN) x0 = -MARGIN;
		if (x1 >= W) x1 = W - 1;
		if (y0 >= y1 || x0 > x1) continue;
		t.x = (x0 * 256 + 128 - cx) * k >> 8; t.y = (y0 * 256 + 128 - cy) * k >> 8; t.step = k;
		t.middle = (128 + (r >> 1)) * p->light >> 8; t.light = p->light;
		cells = (x1 - x0 >> 3) + 1;
		for (i = x0 + MARGIN >> 3; i <= x0 + MARGIN + 8 * cells - 1 >> 3; i++) lit_marks[i] = 1;
		DOT_ROWS(&t, lit + MARGIN + (y0 & BAND_H - 1) * stride + x0, y1 - y0, cells, stride);
	}
}
static Row *lit_row;
static void (*lit_shapes)(int b);
static void lit_start(void (*shapes)(int), Row *row)            /* a white picture for tri_put() or dot_put(); in val */
{
	int i;
	lit = (u8 *)val; tris = (Tri *)(lit + 24576); ntri = 0; lit_row = row; lit_shapes = shapes;
	for (i = 0; i < BAND_H * (W + 2 * MARGIN); i++) lit[i] = 255;
}
static void light_band(int b)                                   /* the shapes of a band, and out with it */
{
	int x, y;
	lit_shapes(b);
	for (y = 0; y < BAND_H && b * BAND_H + y < H; y++) {
		u8 *const p = lit + MARGIN + y * (W + 2 * MARGIN);
#ifdef __mc68000__
		if (ammx) am_light(p, lit_marks + MARGIN / 8, draw_line, W / 8); else
#endif
		for (x = 0; x < W; x += 2) { draw_line[x >> 1] = grey565(p[x]) << 16 | grey565(p[x + 1]); p[x] = p[x + 1] = 255; }
		lit_row(b * BAND_H + y, draw_line);
	}
	for (x = 0; x < W / 8 + 2; x++) lit_marks[x] = 0;
}
static void light_all(void)
{
	int b;
#ifdef BENCH
	stamp();
#endif
	for (b = 0; b * BAND_H < H; b++) light_band(b);
}
/* behind the triangles a picture of the usual kind, not only white */
static void behind_row(int y, const u32 *l)
{
	u8 *p = lit + MARGIN + (y & BAND_H - 1) * (W + 2 * MARGIN);
	int x;
	for (x = W / 2; x; x--, l++) { *p++ = (*l >> 21 & 63) * 255 / 63; *p++ = (*l >> 5 & 63) * 255 / 63; }
	if ((y & BAND_H - 1) == BAND_H - 1 || y == H - 1) { for (x = 0; x < W / 8 + 2; x++) lit_marks[x] = 1; light_band(y / BAND_H); }
}
/* the many dots of a grid: each gets the moments its own movement needs, small ones fewer: nobody sees the steps */
typedef struct { u32 ox, oy, xx, xy, yx, yy, s; } Cells;                /* a view by columns and rows, 4096 a pixel; s: a column's width, 256 a pixel */
typedef struct { View from, to; Cells g[SETS * SETS]; int col, still, lit; } Blur;    /* col: of the first moment; still: there is only that one; lit: by dot_put() */
static void blur_cells(Blur *b, const View *v, int step, float x, float y, float w, float h)    /* x, y: of dot 0, 0 */
{
	Cells *g = b->g;
	int i;
	for (i = 0; i < SETS * SETS; i++, g++, v += step) {
		const V2 o = at(v, x, y);
		g->ox = (int)(o.x * 4096); g->oy = (int)(o.y * 4096);
		g->xx = (int)(v->xx * w * 4096); g->xy = (int)(v->xy * w * 4096); g->yx = (int)(v->yx * h * 4096); g->yy = (int)(v->yy * h * 4096);
		g->s = size(v) * w * 256;
	}
}
static Range blur_range(const Blur *b, float cols, float rows, float w, float h, float margin)
{
	Range g = range(&b->from, cols, rows, w, h, margin);
	const Range o = range(&b->to, cols, rows, w, h, margin);
	if (o.r0 < g.r0) g.r0 = o.r0;
	if (o.c0 < g.c0) g.c0 = o.c0;
	if (o.r1 > g.r1) g.r1 = o.r1;
	if (o.c1 > g.c1) g.c1 = o.c1;
	return g;
}
static void blur_dot(const Blur *b, int c, int r, u32 q)        /* q: the radius, 4096 = the width of a column; 8 of them at most */
{
	enum { LAST = SETS * SETS - 1, FIRST = LAST - 2 * (SETS - 1) };
	const Cells *g = b->g;
	const int size_ = q * g->s >> 8, grow = b->lit ? 0 : 1509950 / (u32)(size_ + 819);   /* as in disc() */
	int dx, dy, way, e, i;
	if (size_ < 205) return;
	if (b->still) {
		const int x = g->ox + c * g->xx + r * g->yx, y = g->oy + c * g->xy + r * g->yy;
		if (b->lit) dot_put(x, y, size_ >> FX - 8, 256); else disc_fixed(x, y, size_ + grow, b->col);
		return;
	}
	dx = g[LAST].ox - g[FIRST].ox + c * (g[LAST].xx - g[FIRST].xx) + r * (g[LAST].yx - g[FIRST].yx);
	dy = g[LAST].oy - g[FIRST].oy + c * (g[LAST].xy - g[FIRST].xy) + r * (g[LAST].yy - g[FIRST].yy);
	way = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
	if (way > size_ + (size_ >> 1)) way = size_ + (size_ >> 1);
	way >>= 11;                                     /* half pixels */
	e = way < 3 ? 1 : way >= 4 * MOMENTS ? MOMENTS : 1 + (way >> 2) | 1;     /* as enough() */
	i = (e >> 1) * (e >> 1);
	for (g += i; e; e--, i++, g++) {
		const int x = g->ox + c * g->xx + r * g->yx, y = g->oy + c * g->xy + r * g->yy, s = q * g->s >> 8;
		if (b->lit) dot_put(x, y, s >> FX - 8, part[FINE + i]); else disc_fixed(x, y, s + grow, b->col + i);
	}
}
/* the grey picture that the halftone shows: a lit torus, seen from its own camera */
enum { MAP = 128 };
static void torus_map(float t)
{
	static Corner g[2][29];
	static const V3 lamp[2] = { { -5, 13.7f, -9.7f }, { 26.5f, -41.2f, 25.3f } };
	const V3 eye = { 0, 0, -10.12f }, to = { -10.85f, -3.526f, 81.59f };
	M34 m = euler(C(ht_rx), C(ht_ry), C(ht_rz)), cam = look(eye, to);
	int i, j, k;
	m.o.x = -1.44f; m.o.y = -.46f;
	clear(near, MAP * MAP); clear(val, MAP * MAP);
	for (i = 0; i <= 36; i++) {
		const float a = i * (2 * PI / 36), sa = sin_(a), ca = cos_(a);
		Corner *q = g[i & 1], *o = g[~i & 1];
		for (j = 0; j <= 16; j++) {
			const float b = j * (2 * PI / 16), sb = sin_(b), cb = cos_(b);
			const V3 p = mul(&m, sa * (2 + sb), ca * (2 + sb), cb), s = mul(&cam, p.x, p.y, p.z);
			V3 n = mul(&m, sa * sb, ca * sb, cb);
			float l = 0, f = MAP / 2 * COT / s.z;
			n.x -= m.o.x; n.y -= m.o.y;
			for (k = 0; k < 2; k++) {
				const V3 d = { lamp[k].x - p.x, lamp[k].y - p.y, lamp[k].z - p.z };
				l += maxf(0, (d.x * n.x + d.y * n.y + d.z * n.z) / sqrt_(d.x * d.x + d.y * d.y + d.z * d.z));
			}
			q[j].x = MAP / 2 + s.x * f; q[j].y = MAP / 2 - s.y * f; q[j].z = 1e5f / s.z; q[j].v = 1 + 4096 * minf(l, 1.f);
			if (i && j) { solid(near, val, MAP, MAP, q + j, q + j - 1, o + j); solid(near, val, MAP, MAP, q + j - 1, o + j - 1, o + j); }
		}
	}
}
/* it turns from 30.39 to 36.71 s only: a map for each 1/15 s, kept, 255 = light */
enum { MAPS = 96 };
static u8 *maps, made[MAPS];
static const u8 *map_near(float t)
{
	const int n = clampf((t - 30.391136f) * 15 + .5f, 0, MAPS - 1);
	u8 *const m = maps + n * (MAP * MAP);
	int i;
	if (!made[n]) {
		torus_map(30.391136f + n * (1 / 15.f)); made[n] = 1;
		for (i = 0; i < MAP * MAP; i++) m[i] = val[i] * 255 + 2048 >> 12;
	}
	return m;
}
void show_ahead(void) { int i; for (i = 0; i < MAPS; i++) map_near(30.4f + i * (1 / 15.f)); }
/* the big halftone: dots of 9.5 or more, less where the torus is light */
#define COLS 170.9f
#define ROWS 99.f
#define COL_W 20.15f
#define ROW_H 34.83f
static void big_cells(Blur *b, const View *v, int step) { blur_cells(b, v, step, (.5f - COLS / 2) * COL_W, (.5f - ROWS / 2) * ROW_H, COL_W, ROW_H); }
static void halftone(const Blur *b, float sx, const u8 *map_)
{
	enum { ONE = 65536, PER_COL = (int)(MAP / COLS * ONE), PER_ROW = (int)(MAP / ROWS * ONE), LAST = (MAP - 1) * ONE,
	       FIRST_COL = (int)((MAP / 2 - .5f - (COLS / 2 - .5f) * MAP / COLS) * ONE), FIRST_ROW = (int)((MAP / 2 - .5f + (ROWS / 2 - .5f) * MAP / ROWS) * ONE) };
	const Range g = blur_range(b, COLS, ROWS, COL_W, ROW_H, 2 * sx + 1);
	const int full = 2 * sx * (4096 / COL_W * 4096 / 4080) + .5f;
	int c, r;
	for (r = g.r0; r <= g.r1; r++) for (c = g.c0 + ((g.c0 ^ r) & 1); c <= g.c1; c += 2) {
		const int mx = FIRST_COL + c * PER_COL, my = FIRST_ROW - r * PER_ROW;   /* the dot's place on the map */
		int s = 0;
		if (mx > 0 && my > 0 && mx < LAST && my < LAST) {
			const u8 *q = map_ + (my >> 16) * MAP + (mx >> 16);
			const int fx = mx >> 8 & 255, fy = my >> 8 & 255, a = (q[0] << 8) + (q[1] - q[0]) * fx, d = (q[MAP] << 8) + (q[MAP + 1] - q[MAP]) * fx;
			s = (a << 8) + (d - a) * fy >> 12;
		}
		if (s < 4080) blur_dot(b, c, r, full * (4080 - s) + 2048 >> 12);
	}
}

/* ------------------------------------------------------- 0:00 squares, words, pacmen, dots */
static View first_cam(float t) { return view(-C(in_z), C(in_roll), C(in_x), C(in_y)); }
static int cam_moments(float t, float half)
{
	const View a = first_cam(t - half), b = first_cam(t + half);
	const V2 p = at(&a, 0, 0), q = at(&b, 0, 0);
	const float dx = q.x - p.x, dy = q.y - p.y, s = size(&b) / size(&a), r = 367;
	float d = maxf(fabs_(dx), fabs_(dy)) + r * maxf(s - 1, 1 / s - 1);
	const float turned = (a.xx * b.xy - a.xy * b.xx) / (size(&a) * size(&b));
	return moments(t, half, d + r * fabs_(turned));
}
static void squares(const View *v, float cols, float rows, float space, float w, float h, float up, float deg, int col)
{
	const Range g = range(v, cols, rows, space, space, maxf(w, h) + up);
	int c, r;
	if (w <= 0 || h <= 0) return;
	for (r = g.r0; r <= g.r1; r++) for (c = g.c0 + ((g.c0 ^ r) & 1); c <= g.c1; c += 2) {
		const View o = turn(v, (c - cols / 2 + .5f) * space, (r - rows / 2 + .5f) * space + up, 1, 1, deg);
		box(&o, w, h, col);
	}
}
static void word(const s16 *q, float x, float y, float z, float light)
{
	View v = view(2.415f + z, 0, 0, 0);
	if (light <= 0) return;
	{ const int l = 256 * light; colour(FREE, l, l, l, l); }
	v = turn(&v, x, y, 1, 1, 0);
	shape(&v, q, .01f / 200, FREE);
}
static void scene_squares(float t, Row *row)                    /* 0 - 26.67 */
{
	const int n = cam_moments(t, .035f);
	int i, c, r;
	for (i = 0; i < n; i++) {
		View v = first_cam(when[i]);
		if (t < 21.88235f) squares(&v, 100, C(in_rows), C(in_space), C(in_sx), C(in_sy), 0, 0, WHITE + i);
		else {
			const float s = C(sq_s), big = C(sq_big), arc_ = C(pac_arc) / 360, w = C(sq_w);
			if (t < 24.3f) squares(&v, 100, 100, 1, s, s, 0, C(sq_rot), WHITE + i);
			if (w > 0) box(&v, w, w, WHITE + i);
			box(&v, big, big, WHITE + i);
			if (arc_ > 0) for (r = 0; r < 20; r++) for (c = 0; c < 20; c++) {
				const float x = c - 9.25f, y = r - 9.25f, rad = .4124f * C(pac_s);
				const V2 m = at(&v, x, y);
				const float edge = rad * size(&v);
				if (m.x < -edge || m.y < -edge || m.x > W + edge || m.y > H + edge) continue;
				if (arc_ >= 1) disc(m.x, m.y, edge, BLACK + i);
				else {
					V2 p[34];
					const int k = 2 + (int)(30 * arc_);
					const float a0 = (45 + 90 * ("\1\0\1\0\0\1\3\2"[(c * 7 + r * 13 + c * r * 5) & 7]) - C(pac_rot)) * RAD + PI / 2;
					int j;
					p[0] = m;
					for (j = 0; j < k; j++) { const float a = a0 + arc_ * 2 * PI * j / (k - 1); p[j + 1] = at(&v, x + rad * sin_(a), y + rad * cos_(a)); }
					poly(p, k + 1, BLACK + i);
				}
			}
		}
	}
	if (t < 11) {
		word(s_hoffman, -.344f, .041f - .048f, .18f, C(txt_a)); word(s_pixtur, .063f, .041f, .18f, C(txt_b));
		word(s_still, -.185f, -.09f, 0, C(txt_c)); word(s_title, .061f, -.094f, .01f, C(txt_d));
	}
	show(XOR, 0, 0, 0, row);
}
static void scene_dots(float t, Row *row)                       /* 26.67 - 31.62: dots, and what they are part of */
{
	const float half = t < 30.87f ? .035f : 0;              /* the original's blur stops there */
	const int n = cam_moments(t, half);
	const float s = 2 * C(rd_s), d = C(rd_d), ga = C(rd_ga), gb = C(rd_gb), radius = C(rd_blob), feather = C(rd_feather), big = C(ht_s0x);
	View v[SETS * SETS];
	Blur b;
	int i, c, r;
	const u8 *const map_ = big > 0 ? map_near(t) : 0;
	if (!rate[0]) { for (i = 0; i < 4096; i++) rate[i] = 65536 / sqrt_(2 * (16 * i + 8)); for (i = 0; i <= 256; i++) pale[i] = 16 * sqrt_(i) + .5f; }
	lit_start(dot_band, row);
	sets(t, half); b.still = half == 0; b.lit = 1;
	b.from = first_cam(when[0]); b.to = first_cam(when[n - 1]);
	for (i = 0; i < SETS * SETS; i++) v[i] = first_cam(when_of[i]);
	if (s > 0) {
		static u16 m[2 * 99 * 99 / 16 + 1];           /* a dot's size, by the square of its distance to the middle */
		const Range g = blur_range(&b, 100, 100, 1, 1, 1);
		for (i = 0; i < 2 * 99 * 99 / 16 + 1; i++) {
			const float far_ = sqrt_(4 * i + 2) * .01f, q = 2 * far_;
			float a = 0;
			if (q < ga) a = q / ga; else if (q < ga + gb) a = 1 - (q - ga) / gb;
			m[i] = 4096 * maxf(0, s * (1 - d * .2941f * blob(far_, 0, radius, feather) * (1 - a))) + .5f;
		}
		blur_cells(&b, v, 1, -49.25f, -49.25f, 1, 1);
		for (r = g.r0; r <= g.r1; r++) for (c = g.c0; c <= g.c1; c++) {
			const int x = 2 * c - 99, y = 2 * r - 99;
			blur_dot(&b, c, r, m[x * x + y * y >> 4]);
		}
	}
	if (big > 0) { big_cells(&b, v, 1); halftone(&b, big, map_); }
	light_all();
}

/* ------------------------------------------------------------------ 0:31 lace, cubes, triangles */
static void scene_lace(float t, Row *row)                       /* 31.62 - 39.26 */
{
	const View v = view(-C(iso_z), 120, 0, 0);
	const float s = C(iso_s) + C(iso_beat), wipe = C(iso_wipe);
	Blur b;
	draw_thin();
	colour(WHITE, 0, 256, 0, 0); colour(HIDE, 0, 0, 256, 0);
	b.from = b.to = v; b.col = WHITE; b.still = 1; b.lit = 0; big_cells(&b, &v, 0);
	halftone(&b, s, map_near(t));
	if (wipe > 0) box(&v, 440.6f * 4.19f, 288.9f * wipe, HIDE);
	show(MASKED, 1, 0, 0, row);
}

/* ------------------------------------------------------------- 0:45 the eye and the triangles */
static void layers(void)
{
	colour(ALPHA, 256, 0, 0, 0); colour(FIELD, 0, 256, 0, 0); colour(HIDE, 0, 0, 256, 0); colour(OVER, 0, 0, 0, 256);
	colour(RAY, 0, 128, 0, 0); colour(DIM, 0, 0, 0, 100);
}
static View eye_view(float s, float y)                          /* its field of view is 58 degrees */
{
	const View v = view(18.62f * .55430905f / .41421356f, 0, 0, 0);
	return turn(&v, 0, y, s, s, 0);
}
static void eye_shapes(float t)  /* the scene TriangleCircle */
{
	const float s = C(tc_s), grow = C(tc_grow), hole = C(tc_hole), ring = C(tc_ring);
	View b, v, w;
	int i;
	if (s <= 0) return;
	b = eye_view(s, C(tc_y));
	v = turn(&b, 0, 0, grow, grow, C(tc_spin));
	if (grow > .001f) {
		for (i = 0; i < 40; i++) {
			V2 p[4];
			const float px = .55f / size(&v);               /* a wire frame: lines of a pixel */
			w = turn(&v, 0, 0, 1, 1, 9 * i);
			p[0] = at(&w, -px, 2.565f); p[1] = at(&w, -px, 14.515f); p[2] = at(&w, px, 14.515f); p[3] = at(&w, px, 2.565f);
			convex(p, 4, RAY);
			w = turn(&v, 0, 0, 1, 1, 9 * i + 4.5f);
			p[0] = at(&w, -px, 5.08f); p[1] = at(&w, -px, 28.7f); p[2] = at(&w, px, 28.7f); p[3] = at(&w, px, 5.08f);
			convex(p, 4, RAY);
		}
	}
	if (hole > 0) ngon(&b, 3, 2 * hole, HIDE);
	if (ring > 0) {
		const float turn_ = C(tc_trispin), round = C(tc_kreis);
		v = turn(&b, 0, 0, ring, ring, 0);
		if (round > 0) arc(&v, 1.6f, 1.62f, 0, round, OVER);
		v = turn(&b, 0, 0, ring, ring, turn_);
		ngon(&v, 3, 1.263f + 2 * .2331f, HIDE); ngon(&v, 3, 1.263f, HIDE + NEG);
		ngon(&v, 3, 1.153f + 2 * .2331f, OVER); ngon(&v, 3, 1.153f, OVER + NEG);
	}
	if (t > 49 && t < 50.8f) {                              /* white closes in, but for a triangle */
		const float z = C(tc_close);
		v = turn(&b, 0, 0, z, z, -120);
		ngon(&v, 3, 254, OVER); ngon(&v, 3, 43.42f, OVER + NEG);
	}
}
static void scene_cubes(float t, Row *row)                      /* 39.26 - 48.71, with the eye from 45.18 */
{
	const float dist = -C(cu_z), py = C(cu_y), dark = C(tri_bg), big = C(tri_s), dots = C(node_s), cx = C(cube_sx), cy = C(cube_sy);
	const View v = view(dist, 0, 0, py);
	const float k = size(&v), tx = C(tri_sx), ty = C(tri_sy), centre = C(tri_cx);
	Range g;
	const int eye = t >= 45.17648f;
	int c, r, i;
	layers();
	if (eye) {
		if (big * dist / (dist - .6f) < 1.08f) {        /* one triangle is left; the black one before it grows: white on white is black */
			const View o = view(dist - .6f, 0, 0, py);
			ngon(&v, 3, 2.168f, ALPHA);
			if (big > 0) ngon(&o, 3, 2 * big, ALPHA);
		}
	} else if (dark > 0) {                               /* white triangles; a soft wave turns and flattens them */
		g = range(&v, 27, 12.35f, 1.049f * .581f, 1.061f, 1);
		for (r = g.r0; r <= g.r1; r++) for (c = g.c0; c <= g.c1; c++) {
			const int odd = (c + r) & 1;
			const float x = (c - 13) * 1.049f * .581f, y = (r - 5.675f) * 1.061f + (odd ? .331f * 1.061f : 0);
			const float u = x / (27 * 1.049f), w = -y / (12.35f * 1.061f);
			float m = 1 - blob((u - .5f * centre) / 2.152f, w / 1.5f, .39f, 1), sx, sy, turned;
			View o;
			if (r > 4 && c - 13 <= 7 - r && 13 - c <= 7 - r) m = 0;     /* a big triangle stays */
			sx = tx * (1 - m); sy = ty * (1 - 2.18f * m); turned = 67 * m;
			if (sx <= 0 || sy <= 0) continue;
			o = turn(&v, x, y, 1, 1, turned + (odd ? 60 : 0));
			o.xx *= sx; o.xy *= sx; o.yx *= sy; o.yy *= sy;
			ngon(&o, 3, 2, FIELD);
		}
	}
	if (dots > 0) {
		g = range(&v, 21, 13.01f, .6075f, 1.062f, .2f);
		for (r = g.r0; r <= g.r1; r++) for (c = g.c0 + ((g.c0 ^ r) & 1); c <= g.c1; c += 2) {
			const V2 p = at(&v, (c - 10) * .6075f, (r - 6.005f) * 1.062f);
			disc(p.x, p.y, .1177f * dots * k, FIELD + NEG);
		}
	}
	if (cx > 0 && cy > 0) {                                 /* cubes, drawn as dots: one of them, and again in each cell */
		static struct { float x, y, r; } dot[1250];
		const M34 a = euler(0, C(cube_ry), 0), b = euler(C(cube_rx), 0, 0);
		const float s = 2 * C(cube_dot), lamp = C(cube_light);
		V3 f[3];
		float shade[3];
		int n = 0, j;
		for (j = 0; j < 3; j++) {                       /* the sides that face the camera */
			const V3 q = j == 0 ? a.x : j == 1 ? a.y : a.z;
			f[j] = mul(&b, q.x, q.y, q.z);
			if (f[j].z > 0) { f[j].x = -f[j].x; f[j].y = -f[j].y; f[j].z = -f[j].z; }
			shade[j] = .7176f * clampf(lamp * (-.6f * f[j].x + .5f * f[j].y - .62f * f[j].z), 0, 1);       /* by the video: the project's lamp stands elsewhere */
		}
		for (r = 0; r < 50; r++) for (c = r & 1; c < 50; c += 2) {
			const float x = (c - 24.5f) * 3.486f, y = (r - 24.5f) * 1.779f;
			const float px = x * (1.492f * 1.78f / 87.15f), py_ = y * (1.492f / 44.475f);
			for (j = 0; j < 3; j++) {
				const V3 *q = f + j, *u = f + (j + 1) % 3, *w = f + (j + 2) % 3;
				float z, e;
				if (q->z > -1e-3f) continue;
				z = (.5f - px * q->x - py_ * q->y) / q->z;
				if (fabs_(px * u->x + py_ * u->y + z * u->z) > .5f || fabs_(px * w->x + py_ * w->y + z * w->z) > .5f) continue;
				e = s * (1 - 1.093f * shade[j]);
				if (e > 0) { dot[n].x = x * (cx / 56.28f); dot[n].y = y * (cy / 56.28f); dot[n].r = e * (.5f * (cx + cy) / 56.28f); n++; }
				break;
			}
		}
		g = range(&v, 21.02f, 13.06f, .6025f, 1.045f, .6f);
		for (r = g.r0; r <= g.r1; r++) for (c = g.c0 + ((g.c0 ^ r) & 1); c <= g.c1; c += 2) {
			const V2 p = at(&v, (c - 10.01f) * .6025f, (r - 6.03f) * 1.045f);
			for (i = 0; i < n; i++) disc(p.x + dot[i].x * k, p.y - dot[i].y * k, dot[i].r * k, FIELD + NEG);
		}
	}
	if (C(star_s) > 0) {
		const float l = .265f * C(star_s), zz = C(star_z);
		seed = 12;
		for (i = 0; i < 560; i++) {
			const float x = 20 * rnd() - 10, y = 20 * rnd() - 10 - py, z = 20 * rnd() - 10 + zz + dist;
			const float a = H / 2 * COT / maxf(z - l, .3f), b = H / 2 * COT / maxf(z + l, .3f);
			const float ax = W / 2 + x * a, ay = H / 2 - y * a, bx = W / 2 + x * b, by = H / 2 - y * b;
			const float dx = bx - ax, dy = by - ay, len = sqrt_(dx * dx + dy * dy), h = maxf(.45f, .008f * C(star_s) * a);
			V2 p[4];
			if (z < .5f || len < .3f || ax < -99 || ax > W + 99 || ay < -99 || ay > H + 99) continue;
			p[0].x = ax - dy / len * h; p[0].y = ay + dx / len * h; p[1].x = ax + dy / len * h; p[1].y = ay - dx / len * h;
			p[2].x = bx + dy / len * h; p[2].y = by - dx / len * h; p[3].x = bx - dy / len * h; p[3].y = by + dx / len * h;
			convex(p, 4, i % 8 ? DIM : OVER);
		}
	}
	if (eye) eye_shapes(t);
	show(LAYERS, 1 - dark, 0, 0, row);
}
static void scene_eye(float t, Row *row)                        /* 48.71 - 50.82 */
{
	layers();
	eye_shapes(t);
	show(LAYERS, 0, 0, 0, row);
}
static void scene_triangles(float t, Row *row)                  /* 50.82 - 67.76 */
{
	const float half = .0138f, a = t - half, b = t + half;
	const float za = -cv(&rt_z, a), zb = -cv(&rt_z, b);
	const int n = moments(t, half, 367 * (maxf(za / zb, zb / za) - 1 + RAD * fabs_(cv(&rt_roll, b) - cv(&rt_roll, a))));
	const int sides = C(rt_tess), eye = t < 52.43319f;
	const View e = eye_view(C(tc_s) * C(tc_close), C(tc_y));
	const float inside = 43.42f * size(&e), s = C(rt_scale), deg = C(rt_rot), y = C(rt_y);
	Px bg = { { 4096, 0, 0, 0 } };
	int i, k;
	for (i = 0; i < n; i++) {
		View v = view(-cv(&rt_z, when[i]), cv(&rt_roll, when[i]), 0, 0);
		v = turn(&v, 0, y, 1, 1, 0);
		for (k = 0; k < 25 && size(&v) > .1f; k++) {
			if (eye && 2 * size(&v) < inside) { if (~k & 1) ngon(&e, 3, 43.42f, WHITE); break; }     /* black there, under the eye */
			ngon(&v, sides, 2, WHITE + i); v = turn(&v, 0, 0, s, s, deg);
		}
	}
	if (eye) {
		colour(WHITE, 256, 0, 0, 0);                    /* n is 1 here: the camera stands almost still */
		layers();
		eye_shapes(t);
		draw_all(LAYERS, &bg, row);
	} else show(XOR, 1, 0, 0, row);
}

/* ------------------------------------------------------------------ 1:07 rings, torus, sunflower */
static void scene_rings(float t, Row *row)                      /* 67.76 - 89.65 */
{
	const float amp = C(wr_amp), phase = C(wr_phase), a = C(wr_ba), b = C(wr_bb), rot = C(wr_rot);
	View v = view(-C(wr_z), 0, 0, 0);
	int i;
	draw_thin();
	colour(WHITE, 256, 256, 256, 256);
	v = turn(&v, 0, 0, 1, 1, rot);
	for (i = 0; i <= 24; i++) {
		const float x = cv(&wr_cb, i) * (1 - b) + cv(&wr_cc, i) * b, s = cv(&wr_ca, i) * (1 - a) + x * a;
		const View o = turn(&v, sin_((i + phase) * (PI / 20)) * amp, 0, s, s, 0);
		round_disc(&o, 1.98f, WHITE);
	}
	show(XOR, 1, 0, 0, row);
}

#ifdef BENCH
void stamp(void);
#endif
typedef u32 __attribute__((may_alias)) Pair;                    /* two pixels, the left one in the upper half */
#ifdef HOST
INLINE u32 pair(const Pair *p) { return *p << 16 | *p >> 16; }
#else
INLINE u32 pair(const Pair *p) { return *p; }
#endif
enum { MAJ = 72, MIN = 36 };
static float sn[MAJ + 1], cs[MAJ + 1];                          /* a turn; MIN is half of MAJ */
static void scene_torus(float t, Row *row)                      /* 89.65 - 106.46: stripes by the distance from the camera */
{
	enum { LOW = 3 };                                       /* 8 lines a strip in hires, else 16: 20 KB. The colours and the points want the cache too */
	static Spot all[2][MAJ / 2 + 1][MIN + 1];               /* the circles of each half */
	static u16 bin[MAXH >> LOW][MAJ * MIN], bins[MAXH >> LOW];              /* the pieces that each strip shows, the far ones first */
	static u8 fulls[(2 << LOW) + 2][MAXW / 8];              /* 8 pixels that are all the torus */
	const int high = W > 640 ? LOW : LOW + 1;
	int ring[MIN + 1][4];                                   /* the tube's circle: how far from the axis, 1 << 14 = 1, and what its height adds, 1 << 28 = 1 */
	u32 *const line = draw_line;
	const float zcam = C(zt_z), mix = C(zt_mix), major = .02f + 1.31f * mix, minor = 1.614f - 1.07f * mix, tri = 1.0f * C(zt_tri);
	const float per = 1 / .2042f, off = (C(zt_off) + 1 / 4096.f) * per;     /* stripes */
	const M34 m = euler(C(zt_rx), C(zt_ry), 0);
	const float zo = major + minor - zcam;
	const int zo_ = zo * 65536, off_ = (off - (int)off) * 65536, fine = H > 360 ? 21 : 22;
	int x0 = W << 8, x1 = 0, y0 = H << 8, y1 = 0;           /* the torus' place on the screen */
	int i, j, k, y, x, side, far_, b, ux0, ux1, uy0, uy1;
	for (b = 0; b < MAXH >> LOW; b++) bins[b] = 0;
	/* seen from anywhere, a slice of the torus can only be hidden by slices nearer to the camera's side: from the far one on,
	   both ways round in turns: the halves meet at a slice's edge, not right behind each other, so the near slices must come last */
	far_ = round_(atan2_(m.x.z, m.y.z) * (MAJ / (2 * PI))) + (zo < 0 ? MAJ / 2 : MAJ);
	for (j = 0; j <= MIN; j++) {
		const float up = minor * cs[2 * j] * (1 << 28);
		ring[j][0] = maxf(0, major + minor * sn[2 * j]) * (1 << 14);    /* what is beyond the axis is inside */
		ring[j][1] = up * m.z.x; ring[j][2] = up * m.z.y; ring[j][3] = up * m.z.z;
	}
	for (k = 0; k <= MAJ / 2; k++) for (side = -1; side <= 1; side += 2) {
		const int at_ = (far_ + side * k + MAJ) % MAJ;
		const float sa = sn[at_], ca = cs[at_];
		const int ex = (sa * m.x.x + ca * m.y.x) * (1 << 14), ey = (sa * m.x.y + ca * m.y.y) * (1 << 14), ez = (sa * m.x.z + ca * m.y.z) * (1 << 14);     /* from the middle outwards */
		Spot *const q = all[side > 0][k], *const was_ = q - (MIN + 1), *const hi = side > 0 ? q : was_, *const lo = side > 0 ? was_ : q;
		for (j = 0; j <= MIN; j++) {
			const int *const c = ring[j], pz = zo_ + (c[0] * ez + c[3] >> 12), z = pz < 9830 ? 9830 : pz, f = (int)(H / 2 * COT * (1 << fine)) / z;
			q[j].x = W * 128 + ((c[0] * ex + c[1] >> 16) * f >> fine - 12); q[j].y = H * 128 - ((c[0] * ey + c[2] >> 16) * f >> fine - 12);
			q[j].z = z; q[j].v = ((u32)((pz > 517734 ? 517734 : pz) >> 2) * 20059 >> 10) + off_;     /* 7.9; per */
			if (q[j].x < x0) x0 = q[j].x; if (q[j].x > x1) x1 = q[j].x; if (q[j].y < y0) y0 = q[j].y; if (q[j].y > y1) y1 = q[j].y;
			if (k && j) {
				if (hi[j].z < 10486 || hi[j - 1].z < 10486 || lo[j].z < 10486 || lo[j - 1].z < 10486) continue;
				/* beside, above or below the screen: near the end most of it is */
				#define ALL(x_) ((hi[j].x_ & hi[j - 1].x_ & lo[j].x_ & lo[j - 1].x_) < 0)
				#define NONE(x_, w) (((w) - hi[j].x_ & (w) - hi[j - 1].x_ & (w) - lo[j].x_ & (w) - lo[j - 1].x_) < 0)
				if (ALL(x) || ALL(y) || NONE(x, W << 8) || NONE(y, H << 8)) continue;
				{
					int a = hi[j].y, c = a;
					#define TAKE(p) if ((p).y < a) a = (p).y; if ((p).y > c) c = (p).y;
					TAKE(hi[j - 1]) TAKE(lo[j]) TAKE(lo[j - 1])
					a = a + 128 >> 8; c = (c + 128 >> 8) - 1; if (a < 0) a = 0; if (c >= H) c = H - 1;
					if (a <= c) for (b = a >> high; b <= c >> high; b++) bin[b][bins[b]++] = (side > 0) << 12 | k << 6 | j;
				}
			}
		}
	}
#ifdef BENCH
	stamp();                                /* as in draw_all() */
#endif
	x0 = (x0 >> 8) - 1; x1 = (x1 >> 8) + 2; y0 = (y0 >> 8) - 1; y1 = (y1 >> 8) + 2;
	ux0 = x0 < 0 ? 0 : x0 & ~7; ux1 = x1 > W ? W : x1 + 7 & ~7; uy0 = y0 < 0 ? 0 : y0; uy1 = y1 > H ? H : y1;
	if (ux1 < ux0) ux1 = ux0;
	/* strip by strip, and the outline of a line when the next one is there: so two lines of each strip stay for the next */
	strip = val + 2 * W;
	for (b = 0; b << high < H; b++) {
		const int lines = 1 << high;
		top_ = b << high; end_ = top_ + lines > H ? H : top_ + lines;
		for (y = 0; y < end_ - top_ + 2; y++) {
			Pair *q = (Pair *)(val + y * W + ux0);
			const Pair *old = q + lines * (W / 2);
			if (y < 2 && b) { for (i = ux1 - ux0 >> 1; i; i--) *q++ = *old++; for (i = ux0 >> 3; i < ux1 >> 3; i++) fulls[y][i] = fulls[y + lines][i]; }
			else for (i = ux1 - ux0 >> 3; i; i--) { *q++ = ~(u32)TWO; *q++ = ~(u32)TWO; *q++ = ~(u32)TWO; *q++ = ~(u32)TWO; }
		}
		for (i = 0; i < bins[b]; i++) {
			const int id = bin[b][i];
			const Spot *const q = all[id >> 12][id >> 6 & 63] + (id & 63), *const was_ = q - (MIN + 1), *const hi = id >> 12 ? q : was_, *const lo = id >> 12 ? was_ : q;
			stripe(hi, hi - 1, lo); stripe(hi - 1, lo - 1, lo);
		}
		for (y = 2; y < end_ - top_ + 2; y++) {
			const Pair *q = (const Pair *)(val + y * W + ux0);
			for (i = ux0 >> 3; i < ux1 >> 3; i++, q += 4) fulls[y][i] = !(~(q[0] & q[1] & q[2] & q[3]) & TWO);
		}
		for (y = b ? top_ - 1 : 0; y < (end_ == H ? H : end_ - 1); y++) {
			const int at_ = y - top_ + 2;
			const Pair *const p = (const Pair *)(val + at_ * W), *const up = y ? p - W / 2 : p, *const down = y < H - 1 ? p + W / 2 : p;
			const u8 *const full = fulls[at_], *const over = y ? full - MAXW / 8 : full, *const under = y < H - 1 ? full + MAXW / 8 : full;
			int e;
			if (y == 0 || y == uy0 || y == uy1 || tri > 0) for (x = 0; x < W / 2; x++) line[x] = ~0;
			if (y >= uy0 && y < uy1) for (e = ux0 >> 3; e < ux1 >> 3; e++) {
				const Pair *q = p + (x = e * 4);
				/* well inside: as they are */
				if (full[e] & over[e] & under[e] && e && e < (W >> 3) - 1 && (q[-1] & q[4] & TWO) == TWO) {
					line[x] = pair(q); line[x + 1] = pair(q + 1); line[x + 2] = pair(q + 2); line[x + 3] = pair(q + 3); continue;
				}
				for (; x < e * 4 + 4; x++, q++) {
					const u32 c = pair(q);
					if (!(c & TWO)) { line[x] = ~0; continue; }
					if (x && x < W / 2 - 1 && (c & q[-1] & q[1] & up[x] & down[x] & TWO) == TWO) { line[x] = c; continue; }
					{                                       /* the outline: a quarter of white for each neighbour that is background */
						const u32 u = pair(up + x), d = pair(down + x), l = (x ? pair(q - 1) << 16 : c & 0xffff0000) | c >> 16, r = c << 16 | (x < W / 2 - 1 ? pair(q + 1) >> 16 : c & 0xffff);
						u32 o = 0;
						for (i = 16; i >= 0; i -= 16) {
							#define OUT(w) (~(w) >> i + 5 & 1)
							const int v = c >> i + 3 & 0xfc;
							o = o << 16 | (OUT(c) ? 0xffff : grey565(v + ((255 - v) * (int)(OUT(l) + OUT(r) + OUT(u) + OUT(d)) >> 2)));
						}
						line[x] = o;
					}
				}
			}
			if (tri > 0) {                                  /* the triangle behind, where nothing hides it */
				const float k_ = H / 2 * COT / (20.02f - zcam), top = H / 2 - 2 * tri * k_, h = 3 * tri * k_, in = y + .5f - top;
				if (in > 0 && in < h) {
					const float half = in * .57735f;
					const s16 *const v = (const s16 *)p;
					for (x = W / 2 - half + .5f; x < (int)(W / 2 + half + .5f); x++) if (x < ux0 || x >= ux1 || !(v[x] & INSIDE)) line[x >> 1] &= x & 1 ? 0xffff0000 : 0xffff;
				}
			}
			row(y, line);
		}
	}
}

/* 10000 triangles: whole numbers only, floats are slow in a row. A place is X, Y: 51200 = 147.7 of the original's units, 100 square
   roots; an angle is a u32, 2^32 a turn; a size is 256 a pixel */
enum { ROOT = 512, SPAN = 100 * ROOT, TURNS = 1216, ALL = 10003 };
static u16 root[ALL];
#define TURN32(rad) ((u32)(int)((rad) * (float)(65536 / (2 * PI)) * 16.f) << 12)        /* small angles, to 2^-20 */
static void scene_sunflower(float t, Row *row)                  /* 106.46 - 135.2 */
{
	const float half = .0271f, za = -cv(&sf_z, t - half), zb = -cv(&sf_z, t + half), zoom = maxf(za / zb, zb / za) - 1;
	const int n = moments(t, half, 367 * zoom);
	const float s0 = C(sf_s) * .962f, rot = C(sf_rot), off = C(sf_off), spin = C(sf_spin), tri = C(sf_tri);
	const u32 step = 3802467328u + (int)(off * (float)(42949672.96f / (2 * PI)));    /* 137.5096 radians, and off / 100 */
	static u32 turn_a[TURNS]; static int turn_r[TURNS];    /* an element's turn and size, 256 a pixel: the map is a blob, here by the square of the distance to it */
	static u16 map[TURNS];                                  /* the blob itself, 32768 = 1 */
	struct { int x, y, dx, dy; } set[SETS];                 /* for 1, 3 .. 9 moments: the scale of the first, and from one to the next; y: where the middle is */
	const float big = H / 2 * COT / -C(sf_z), scale = big * (147.7f / SPAN) * (1 << FX) * 256, wide = W / 2 + 30, high = H / 2 + 60;
	const float last = (wide * wide + high * high) / (big * big * 1.477f * 1.477f);
	const int end = last < ALL - 3 ? 3 + (int)last : ALL, move = zoom * big * (147.7f / SPAN) * 2 * 65536;
	const int px_mid = scale, right = (int)wide << FX, low_ = (int)high << FX;
	int i, k;
	u32 a = step * 3 + TURN32(spin * RAD);
	int x, y;
	if (!root[3]) { for (k = 0; k < ALL; k++) root[k] = minf(65535, ROOT * sqrt_((float)k) + .5f);
		for (i = 0; i < TURNS; i++) map[i] = 32768 * (1 - blob(sqrt_((i + .5f) * (1 / 32.f)), 0, 2.75f, 12.94f)) + .5f; }
	x = turned(a); y = turned(a + (1u << 30));
	for (i = 0; i < SETS; i++) {
		const int m = 2 * i + 1;
		const float a_ = H / 2 * COT / -cv(&sf_z, t + half * (1 - m) / m), b_ = H / 2 * COT / -cv(&sf_z, t + half * (m - 1) / m), g = i ? 1.f / (m - 1) : 0;
		set[i].x = a_ * (scale / big); set[i].dx = (b_ - a_) * (scale / big) * g;
		set[i].y = (.32f * a_ + H / 2) * (1 << FX); set[i].dy = .32f * (b_ - a_) * g * (1 << FX);
	}
	sets(t, half);
	{       const int full = s0 * big * 256, less = full * 1.261f + .5f;
		const u32 from = TURN32(rot * RAD), by = (u32)(249.7f / 360 * 131072);  /* a turn is 2^32, map[] 2^15 */
		for (i = 0; i < TURNS; i++) {
			const int size = full - (int)((u32)less * map[i] >> 15);
			turn_a[i] = from - map[i] * by; turn_r[i] = size;
		}
	}
	lit_start(tri_band, row);
	for (k = 3; k < end; k++) {
		const int r = root[k], X = x * r >> 15, Y = y * r >> 15, sx = X * px_mid >> 8, sy = Y * px_mid >> 8;
		int mu, mw, size_, e, n_, px, py;
		u32 a_;
		a += step; x = turned(a); y = turned(a + (1u << 30));
		if (sx > right || sx < -right || sy > low_ || sy < -low_) continue;
		mu = (X * 1635 >> 16) - 115; mw = (Y * 18490 >> 16) - 10650;    /* from the blob's middle, 4096 = 1 */
		i = mu * mu + mw * mw >> 19;
		if (X < 2656 && X > -2656 && Y < 6693 && Y > -6693) {           /* a small blob in the middle, too */
			const float near_ = sqrt_(X * (float)X * (1.7778f * 1.7778f / SPAN / SPAN) + Y * (float)Y * (.70535f * .70535f / SPAN / SPAN));
			const float m_ = 1 - blob(sqrt_((mu * mu + mw * mw) * (1.f / (1 << 24))), 0, 2.75f, 12.94f) + 1 - blob(near_, 0, .002f, .18f);
			size_ = s0 * maxf(0, 1 - 1.261f * m_) * big * 256; a_ = TURN32((rot - 249.7f * m_) * RAD);
		} else { size_ = turn_r[i]; a_ = turn_a[i]; }
		if (size_ < 6) continue;
		e = (X < 0 ? -X : X) + (Y < 0 ? -Y : Y); e = e * move >> 16;    /* half pixels */
		e = e < 3 ? 0 : e >= 4 * MOMENTS ? SETS - 1 : (1 + (e >> 2) | 1) >> 1;
		px = (W / 2 << FX) + (X * set[e].x >> 8); py = set[e].y + (-Y * set[e].x >> 8);
		{ const int dx = X * set[e].dx >> 8, dy = set[e].dy + (-Y * set[e].dx >> 8); const s16 *l = part + FINE + e * e;
		for (n_ = 2 * e + 1; n_; n_--, px += dx, py += dy) tri_put(px, py, size_, a_ + a, *l++); }
	}
	if (2 * tri * big < 100 && zoom < .5f) {        /* the one in the middle, among the others while it is small */
		if (tri > 0) for (i = 0; i < n; i++) tri_put(W / 2 << FX, H / 2 << FX, 2 * tri * 256 * H / 2 * COT / -cv(&sf_z, when[i]), 0, part[WHITE + i]);
		light_all();
	} else {
		for (i = 0; i < n; i++) { const View o = view(-cv(&sf_z, when[i]), 0, 0, 0); ngon(&o, 3, 2 * tri, BLACK + i); }
		show(GREY, 1, 1, 1, behind_row);
	}
}
#include "colours.h"

int show_init(void *(*big)(unsigned long), int hires)
{
	void *m = big(DRAW_MEM);
	int i;
	if (!m) return 0;
	draw_init(m, hires);
	near = big(MAP * MAP * 2L); val = big(W * H * 2L); maps = big(MAPS * (long)(MAP * MAP));
	shades();
	for (i = 0; i <= MAJ; i++) { sn[i] = sin_(i * (2 * PI / MAJ)); cs[i] = cos_(i * (2 * PI / MAJ)); }
	return near && val && maps;
}
void show_frame(float t, Row *row)
{
	if (t < 26.66577f) scene_squares(t, row);
	else if (t < 31.61888f) scene_dots(t, row);
	else if (t < 39.26f) scene_lace(t, row);
	else if (t < 48.70588f) scene_cubes(t, row);
	else if (t < 50.82353f) scene_eye(t, row);
	else if (t < 67.76471f) scene_triangles(t, row);
	else if (t < 89.64706f) scene_rings(t, row);
	else if (t < 106.46f) scene_torus(t, row);
	else if (t < 135.2f) scene_sunflower(t, row);
	else show_colours(t, row);
}
