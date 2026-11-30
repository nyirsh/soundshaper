/*
 * Text on the PS3 (text.h): the system's sans-serif through cellFont (FreeType), set up as vitals' PS3 app does it
 * (ps3/vitals-app/src/font_ps3.c). Each glyph is rendered at the canvas's size (the layout's size times ps3_scale) the first time it is
 * drawn, kept, and blended into the canvas. Sizes and positions given and returned are the layout's.
 */
#include "text.h"
#include "ps3.h"

#include <cell/font.h>
#include <cell/fontFT.h>
#include <cell/sysmodule.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SURFACE_SIDE 192
#define PEN_X 48
#define PEN_Y 32
#define CACHE_SLOTS 2048

typedef struct
{
    unsigned code;
    int size; /* in the canvas's pixels */
    int used;
    int width, height, left, top, advance;
    uint8_t *alpha; /* width x height, null for a glyph with nothing to draw */
} glyph;

static const CellFontLibrary *library;
static CellFont font;
static CellFontRenderer renderer;
static uint32_t *file_cache;
static uint8_t surface_pixels[SURFACE_SIDE * SURFACE_SIDE];
static int ready;
static int current_size;
static glyph cache[CACHE_SLOTS];

static void *allocate(void *object, uint32_t size) { (void)object; return malloc(size); }
static void release(void *object, void *pointer) { (void)object; free(pointer); }
static void *resize(void *object, void *pointer, uint32_t size) { (void)object; return realloc(pointer, size); }
static void *allocate_zeroed(void *object, uint32_t count, uint32_t size) { (void)object; return calloc(count, size); }

int text_init(void)
{
    if (cellSysmoduleLoadModule(CELL_SYSMODULE_FONT) < 0 || cellSysmoduleLoadModule(CELL_SYSMODULE_FREETYPE) < 0 ||
        cellSysmoduleLoadModule(CELL_SYSMODULE_FONTFT) < 0)
        return -1;
    file_cache = memalign(128, 1024 * 1024);
    if (!file_cache)
        return -1;
    CellFontConfig config;
    CellFontConfig_initialize(&config);
    config.FileCache.buffer = file_cache;
    config.FileCache.size = 1024 * 1024;
    if (cellFontInit(&config) != CELL_OK)
        return -1;
    CellFontLibraryConfigFT ft;
    CellFontLibraryConfigFT_initialize(&ft);
    ft.MemoryIF.Malloc = allocate;
    ft.MemoryIF.Free = release;
    ft.MemoryIF.Realloc = resize;
    ft.MemoryIF.Calloc = allocate_zeroed;
    if (cellFontInitLibraryFreeType(&ft, &library) != CELL_OK)
        return -1;
    CellFontType type;
    type.type = CELL_FONT_TYPE_DEFAULT_SANS_SERIF;
    type.map = CELL_FONT_MAP_UNICODE;
    if (cellFontOpenFontset(library, &type, &font) != CELL_OK || cellFontSetResolutionDpi(&font, 72, 72) != CELL_OK)
        return -1;
    CellFontRendererConfig renderer_config;
    CellFontRendererConfig_initialize(&renderer_config);
    CellFontRendererConfig_setAllocateBuffer(&renderer_config, 64 * 1024, 512 * 1024);
    if (cellFontCreateRenderer(library, &renderer_config, &renderer) != CELL_OK || cellFontBindRenderer(&font, &renderer) != CELL_OK)
        return -1;
    ready = 1;
    return 0;
}

/* One character at size pixels into g: rendered at a known pen position, and where libfont puts its image says how it sits */
static void raster(glyph *g)
{
    if (!ready)
        return;
    if (g->size != current_size)
    {
        if (cellFontSetScalePixel(&font, (float)g->size, (float)g->size) != CELL_OK ||
            cellFontSetupRenderScalePixel(&font, (float)g->size, (float)g->size) != CELL_OK)
            return;
        current_size = g->size;
    }
    CellFontHorizontalLayout layout;
    if (cellFontGetHorizontalLayout(&font, &layout) != CELL_OK)
        return;
    CellFontRenderSurface surface;
    memset(surface_pixels, 0, sizeof(surface_pixels));
    cellFontRenderSurfaceInit(&surface, surface_pixels, SURFACE_SIDE, 1, SURFACE_SIDE, SURFACE_SIDE);
    cellFontRenderSurfaceSetScissor(&surface, 0, 0, SURFACE_SIDE, SURFACE_SIDE);
    CellFontGlyphMetrics metrics;
    CellFontImageTransInfo image;
    /* The pen at PEN_X, the line's top at PEN_Y: its baseline is baseLineY below */
    if (cellFontRenderCharGlyphImage(&font, g->code, &surface, (float)PEN_X, (float)PEN_Y, &metrics, &image) != CELL_OK)
        return;
    g->advance = (int)(metrics.Horizontal.advance + 0.5f);
    if (!image.Image || image.imageWidth == 0 || image.imageHeight == 0)
        return;
    ptrdiff_t at = (const uint8_t *)image.Surface - surface_pixels;
    if (at < 0 || at >= (ptrdiff_t)sizeof(surface_pixels))
        return;
    int baseline = PEN_Y + (int)(layout.baseLineY + 0.5f);
    g->left = (int)(at % SURFACE_SIDE) - PEN_X;
    g->top = baseline - (int)(at / SURFACE_SIDE);
    g->width = (int)image.imageWidth;
    g->height = (int)image.imageHeight;
    g->alpha = malloc((size_t)g->width * g->height);
    if (!g->alpha)
        return;
    for (int y = 0; y < g->height; ++y)
        memcpy(g->alpha + y * g->width, image.Image + y * image.imageWidthByte, (size_t)g->width);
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
    int scaled = (int)(size * ps3_scale + 0.5f);
    return scaled < 1 ? 1 : scaled;
}

void text_draw(int x, int baseline, unsigned color, int size, const char *s)
{
    int pen = ps3_left + (int)(x * ps3_scale + 0.5f), line = ps3_top + (int)(baseline * ps3_scale + 0.5f);
    int scaled = canvas_size(size);
    while (*s)
    {
        const glyph *g = glyph_for(next_code(&s), scaled);
        if (!g)
            continue;
        for (int yy = 0; g->alpha && yy < g->height; ++yy)
        {
            int py = line - g->top + yy;
            if (py < 0 || py >= ps3_canvas_height)
                continue;
            uint32_t *row = ps3_canvas + (size_t)py * ps3_canvas_width;
            for (int xx = 0; xx < g->width; ++xx)
            {
                int px = pen + g->left + xx;
                unsigned a = g->alpha[yy * g->width + xx];
                if (!a || px < 0 || px >= ps3_canvas_width)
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
    return (int)(width / ps3_scale + 0.5f);
}

int text_centred_baseline(int middle, int size)
{
    /* How high capitals stand above the baseline: the H's, as drawn */
    float capitals = size * 0.7f;
    const glyph *h = glyph_for('H', canvas_size(size));
    if (h && h->alpha)
        capitals = h->top / ps3_scale;
    return middle + (int)(capitals / 2 + 0.5f);
}
