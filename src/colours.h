/* The colour scenes, 135.2 s to the end; part of show.c */

/* curve[] from tone(x), 0..1, where x = 4096 / full of the sum is 1 */
static void tones(float full, float (*tone)(float), float key)
{
	static float was = -1;
	static float (*last)(float);
	int i, k, a, b = 65536 * clampf(tone(0), 0, 1);
	if (key == was && tone == last) return;
	was = key; last = tone;
	for (i = 0; i < 1024; i += 4) {         /* each fourth, and straight lines between: a glow changes them every picture */
		a = b; b = 65536 * clampf(tone((i + 4) * full * (1 / 128.f)), 0, 1);
		for (k = 0; k < 4; k++) {
			const int v = a + (b - a) * k / 4, r = v * 31 >> 12, g = v * 63 >> 12;
			u16 (*const c)[4] = curve[i + k];
			c[0][0] = r + 4 >> 4 << 11; c[1][0] = r + 11 >> 4 << 11;
			c[0][1] = g + 4 >> 4 << 5; c[1][1] = g + 11 >> 4 << 5;
			c[0][2] = r + 4 >> 4; c[1][2] = r + 11 >> 4;
		}
	}
}
static void hsb(float hue, float sat, float bri, float keep, float *c)  /* keep: 1 = the colour, 0 = its grey */
{
	float grey_;
	int i;
	hue /= 60;
	for (i = 0; i < 3; i++) {
		float h = hue + (i == 0 ? 0 : i == 1 ? 4 : 2);  /* 0 at the channel's own hue */
		h -= 6 * (int)(h / 6);
		c[i] = bri * (1 - sat + sat * clampf((h > 3 ? h - 3 : 3 - h) - 1, 0, 1));
	}
	grey_ = .22f * c[0] + .707f * c[1] + .071f * c[2];
	for (i = 0; i < 3; i++) c[i] = grey_ + keep * (c[i] - grey_);
}

/* ------------------------------------------------------------------ 2:15 seven ribbons, inks on paper */
static float ramp(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }
static float within(float u, float a, float b, float soft) { return ramp((u - a) * (1 / soft)) * (1 - ramp((u - b) * (1 / soft))); }
/* angles of up to 32 turns, 2^32 = a turn, and their sines, 131072 = 1: in whole numbers, that is three times as quick */
INLINE u32 angle(float x) { return (u32)(int)(x * (67108864 / (2 * PI))) << 6; }
INLINE int sine(u32 a) { const int *w = wave_ + (a >> 22); return w[0] * 4 + ((w[1] - w[0]) * (int)(a >> 12 & 1023) >> 8); }
static struct { V3 pa, aa, fa, pb, ab, fb; float sin0, spa, spb; } rib;
/* n points of ribbon i's way, from u on, du apart: two waves each way */
static void rib_way(V3 *way, int n, float u, float du, float i)
{
	struct { u32 at, step; int size; } w[6];
	int k;
	for (k = 0; k < 6; k++) {
		const float *const g = &rib.pa.x + (k > 2 ? 6 : 0) + k;
		w[k].at = angle(u * g[0] + g[6] + i * (k > 2 ? rib.spb : rib.spa)); w[k].step = angle(du * g[0]); w[k].size = round_(g[3] * 1024);
	}
	for (; n; n--, way++, u += du) {
		const float s = ramp((u - rib.sin0) * (1 / 72.1f)) * (1 / 134217728.f);
		way->x = way->y = way->z = 0;
		#define WAVES(k) (sine(w[k].at) * w[k].size + sine(w[k + 3].at) * w[k + 3].size)
		if (s > 0) { way->x = s * WAVES(0); way->y = s * WAVES(1); way->z = s * WAVES(2); }
		if (u < -62.57f) way->y += (u + 72.09f) * 2.46f * within(u, -200.6f, -84.51f, 21.94f);
		for (k = 0; k < 6; k++) w[k].at += w[k].step;
	}
}
/* the slope at p[0], a step long, of a curve through p[-2] to p[2] */
INLINE V3 slope(const V3 *p)
{
	#define SLOPE(x) ((p[1].x - p[-1].x) * (2 / 3.f) - (p[2].x - p[-2].x) * (1 / 12.f))
	const V3 s = { SLOPE(x), SLOPE(y), SLOPE(z) };
	return s;
}
static float ink(float x) { return exp_(-x); }

