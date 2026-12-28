/* The renderer. A shape is its outline: each edge adds, to the right of it, the shape's colour times the part of the
   pixel it covers. Shapes add up, so a picture is a sum: 1.0 = 4096 in each of four words a pixel (a, r, g, b).
   What the sum means is up to the resolve step at the end of each line. The numbers are whole: a closed outline
   leaves exactly nothing behind. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef short s16;
typedef struct { float x, y; } V2;
typedef union { s16 c[4]; u32 l[2]; } Px;

#ifdef HOST
#include <math.h>
#endif
#define INLINE static inline __attribute__((always_inline))
#define PI 3.14159265f

extern int W, H;               /* the picture: 640 x 360, or 1280 x 720 */
void draw_size(int w, int h);
enum { MAXW = 1280, MAXH = 720, STRIDE = MAXW + 8, BAND = 8, FX = 12, MAXREC = 60000, MAXKEPT = 3000 };

/* how a sum becomes a colour */
enum { GREY,                   /* r, clamped to 0..1 */
       XOR,                     /* 1 + 1 = 0: the original's inverting blend */
       MASKED,                  /* r: XOR; g over it: white */
       LAYERS,                  /* a: XOR, plus r where g does not hide it, plus b; all of them grey */
       CURVES,                  /* a table for each colour: curve[] */
       POSTER };                /* tone, where a (XOR) lets it through */

extern u16 curve[1024][2][4];   /* CURVES: 1/16 of the sum to its part, r, g or b, of an RGB565 pixel, in two roundings for a dither */
extern struct tone { s16 by[4], more[2][4]; } tone;     /* POSTER: a sum, or 0 for a, to 0..255: times by / 65536, and more, in two roundings */
extern int ammx;

void draw_init(void *mem, int big);     /* big: 1280 x 720; DRAW_MEM bytes, on a multiple of 16 */
extern u32 *draw_line;
#define DRAW_MEM (MAXREC * 16 + MAXW * 2 + 16 + (BAND * STRIDE + 2) * 8 + (1 << 21) + MAXKEPT * 16 + 64)
void colour(int n, int a, int r, int g, int b);         /* colour n < 64; 256 = 1.0 */
#define NEG 64                  /* col + NEG: takes the colour away */
void poly(const V2 *p, int n, int col);                 /* clockwise on the screen adds, the other way round subtracts */
void poly_edge(V2 a, V2 b, int col);                    /* one side of a poly() */
int draw_mark(void);            /* n = draw_mark(), shapes, draw_keep(n): their edges are kept; draw_kept(x): they again, x pixels to the right */
void draw_keep(int from);
void draw_kept(float right);
void disc(float x, float y, float r, int col);
void disc_fixed(int x, int y, int r, int col);  /* in 1 << FX; the caller adds to r what disc() adds */
void draw_thin(void);           /* before the shapes: bands of 4 lines, quicker for some pictures: the lace and the rings */
void draw_half(void);           /* before the shapes: this picture is the same turned half round, so only its upper half counts */
typedef void Row(int y, const u32 *rgb565);             /* a finished line, W pixels; the lines come in any order */
void draw_all(int mode, const Px *bg, Row *row);        /* bg: the sum at the left of each line, 4096 = 1.0 */
extern int draw_lost;           /* shapes that did not fit in the list */

/* without a library */
INLINE float fabs_(float x) { return __builtin_fabsf(x); }
INLINE float sqrt_(float x) { return __builtin_sqrtf(x); }
INLINE float minf(float a, float b) { return a < b ? a : b; }
INLINE float maxf(float a, float b) { return a > b ? a : b; }
INLINE float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
INLINE int round_(float x) { return (int)(x + (x < 0 ? -.5f : .5f)); }
float sin_(float x);           /* from a table */
float sin_fine(float x);
float exp_(float x);
float log_(float x);            /* x > 0 */
float atan2_(float y, float x);
INLINE float cos_(float x) { return sin_(x + PI / 2); }
INLINE float pow_(float x, float y) { return x <= 0 ? 0 : exp_(log_(x) * y); }
