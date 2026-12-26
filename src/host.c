/* The demo on the PC.  host FROM TO STEP [card|end]: a picture each STEP seconds, as PPM on stdout. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"
#include "show.h"

static u8 out[H][W][3];
static int rows;
static void *big(unsigned long n) { return aligned_alloc(16, (n + 15) & ~15ul) ? memset(aligned_alloc(16, (n + 15) & ~15ul), 0, n) : 0; }
static void row(int y, const u32 *l)
{
	int x;
	if (y != rows++) { fprintf(stderr, "row %d out of order\n", y); exit(2); }
	for (x = 0; x < W; x++) {
		const int c = l[x >> 1] >> (x & 1 ? 0 : 16) & 0xffff;
		out[y][x][0] = (c >> 11) * 255 / 31; out[y][x][1] = (c >> 5 & 63) * 255 / 63; out[y][x][2] = (c & 31) * 255 / 31;
	}
}
int main(int argc, char **argv)
{
	double t, to, step;
	if (argc < 4 || !show_init(big)) return 1;
	for (t = atof(argv[1]), to = atof(argv[2]), step = atof(argv[3]); t < to; t += step) {
		rows = 0;
		if (argc > 4) show_card(argv[4][0] == 'e', minf(1, t), row); else show_frame(t, row);
		if (draw_lost) { fprintf(stderr, "%.2f: %d shapes lost\n", t, draw_lost); draw_lost = 0; }
		if (rows != H) { fprintf(stderr, "%d rows\n", rows); exit(2); }
		printf("P6 %d %d 255\n", W, H); fwrite(out, 1, sizeof out, stdout);
	}
	return 0;
}