enum { SW = MAXW / 4, SH = MAXH / 4 };
static u16 small[2][(SH + 1) * (SW + 8)] __attribute__((aligned(16))); /* for the smear: the picture drawn at 320 x 180, for both sizes */
static void small_row(int y, const u32 *l)
{
	u32 *p = (u32 *)(small[0] + y * SW);
	int x;
	for (x = SW / 2; x; x--) *p++ = *l++;
}
/* each point of the picture is drawn out along the slope of the brightness round it, turned by a growing angle. The
   slope is that of a small, soft copy (LW x LH), taken a ninth of the picture to each side */
enum { LW = SW / 4, LH = SH / 4 };
static void smear(float t, Row *row)
{
	enum { w = SW, h = SH };
	static s16 light[2][LH][LW];
	static int slope[LH + 1][LW + 1][2];
	u32 *const line = draw_line;
	const u16 *in = small[0];
	u16 *out = small[1];
	const float turned = C(ex_angle), amount = C(ex_blur) * 1.73f / (3 * 63 * 16 * 16) * 65536 / 8;
	const float cx = cos_(turned) * amount, sx_ = sin_(turned) * amount;
	int x, y, i, j, k;
	for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) {
		const u16 *p = in + y * 4 * w + x * 4;
		int sum = 0;
		for (i = 0; i < 4; i++, p += w) for (j = 0; j < 4; j++) sum += (p[j] >> 11) * 2 + (p[j] >> 5 & 63) + (p[j] & 31) * 2;
		light[0][y][x] = sum;
	}
	for (k = 0; k < 2; k++) for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) {      /* soft: across, then down; 16 x in all */
		const int d = k ? LW : 1, at = k ? y : x, end = k ? LH - 1 : LW - 1;
		const s16 *p = &light[k][y][x];
		light[1 - k][y][x] = (at ? p[-d] : p[0]) + 2 * p[0] + (at < end ? p[d] : p[0]) >> (k ? 0 : 2);
	}
	for (y = 0; y <= LH; y++) for (x = 0; x <= LW; x++) {
		#define AT(x, y) light[0][(y) < 0 ? 0 : (y) > LH - 1 ? LH - 1 : (y)][(x) < 0 ? 0 : (x) > LW - 1 ? LW - 1 : (x)]
		const float dx = 4 * (AT(x + 9, y) - AT(x - 9, y)), dy = 4 * (AT(x, y + 5) - AT(x, y - 5));
		slope[y][x][0] = (dx * cx + dy * sx_) * w; slope[y][x][1] = (dy * cx - dx * sx_) * h;
	}
	for (y = 0; y < h; y++) for (x = 0; x < w; x += 4) {
		const int (*s)[2] = slope[y >> 2] + (x >> 2), (*n)[2] = slope[(y >> 2) + 1] + (x >> 2), f = y & 3;
		int sx = s[0][0] + ((n[0][0] - s[0][0]) * f >> 2), sy = s[0][1] + ((n[0][1] - s[0][1]) * f >> 2);
		const int dx = s[1][0] + ((n[1][0] - s[1][0]) * f >> 2) - sx >> 2, dy = s[1][1] + ((n[1][1] - s[1][1]) * f >> 2) - sy >> 2;
		u16 *o = out + y * w + x;
		const u16 *p = in + y * w + x;
		if (sx < 4096 && sx > -4096 && sy < 4096 && sy > -4096) { ((u32 *)o)[0] = ((const u32 *)p)[0]; ((u32 *)o)[1] = ((const u32 *)p)[1]; continue; }
		for (i = 0; i < 4; i++, sx += dx, sy += dy) {
			int px = (x + i << 16) + 32768, py = (y << 16) + 32768;
			u32 rb = 0, g = 0;
			if ((i ^ y) & 1) { px -= sx >> 1; py -= sy >> 1; }
			for (k = 0; k < 8; k++, px -= sx, py -= sy) {
				int ix = px >> 16, iy = py >> 16;
				u32 c;
				ix = ix < 0 ? 0 : ix > w - 1 ? w - 1 : ix; iy = iy < 0 ? 0 : iy > h - 1 ? h - 1 : iy;
				c = in[iy * w + ix];
				rb += c & 0xf81f; g += c & 0x7e0;
			}
			o[i] = rb >> 3 & 0xf81f | g >> 3 & 0x7e0;
		}
	}
	#define MID(a, b) (((a) & (b)) + ((((a) ^ (b)) & 0xf7def7de) >> 1))
	for (y = 0; y < H; y++) {                               /* as large as the picture, smoothly */
		const int k = W / SW, f = 4 * (y % k) / k, last = y / k == h - 1;
		const u16 *p = out + y / k * w, *q = last ? p : p + w;
		u32 a = 0, b = 0, *d = line;
		for (x = 0; x <= w; x++, a = b) {
			if (x < w) {
				const u32 m = p[x], n = q[x], v = MID(m, n);
				b = f == 0 ? m : f == 2 ? v : f == 1 ? MID(m, v) : MID(v, n);
			}
			if (!x) continue;
			if (k == 2) *d++ = a << 16 | MID(a, b);
			else { const u32 v = MID(a, b); d[0] = a << 16 | MID(a, v); d[1] = v << 16 | MID(v, b); d += 2; }
		}
		row(y, line);
	}
}
static void scene_ribbons(float t, Row *row)                    /* 135.2 - 156.7 */
{
	enum { STEPS = 128 };
	const float shift = C(ex_shift), wide = C(ex_width), step = C(ex_ribshift), s0 = C(ex_spin0), s1 = C(ex_spin1), phase = C(ex_phase), each = C(ex_ribspin);
	const float shake = C(ex_shake), lift = 2 * C(ex_lift) - 1, power = .5f / C(ex_gamma), blur = C(ex_blur);
	V3 eye = { C(ex_px), C(ex_py), C(ex_pz) }, to = { C(ex_tx), C(ex_ty), C(ex_tz) };
	M34 cam;
	const int smeared = fabs_(blur) > .002f, w = W, h = H;
	int i, j, k, len;
	if (smeared) draw_size(SW, SH);
	eye.x += shake * sin_(t * 71); eye.y += shake * sin_(t * 83 + 1);
	cam = look(eye, to);
	rib.pa.x = C(ex_pax); rib.pa.y = C(ex_pay); rib.pa.z = C(ex_paz); rib.aa.x = C(ex_aax); rib.aa.y = C(ex_aay); rib.aa.z = C(ex_aaz);
	rib.fa.x = C(ex_fax); rib.fa.y = C(ex_fay); rib.fa.z = C(ex_faz); rib.pb.x = C(ex_pbx); rib.pb.y = C(ex_pby); rib.pb.z = C(ex_pbz);
	rib.ab.x = C(ex_abx); rib.ab.y = C(ex_aby); rib.ab.z = C(ex_abz); rib.fb.x = C(ex_fbx); rib.fb.y = C(ex_fby); rib.fb.z = C(ex_fbz);
	rib.sin0 = C(ex_sin0); rib.spa = C(ex_spa); rib.spb = C(ex_spb);
	for (i = -3; i <= 3; i++) {
		static const float cyan[4][3] = { { 0, 1, 1 }, { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 0 } };
		float d = (.5f + .15f * i) * 3, c[3];
		V2 a = { 0, 0 }, b = { 0, 0 }, p = { 0, 0 };    /* the two sides, a step ago */
		V3 way[STEPS + 6], t0, t1, now_;       /* now_: the slope at the next piece's start */
		float tp = 1;                           /* where p is: 0 = a, 1 = b */
		int seen = 0, face = 0;                 /* face: the last piece's colour, 0 = no piece */
		const int ink_ = RGB + 3 + i;
		k = d; d -= k;
		for (j = 0; j < 3; j++) {
			float v = cyan[k][j] + (cyan[k + 1][j] - cyan[k][j]) * d;
			v = pow_(v + lift * (1 - v), power);
			c[j] = -32 * log_(maxf(v, .03f));       /* no stronger: at a curl so many lie on each other that the sum gets to 21000 */
		}
		colour(ink_, 0, round_(c[0]), round_(c[1]), round_(c[2])); colour(ink_ + 7, 0, 2 * round_(c[0]), 2 * round_(c[1]), 2 * round_(c[2]));
		rib_way(way, STEPS + 6, -44.75f - 2 * (89.5f / STEPS) + shift + i * step, 89.5f / STEPS, i);
		float at = 0, even = 1, some = 1;
		t0 = t1 = now_ = slope(way + 2);        /* t0 too: a register loaded with what the stack happens to hold can trap */
		for (j = 0; j <= STEPS; ) {
			/* a curve from way[j + 2] to the next, or the one after that where it is straight, in pieces that keep it within a fraction of a pixel: even, by how far from
			   straight the middle is, and shorter where the sides turn: they turn as d does on the plane z = 0, so nearly all at
			   once where it goes along z. some: the tangent of the turn a piece may make */
			const V3 *n = way + j + 2;
			if (at == 0) {
				const float near = H / maxf(mul(&cam, n->x, n->y, n->z).z, 1);
				float bend;
				some = minf(3 / sqrt_(wide * near), 1); t0 = now_;
				for (len = j + 2 <= STEPS ? 2 : 1; ; len = 1) {
					t1 = slope(j < STEPS ? n + len : n);
					const float x = t1.x - t0.x, y = t1.y - t0.y, z = t1.z - t0.z;
					bend = (x * x + y * y + z * z) * near * near * .25f;    /* the square of the pieces' square */
					if (len == 1 || bend < .25f && fabs_(t0.x * t1.y - t0.y * t1.x) < some * (t0.x * t1.x + t0.y * t1.y)) break;
				}
				now_ = t1;
				even = bend < 1 ? 1 : 1.f / (int)(1 + sqrt_(sqrt_(bend)));
				if (len == 2) { t0.x += t0.x; t0.y += t0.y; t0.z += t0.z; t1.x += t1.x; t1.y += t1.y; t1.z += t1.z; }
			}
			const float u = -44.75f + (j + at * len) * (89.5f / STEPS) + shift + i * step;
			V3 mid, d, o, e, l, r, more;
			#define ON(x) { const float a_ = t0.x, b_ = t1.x, c_ = n[len].x - n[0].x, q = 3 * c_ - 2 * a_ - b_, w_ = a_ + b_ - 2 * c_; \
				mid.x = n[0].x + at * (a_ + at * (q + at * w_)); d.x = a_ + at * (2 * q + at * 3 * w_); more.x = 2 * q + at * 6 * w_; }
			ON(x) ON(y) ON(z)
			const float turn_ = ((u + phase) / 17.36f + each * i) * within(u, s0, s1, 123.2f);
			const u32 turned_ = angle(turn_);
			const float cs = sine(turned_ + (1u << 30)) * (1 / 131072.f), sn = sine(turned_) * (1 / 131072.f);
			float f = 1 / sqrt_(d.x * d.x + d.y * d.y + d.z * d.z + 1e-12f), g;
			{
				const float rest = fabs_(d.x * more.y - d.y * more.x) - some * (d.x * more.x + d.y * more.y);
				at += rest > 0 ? minf(even, some * (d.x * d.x + d.y * d.y) / rest + 1e-3f) : even;
				if (at > .98f || j == STEPS) { at = 0; j += len; }
			}
			d.x *= f; d.y *= f; d.z *= f; g = 1 / sqrt_(d.x * d.x + d.y * d.y + 1e-12f);
			o.x = d.y * g; o.y = -d.x * g; o.z = 0;
			e.x = o.x * cs + (d.y * o.z - d.z * o.y) * sn; e.y = o.y * cs + (d.z * o.x - d.x * o.z) * sn; e.z = o.z * cs + (d.x * o.y - d.y * o.x) * sn;
			f = .495f * wide;
			l = mul(&cam, mid.x - e.x * f, mid.y - e.y * f, mid.z - e.z * f); r = mul(&cam, mid.x + e.x * f, mid.y + e.y * f, mid.z + e.z * f);
			if (l.z > .1f && r.z > .1f) {
				const float kl = H / 2 * COT / l.z, kr = H / 2 * COT / r.z;
				const V2 na = { W / 2 + l.x * kl, H / 2 - l.y * kl }, nb = { W / 2 + r.x * kr, H / 2 - r.y * kr };
				if (seen) {             /* a piece a, b, nb, na */
					const float wx = b.x - a.x, wy = b.y - a.y, nx = nb.x - na.x, ny = nb.y - na.y;
					const float a0 = wx * (na.y - a.y) - wy * (na.x - a.x), b0 = wx * (nb.y - a.y) - wy * (nb.x - a.x);     /* the side of a, b that na and nb are on */
					const float a1 = nx * (a.y - na.y) - ny * (a.x - na.x), b1 = nx * (b.y - na.y) - ny * (b.x - na.x);     /* and the other way round */
					/* where its ends cross, it is a triangle to each side of that point, or it would take a part of itself away: up to q it
					   faces as now says, from q to b the other way. p: the same of the piece before. What the two have in common cancels */
					const int cross = a0 * b0 < 0 && a1 * b1 < 0, now = (cross ? a0 : b0 + nx * (na.y - a.y) - ny * (na.x - a.x)) > 0 ? ink_ : ink_ + NEG;
					const float tq = cross ? a1 / (a1 - b1) : 1;
					V2 q = b;
					if (cross) { q.x = a.x + wx * tq; q.y = a.y + wy * tq; }
					if (!face) { poly_edge(a, q, now); poly_edge(b, q, now); }
					else if (face != now) { poly_edge(a, tp < tq ? p : q, now + 7); poly_edge(b, tp < tq ? q : p, now + 7); }
					else if (tp != tq) poly_edge(p, q, now + 7);
					poly_edge(na, a, now);
					if (cross) poly_edge(nb, b, now); else poly_edge(b, nb, now);
					face = now; tp = cross ? a0 / (a0 - b0) : 1; p = cross ? q : nb;      /* the very same point, or the outline stays open: a line across the picture */
				}
				a = na; b = nb; seen = 1;
			} else { if (face) { poly_edge(p, a, face); poly_edge(p, b, face); } seen = face = 0; }
		}
		if (face) { poly_edge(p, a, face); poly_edge(p, b, face); }
	}
	tones(4, ink, 0);
	show(CURVES, 0, 0, 0, smeared ? small_row : row);
	if (smeared) { draw_size(w, h); smear(t, row); }
}

