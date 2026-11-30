#ifndef SOUNDSHAPER_TEXT_H
#define SOUNDSHAPER_TEXT_H

/* 0, or below 0 when the system font cannot be opened: then vita2d's own font is used, scaled */
int text_init(void);

void text_draw(int x, int baseline, unsigned color, int size, const char *s);
void text_drawf(int x, int baseline, unsigned color, int size, const char *format, ...);
int text_width(int size, const char *s);

/* The baseline that centres capitals on middle */
int text_centred_baseline(int middle, int size);

#endif
