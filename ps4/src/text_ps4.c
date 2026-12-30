/*
 * Text on the PS4 (text.h): a font of the app's own (pkg/font.ttf), through stb_truetype, as where the system keeps its fonts differs
 * between the PS4 and the PS5. Each glyph is rendered at the canvas's size the first time it is drawn, kept, and blended into the
 * canvas, as the PS3's app does. Sizes and positions given and returned are the layout's.
 */
#include "text.h"
#include "ps4.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma clang diagnostic pop

#ifndef FONT_PATH
#define FONT_PATH "/app0/font.ttf"
#endif
/* The font is wider than the other consoles', which the layout is made for */
#define FONT_SCALE 0.9f
#define CACHE_SLOTS 4096

typedef struct
{
    unsigned code;
    int size; /* in the canvas's pixels */
    int used;
    int width, height, left, top, advance;
    uint8_t *alpha; /* width x height, null for a glyph with nothing to draw */
} glyph;

static buf font_file;
static stbtt_fontinfo font;
static int ready;
static glyph cache[CACHE_SLOTS];

int text_init(void)
{
    if (read_file(FONT_PATH, &font_file) < 0 || !stbtt_InitFont(&font, (const unsigned char *)font_file.data, 0))
        return -1;
    ready = 1;
    return 0;
}

static void raster(glyph *g)
{
    if (!ready)
        return;
    float scale = stbtt_ScaleForMappingEmToPixels(&font, g->size * FONT_SCALE);
    int advance, bearing, x0, y0, x1, y1, index = stbtt_FindGlyphIndex(&font, (int)g->code);
    /* A character the font does not have */
    if (!index)
        index = stbtt_FindGlyphIndex(&font, '?');
    stbtt_GetGlyphHMetrics(&font, index, &advance, &bearing);
    g->advance = (int)(advance * scale + 0.5f);
    stbtt_GetGlyphBitmapBox(&font, index, scale, scale, &x0, &y0, &x1, &y1);
    if (x1 <= x0 || y1 <= y0)
        return;
    g->left = x0;
    g->top = -y0;
    g->width = x1 - x0;
    g->height = y1 - y0;
    g->alpha = malloc((size_t)g->width * g->height);
    if (g->alpha)
        stbtt_MakeGlyphBitmap(&font, g->alpha, g->width, g->height, g->width, scale, scale, index);
}

/* The glyph for code at size (the canvas's pixels), drawn the first time it is asked for */
static const glyph *glyph_for(unsigned code, int size)
{
    unsigned slot = (code * 31u + (unsigned)size * 7919u) % CACHE_SLOTS;
    for (unsigned probes = 0; probes < CACHE_SLOTS; probes++, slot = (slot + 1) % CACHE_SLOTS)
    {
        glyph *g = &cache[slot];
        if (g->used && g->code == code && g->size == size)
            return g;
        if (g->used)
            continue;
        memset(g, 0, sizeof(*g));
        g->used = 1;
        g->code = code;
        g->size = size;
        raster(g);
        return g;
    }
    return 0;
}

/* The next character of UTF-8 text, moving s past it */
static unsigned next_code(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned c = *p++;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more)
        c &= 0x3F >> more;
    for (; more && (*p & 0xC0) == 0x80; more--)
        c = c << 6 | (*p++ & 0x3F);
    *s = (const char *)p;
    return c;
}

static int canvas_size(int size)
{
    int scaled = (int)(size * CANVAS_SCALE + 0.5f);
    return scaled < 1 ? 1 : scaled;
}

void text_draw(int x, int baseline, unsigned color, int size, const char *s)
{
    int pen = (int)(x * CANVAS_SCALE + 0.5f), line = (int)(baseline * CANVAS_SCALE + 0.5f);
    int scaled = canvas_size(size);
    while (*s)
    {
        const glyph *g = glyph_for(next_code(&s), scaled);
        if (!g)
            continue;
        for (int yy = 0; g->alpha && yy < g->height; ++yy)
        {
            int py = line - g->top + yy;
            if (py < 0 || py >= CANVAS_HEIGHT)
                continue;
            uint32_t *row = ps4_canvas + (size_t)py * CANVAS_WIDTH;
            for (int xx = 0; xx < g->width; ++xx)
            {
                int px = pen + g->left + xx;
                unsigned a = g->alpha[yy * g->width + xx];
                if (!a || px < 0 || px >= CANVAS_WIDTH)
                    continue;
                uint32_t old = row[px], result = 0;
                for (unsigned shift = 0; shift < 24; shift += 8)
                {
                    unsigned fg = (color >> shift) & 255, bg = (old >> shift) & 255;
                    result |= ((fg * a + bg * (255 - a) + 127) / 255) << shift;
                }
                row[px] = result;
            }
        }
        pen += g->advance;
    }
}

void text_drawf(int x, int baseline, unsigned color, int size, const char *format, ...)
{
    char s[512];
    va_list args;
    va_start(args, format);
    vsnprintf(s, sizeof(s), format, args);
    va_end(args);
    text_draw(x, baseline, color, size, s);
}

int text_width(int size, const char *s)
{
    int scaled = canvas_size(size), width = 0;
    while (*s)
    {
        const glyph *g = glyph_for(next_code(&s), scaled);
        if (g)
            width += g->advance;
    }
    return (int)(width / CANVAS_SCALE + 0.5f);
}

int text_centred_baseline(int middle, int size)
{
    /* How high capitals stand above the baseline: the H's, as drawn */
    float capitals = size * 0.7f;
    const glyph *h = glyph_for('H', canvas_size(size));
    if (h && h->alpha)
        capitals = (float)h->top / CANVAS_SCALE;
    return middle + (int)(capitals / 2 + 0.5f);
}