/* ------------------------------------------------------------------ 2:36 lamps: rings, stripes, the poster */
/* light = slope * sum + more, both 1 = full: the original's curve, (2.2432 x - .2432) ^ .988, is that but for .14 of a level of 31 */
static void draw_lit(float slope, float more, Row *row)
{
	const Px bg = { { 4096, 0, 0, 0 } };
	int i;
	for (i = 1; i < 4; i++) {
		const int g = i == 2, top = g ? 252 : 248;
		tone.by[i] = slope * top * 16 + .5f;
		tone.more[0][i] = tone.more[1][i] = round_(more * top);
		tone.more[0][i] += g ? 1 : 2; tone.more[1][i] += g ? 3 : 5;
	}
	draw_all(POSTER, &bg, row);
}
#define GRADED(glow, level) (1 + (glow)) * (level) * .5597f, -.246f

static void scene_wheel(float t, Row *row)                      /* 156.7 - 175.3 */
{
	const int n = cv(&cr_n, t), sides = C(cr_tess);
	const float major = C(cr_major), minor = C(cr_minor) * .9848f, off = C(cr_off), sat = C(cr_sat), bri = C(cr_bri) / n;
	View b = view(10, 0, 0, 0);
	int i;
	b = turn(&b, 0, 0, 1, 1, C(cr_rot));
	for (i = 0; i < n; i++) {
		const float a = i * (2 * PI / n), r0 = major - minor, r1 = major + minor;
		const View v = turn(&b, sin_(a) * off, cos_(a) * off, 1, 1, 0);
		float c[3];
		hsb(i * 360.f / n, sat, bri, .9f, c);
		colour(RGB + i, 0, c[0] * 1024 + .5f, c[1] * 1024 + .5f, c[2] * 1024 + .5f);
		if (sides > 32) { round_disc(&v, r1, RGB + i); if (r0 != 0) round_disc(&v, fabs_(r0), RGB + i + (r0 > 0 ? NEG : 0)); }
		else { ngon(&v, sides, r1, RGB + i); if (fabs_(r0) > .001f) ngon(&v, sides, r0, RGB + i + (r0 > 0 ? NEG : 0)); }
	}
	draw_lit(GRADED(C(cr_glow), 1.15f), row);
}

