#include "player.h"

Chan mod_ch[4];
static const unsigned char *md;
static const signed char *smp[32];
static unsigned char tick, speed, row, pos, npos;

static unsigned w16(const unsigned char *p) { return p[0] << 8 | p[1]; }

int mod_init(const unsigned char *mod, unsigned long size)
{
	unsigned long off;
	int i, npat = 0;

	if (size < 1084 || mod[1080] != 'M' || mod[1082] != 'K' || !mod[950] || mod[950] > 128)
		return 0;
	md = mod; npos = mod[950];
	for (i = 0; i < 128; i++)
		if (mod[952 + i] >= npat) npat = mod[952 + i] + 1;
	off = 1084 + npat * 1024UL;
	for (i = 1; i < 32; i++) {
		smp[i] = (const signed char *)mod + off;
		off += w16(mod + 20 + (i - 1) * 30 + 22) * 2UL;
	}
	if (off > size) return 0;
	tick = row = pos = 0; speed = 6;
	return 1;
}

static void start(Chan *c, unsigned skip)       /* skip: words */
{
	const unsigned char *h = md + 20 + (c->ins - 1) * 30;

	c->ptr = smp[c->ins]; c->len = w16(h + 22);
	c->lptr = c->ptr + w16(h + 26) * 2UL; c->llen = w16(h + 28);
	if (c->llen > 1) c->len = w16(h + 26) + c->llen;
	else c->lptr = c->ptr;
	if (skip < c->len) { c->ptr += skip * 2; c->len -= skip; }
	c->trig = 1;
}

void mod_tick(void)
{
	Chan *c = mod_ch;
	int i;

	for (i = 0; i < 4; i++) c[i].trig = 0;
	if (pos >= npos) {                      /* the end: silence */
		for (i = 0; i < 4; i++) c[i].vol = 0;
		return;
	}
	if (!tick) {
		const unsigned char *p = md + 1084 + md[952 + pos] * 1024UL + row * 16;
		for (i = 0; i < 4; i++, c++, p += 4) {
			const int ins = (p[0] & 0xF0) | p[2] >> 4, per = (p[0] & 15) << 8 | p[1], eff = p[2] & 15, par = p[3];
			if (ins && ins < 32) { c->ins = ins; c->vol = md[20 + (ins - 1) * 30 + 25]; }
			if (eff == 0xC) c->vol = par > 64 ? 64 : par;
			if (eff == 0xF && par && par < 32) speed = par;
			if (per && c->ins) { c->per = per; start(c, eff == 9 ? par << 7 : 0); }
		}
	}
	if (++tick >= speed) {
		tick = 0;
		if (++row == 64) { row = 0; pos++; }
	}
}
