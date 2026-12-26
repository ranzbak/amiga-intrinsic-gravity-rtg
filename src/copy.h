/* A line to the card, whose memory is slow: 8 pixels at a time. was: for each 8 pixels of this screen the colour (two pixels)
   that all of them have there now, or MIXED. When they have it already, there is nothing to write. */
#define MIXED 0xffff0000u                       /* no colour: the two pixels of one differ by a dither at most */
INLINE void to_card(u32 *d, const u32 *s, u32 *was, int n)
{
	do {
		const u32 a = s[0];
		if (a == s[1] && a == s[2] && a == s[3]) {
			if (*was == a) { d += 4; s += 4; was++; continue; }
			*was = a;
		} else *was = MIXED;
		was++;
		d[0] = a; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d += 4; s += 4;
	} while (--n);
}