static void scene_stripes(float t, Row *row)                    /* 175.3 - 180.18 */
{
	const float sy = C(st_sy), w = 54.9f * C(st_sx), h = 54.9f * sy / 17.01f, lit = 1 - .5f * C(st_cut), spin = C(st_spin), sat = C(st_sat), bri = C(st_bri) / 24;
	View b = view(-C(st_z), 0, 0, 0);
	int i, k;
	const int half = lit == .5f;                            /* the same turned half round, but for a pixel or so: made exact */
	b = turn(&b, 0, 0, 1, 1, C(st_rot));
	if (half) draw_half();
	if (lit > 0) for (i = 0; i < 24; i++) {
		const View v = turn(&b, 0, 0, 1, 1, spin * i / 24);
		float c[3];
		hsb(i * 15, sat, bri, 1, c);
		colour(RGB + i, 0, c[0] * 1024 + .5f, c[1] * 1024 + .5f, c[2] * 1024 + .5f);
		for (k = -8; k <= 8; k++) {
			const View o = turn(&v, 0, (half ? .25f * h : .804f * sy) + (k + .5f - lit / 2) * h, 1, 1, 0);
			box(&o, w, lit * h, RGB + i);
		}
	}
	draw_lit(3.5f / 4, -.221f, row);
}

