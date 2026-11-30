#ifndef SOUNDSHAPER_PS3_H
#define SOUNDSHAPER_PS3_H

#include <stdint.h>

/* What platform_ps3.c sets up for text_ps3.c: the canvas, 0xRRGGBB pixels, and where the 960x544 layout is in it, how big */
extern uint32_t *ps3_canvas;
extern int ps3_canvas_width, ps3_canvas_height;
extern float ps3_scale;
extern int ps3_left, ps3_top;

#endif
