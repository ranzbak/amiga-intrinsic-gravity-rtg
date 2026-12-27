/* src/ammx.S: the loops of draw.c, bit for bit the same */
/* A record is an edge, or a disc (col & DISC). It hangs in the list of the band where it starts, and moves on to the
   next band with what is left of it. */
typedef struct { int x, dx; s16 y0, y1; u16 next, col; } Rec;   /* x: 1/4096 pixel, dx: a row; y: 1/16 row; disc: dx its radius, y1 its middle */
/* rows of a black triangle, 8 * cells pixels wide, off the brightness at p. Three sides: how far inside of each the first pixel
   is, one = a pixel (v[0] less 2 one), and how that changes by a pixel and by a row; light: 256 * 256 / one, a copy's part of that */
struct am_tri { s16 v[3], dx[3], dy[3], one, light; };
/* the same for a black dot: x, y: from its middle to the first pixel, and step: a pixel, all times 16 sqrt(light / 2 r) */
struct am_dot { s16 x, y, step, middle, light; };
#ifdef __mc68000__
void am_edge(Rec *r, Px *p, u8 *m, const Px *c, int till, int stride);
typedef struct { int h, left, right; Px *p; u8 *m; const Px *c; } Side;       /* an edge within one row, h/16 high */
void am_sides(const Side *s, int n);
const int *am_stamp(const int *s, Px *p, int rows, int stride, const Px *c);
void am_tri(const struct am_tri *t, u8 *p, int rows, int cells, int stride);
void am_dot(const struct am_dot *t, u8 *p, int rows, int cells, int stride);
void am_light(u8 *p, const u8 *m, u32 *out, int cells);  /* a line of brightness to pixels, and white again; m: the marked cells */
struct am_line { Px *p; u8 *m; u32 *out; const Px *bg; int cells; const void *even, *odd; const s16 *by; };
typedef void Line(const struct am_line *);
Line am_grey, am_xor, am_masked, am_layers, am_curves, am_poster;
#endif
