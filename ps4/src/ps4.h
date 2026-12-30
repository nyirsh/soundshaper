#ifndef SOUNDSHAPER_PS4_H
#define SOUNDSHAPER_PS4_H

#include <stdint.h>

/* What the PS4's files share: the canvas the app's 960x544 layout is drawn in (canvas_ps4.c, text_ps4.c), 0xRRGGBB, at twice its size.
   That is 8 rows more than the screen has, which platform_ps4.c leaves out: 4 above and 4 below, where the layout has nothing */
#define SCREEN_ROWS 1080
#define CANVAS_WIDTH 1920
#define CANVAS_HEIGHT 1088
#define CANVAS_SCALE 2

extern uint32_t ps4_canvas[CANVAS_WIDTH * CANVAS_HEIGHT];

#endif
