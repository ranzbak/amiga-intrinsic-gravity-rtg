/* src/ammx.S: the loops of draw.c, bit for bit the same */
#ifdef __mc68000__
struct am_edge { Px *p; u8 *m; int x, dx, n; const Px *c; int step, stride; };
void am_edge(const struct am_edge *);
void am_put(Px *p, u8 *m, int left, int right, int h, const Px *c);
const int *am_stamp(const int *s, Px *p, int rows, int stride, const Px *c);
struct am_line { Px *p; u8 *m; u32 *out; const Px *bg; int cells; const u16 *even, *odd; };
typedef void Line(const struct am_line *);
Line am_grey, am_xor, am_masked, am_layers, am_curves, am_poster;
#endif
