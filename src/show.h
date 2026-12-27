int show_init(void *(*big)(unsigned long), int hires);     /* 0: no memory */
void show_frame(float t, Row *row);             /* the picture at t seconds of the music */
void show_ahead(void);          /* while nothing moves: what later scenes would have to make, about 2 s */
void show_card(int end, float light, Row *row); /* the credits: before the start (0) and after the end (1) */
#define SHOW_END 206.5f                         /* here the original's last picture has gone black */
#define SHOW_LEN 214.4f
/* for the statistics: from when, what (show_frame() and show_colours() change there) */
#define SHOW_SCENES { 0, "squares" }, { 26.67f, "dots" }, { 31.62f, "lace" }, { 39.26f, "cubes" }, { 48.71f, "the eye" }, { 50.82f, "triangles" }, \
	{ 67.76f, "rings" }, { 89.65f, "torus" }, { 106.46f, "sunflower" }, { 135.2f, "ribbons" }, { 156.7f, "colour wheel" }, { 175.3f, "stripes" }, \
	{ 180.18f, "posters" }, { SHOW_END, "end card" }
