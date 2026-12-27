/* The demo on the PC.  host FROM TO STEP [card|end]: a picture each STEP seconds, as PPM on stdout.
   host audio MOD SECONDS: what Paula would play, 48 kHz stereo, 16 bits; TICK=705 in the
   environment: with libopenmpt's rounded tick, to compare with it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"
#include "show.h"
#include "player.h"

static u8 out[MAXW * MAXH][3];
static int rows;
static char seen[MAXH];
static void *big(unsigned long n) { return aligned_alloc(16, (n + 15) & ~15ul) ? memset(aligned_alloc(16, (n + 15) & ~15ul), 0, n) : 0; }
static void row(int y, const u32 *l)
{
	int x;
	if (y < 0 || y >= H || seen[y]++) { fprintf(stderr, "row %d again\n", y); exit(2); }
	rows++;
	for (x = 0; x < W; x++) {
		const int c = l[x >> 1] >> (x & 1 ? 0 : 16) & 0xffff;
		out[y * W + x][0] = (c >> 11) * 255 / 31; out[y * W + x][1] = (c >> 5 & 63) * 255 / 63; out[y * W + x][2] = (c & 31) * 255 / 31;
	}
}
static int audio(const char *name, double seconds)
{
	static u8 mod[2 << 20];
	static struct { const signed char *p; double pos, len; } v[4];
	FILE *f = fopen(name, "rb");
	double due = 0;
	long n, s;
	int i;
	if (!f || !mod_init(mod, fread(mod, 1, sizeof mod, f))) return 1;
	for (n = seconds * 48000, s = 0; s < n; s++) {
		short o[2]; int m[2] = { 0, 0 };
		if (s >= due) {
			due += getenv("TICK") ? atof(getenv("TICK")) : 2.5 / MOD_TEMPO * 48000;
			mod_tick();
			for (i = 0; i < 4; i++) if (mod_ch[i].trig) { v[i].p = mod_ch[i].ptr; v[i].pos = 0; v[i].len = mod_ch[i].len * 2; }
		}
		for (i = 0; i < 4; i++) if (v[i].p && mod_ch[i].per) {
			m[(i + 1) >> 1 & 1] += v[i].p[(long)v[i].pos] * mod_ch[i].vol;
			v[i].pos += 3546895. / mod_ch[i].per / 48000;
			while (v[i].pos >= v[i].len) { v[i].pos -= v[i].len; v[i].p = mod_ch[i].lptr; v[i].len = (mod_ch[i].llen ? mod_ch[i].llen : 1) * 2; }
		}
		o[0] = m[0] * 2; o[1] = m[1] * 2; fwrite(o, 2, 2, stdout);
	}
	return 0;
}
int main(int argc, char **argv)
{
	double t, to, step;
	if (argc == 4 && !strcmp(argv[1], "audio")) return audio(argv[2], atof(argv[3]));
	if (argc < 4 || !show_init(big, getenv("HIRES") != 0)) return 1;
	for (t = atof(argv[1]), to = atof(argv[2]), step = atof(argv[3]); t < to; t += step) {
		rows = 0; memset(seen, 0, sizeof seen);
		if (argc > 4) show_card(argv[4][0] == 'e', minf(1, t), row); else show_frame(t, row);
		if (draw_lost) { fprintf(stderr, "%.2f: %d shapes lost\n", t, draw_lost); draw_lost = 0; }
		if (rows != H) { fprintf(stderr, "%d rows\n", rows); exit(2); }
		printf("P6 %d %d 255\n", W, H); fwrite(out, 3, W * H, stdout);
	}
#ifdef TALLY
	{ extern long tally[]; int i; for (i = 0; i < 6; i++) fprintf(stderr, " %ld", (long)(tally[i] / ((to - atof(argv[1])) / step))); fprintf(stderr, "\n"); }
#endif
	return 0;
}
