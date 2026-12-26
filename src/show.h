int show_init(void *(*big)(unsigned long));     /* 0: no memory */
void show_frame(float t, Row *row);             /* the picture at t seconds of the music */
void show_card(int end, float light, Row *row); /* the credits: before the start (0) and after the end (1) */
#define SHOW_END 206.5f                         /* here the original's last picture has gone black */
#define SHOW_LEN 214.4f
