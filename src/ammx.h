/* src/ammx.S: the loops of draw.c, bit for bit the same */
/* A record is an edge, or a disc (col & DISC). It hangs in the list of the band where it starts, and moves on to the
   next band with what is left of it. */
typedef struct { int x, dx; s16 y0, y1; u16 next, col; } Rec;   /* x: 1/4096 pixel, dx: a row; y: 1/16 row; disc: dx its radius, y1 its middle */
#ifdef __mc68000__
void am_edge(Rec *r, Px *p, u8 *m, const Px *c, int till, int stride);
typedef struct { int h, left, right; Px *p; u8 *m; const Px *c; } Side;       /* an edge within one row, h/16 high */
void am_sides(const Side *s, int n);
const int *am_stamp(const int *s, Px *p, int rows, int stride, const Px *c);
struct am_line { Px *p; u8 *m; u32 *out; const Px *bg; int cells; const u16 *even, *odd; };
typedef void Line(const struct am_line *);
Line am_grey, am_xor, am_masked, am_layers, am_curves, am_poster;
#endif