static void line_of(const View *v, const s16 *q, float x, float y, float size_, int col)
{
	const View o = turn(v, x, y, 1, 1, 0);
	shape(&o, q, size_ / 200, col);
}
static void scene_poster(float t, Row *row)                     /* 180.18 - 206.5 */
{
	const View b = view(4.915f, 0, 0, 0);
	const float dn = C(nv_n), dv = C(nv_v), y = C(nv_y), spin = C(nv_spin), rot = C(nv_rot), text = C(nv_text);
	static float kept_x;                    /* the text only moves to the right */
	static int kept_h;
	View v;
	float s, x;
	int i;
	colour(WHITE, 256, 0, 0, 0); colour(ALPHA, round_(256 * text), 0, 0, 0);
	for (i = 0, s = 1, x = 0; i < 11; i++, x = x * 1.08f + dn, s *= 1.08f) {
		v = turn(&b, .1747f - 2.572f + x + 1.568f * s, 1.578f + .272f - 1.64f * s, s, s, 0);
		shape(&v, s_bigN, 10 / 30000.f, WHITE);
	}
	for (i = 0, s = 1, x = 0; i < 26; i++, x = x * .9643f + dv, s *= .9643f) {
		v = turn(&b, .1747f - 4.09f + x + 3.035f * s, 1.578f + 2.262f - 3.41f * s, s, s, 0);
		shape(&v, s_bigV, 10 / 30000.f, WHITE);
	}
	v = turn(&b, C(nv_tx), -1.504f, .06667f, .06667f, 70);
	if (text > 0 && kept_h == H) draw_kept(v.ox - kept_x);
	else if (text > 0) {
		const int from = draw_mark();
		line_of(&v, s_nv, -4.58f, -4.426f, 1.691f, ALPHA); line_of(&v, s_nv15, 22.78f, -4.426f, 1.691f, ALPHA);
		line_of(&v, s_color, -3.08f, -8.52f, .94f, ALPHA); line_of(&v, s_march, -1.4f, -12.4f, .94f, ALPHA);
		line_of(&v, s_url, -.2f, -16.2f, .94f, ALPHA);
		draw_keep(from); kept_x = v.ox; kept_h = H;
	}
	v = view(10, 0, 0, 0);
	v = turn(&v, 4.12f, -3.5f, 1, 1, rot);
	for (i = 0; i < 36; i++) {
		const View o = turn(&v, 0, 0, 1, 1, spin * i / 36);
		const float d = 325.1f / 36 * i * RAD;
		const View p = turn(&o, .38f * sin_(d), .38f * cos_(d) + y, 1, 1, 0);
		float c[3];
		hsb(20 * i, 1, .393f / 36, .7f, c);
		colour(RGB + i, 0, c[0] * 1024 + .5f, c[1] * 1024 + .5f, c[2] * 1024 + .5f);
		box(&p, 70.6f, 6.8f, RGB + i);
	}
	draw_lit(GRADED(.88f, 1.85f), row);
}
static void show_colours(float t, Row *row)
{
	if (t < 156.70588f) scene_ribbons(t, row);
	else if (t < 175.29412f) scene_wheel(t, row);
	else if (t < 180.17647f) scene_stripes(t, row);
	else scene_poster(t, row);
}

/* who made what: before the start, and at the end, where the original's picture is black */
static void centred(const View *v, const s16 *q, float y, float size_)
{
	line_of(v, q, shape_width(q) * size_ * (-.5f / 200), y, size_, FREE);
}
void show_card(int end, float light, Row *row)
{
	const View v = view(4, 0, 0, 0);                        /* about 5.9 x 3.3 */
	const int l = round_(256 * light);
	colour(FREE, l, l, l, l);
	centred(&v, s_title, .85f, .1f);
	centred(&v, s_by, .42f, .085f); centred(&v, s_by1, .14f, .085f); centred(&v, s_by2, -.14f, .085f);
	centred(&v, s_port, -.62f, .085f); centred(&v, s_port1, -.88f, .06f);
	if (!end) centred(&v, s_key, -1.4f, .06f);
	show(GREY, 0, 0, 0, row);
}
