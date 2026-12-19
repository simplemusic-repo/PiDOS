#ifndef PIDOS_LINES_H
#define PIDOS_LINES_H
/* lines.c: the picture of the video card on another core */
struct svga_t;
extern int  pidos_lines_put(struct svga_t *svga);
extern void pidos_lines_finish(void);
extern void pidos_lines_forget(struct svga_t *svga);
extern int  pidos_lines_off, pidos_lines_colours;
#endif
