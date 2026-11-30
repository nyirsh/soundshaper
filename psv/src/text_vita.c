#include "text.h"

#include <psp2/pvf.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vita2d.h>

/* The largest glyph drawn, with a pixel's margin on each side */
#define GLYPH_SIDE 96
#define CACHE_SLOTS 2048

typedef struct {
    unsigned code;
    int size;
    int used;
    vita2d_texture *texture; /* null for a glyph with nothing to draw, such as a space */
    int left, top, advance;
} glyph;

static ScePvfLibId library;
static ScePvfFontId face;
static glyph cache[CACHE_SLOTS];
static vita2d_pgf *fallback;

static void *allocate(void *context, unsigned size) { (void)context; return malloc(size); }
static void *resize(void *context, void *old, unsigned size) { (void)context; return realloc(old, size); }
static void release(void *context, void *p) { (void)context; free(p); }

int text_init(void)
{
    ScePvfInitRec init = { 0 };
    init.maxNumFonts = 1;
    init.allocFunc = allocate;
    init.reallocFunc = resize;
    init.freeFunc = release;
    ScePvfError error = 0;
    library = scePvfNewLib(&init, &error);
    if (!library || error < 0) goto fail;
    /* Sizes in pixels: as vitals sets the system's vector font up */
    if (scePvfSetEM(library, 72.0f / (10.125f * 128.0f)) < 0) goto fail;
    if (scePvfSetResolution(library, 128.0f, 128.0f) < 0) goto fail;
    ScePvfFontStyleInfo style = { 0 };
    style.languageCode = SCE_PVF_LANGUAGE_LATIN;
    style.familyCode = SCE_PVF_FAMILY_SANSERIF;
    style.style = SCE_PVF_STYLE_REGULAR;
    int index = scePvfFindOptimumFont(library, &style, &error);
    if (index < 0 || error < 0) goto fail;
    face = scePvfOpen(library, index, SCE_PVF_FILEBASEDSTREAM, &error);
    if (!face || error < 0) goto fail;
    return 0;
fail:
    if (face) scePvfClose(face);
    if (library) scePvfDoneLib(library);
    face = 0;
    library = 0;
    fallback = vita2d_load_default_pgf();
    return -1;
}

/* The glyph for code in size, drawn the first time it is asked for */
static const glyph *glyph_for(unsigned code, int size)
{
    unsigned slot = (code * 31u + (unsigned)size * 7919u) % CACHE_SLOTS;
    for (unsigned probes = 0; probes < CACHE_SLOTS; probes++, slot = (slot + 1) % CACHE_SLOTS) {
        glyph *g = &cache[slot];
        if (g->used && g->code == code && g->size == size) return g;
        if (g->used) continue;

        memset(g, 0, sizeof(*g));
        g->used = 1;
        g->code = code;
        g->size = size;
        float points = (float)size * 72.0f / 128.0f;
        ScePvfCharInfo info;
        ScePvfIrect rect = { 0 };
        memset(&info, 0, sizeof(info));
        if (scePvfSetCharSize(face, points, points) < 0 || scePvfGetCharInfo(face, (ScePvfCharCode)code, &info) < 0 ||
            scePvfGetCharImageRect(face, (ScePvfCharCode)code, &rect) < 0)
            return g;
        g->advance = (info.glyphMetrics.horizontalAdvance64 + 32) >> 6;
        g->left = (info.glyphMetrics.horizontalBearingX64 >> 6) - 1;
        g->top = (info.glyphMetrics.horizontalBearingY64 >> 6) + 1;
        int width = rect.width + 2, height = rect.height + 2;
        if (rect.width == 0 || rect.height == 0 || width > GLYPH_SIDE || height > GLYPH_SIDE) return g;

        static unsigned char alpha[GLYPH_SIDE * GLYPH_SIDE];
        memset(alpha, 0, sizeof(alpha));
        ScePvfUserImageBufferRec image = { 0 };
        image.pixelFormat = SCE_PVF_USERIMAGE_DIRECT8;
        image.xPos64 = 64 - info.glyphMetrics.horizontalBearingX64;
        image.yPos64 = 64 + info.glyphMetrics.horizontalBearingY64;
        image.rect.width = GLYPH_SIDE;
        image.rect.height = GLYPH_SIDE;
        image.bytesPerLine = GLYPH_SIDE;
        image.buffer = alpha;
        if (scePvfGetCharGlyphImage(face, (ScePvfCharCode)code, &image) < 0) return g;

        /* Its coverage as the texture's alpha, white otherwise, so that drawing it tinted gives the text's colour */
        vita2d_texture *t = vita2d_create_empty_texture_format(width, height, SCE_GXM_TEXTURE_FORMAT_U8_R111);
        if (!t) return g;
        unsigned char *pixels = vita2d_texture_get_datap(t);
        unsigned stride = vita2d_texture_get_stride(t);
        for (int y = 0; y < height; y++) memcpy(pixels + y * stride, alpha + y * GLYPH_SIDE, width);
        vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
        g->texture = t;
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
    if (more) c &= 0x3F >> more;
    for (; more && (*p & 0xC0) == 0x80; more--) c = c << 6 | (*p++ & 0x3F);
    *s = (const char *)p;
    return c;
}

static float fallback_scale(int size) { return size / 17.0f; }

void text_draw(int x, int baseline, unsigned rgb, int size, const char *s)
{
    /* 0xRRGGBB (platform.h) as vita2d's 0xAABBGGRR */
    unsigned color = RGBA8(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, 255);
    if (!face) {
        if (fallback) vita2d_pgf_draw_text(fallback, x, baseline, color, fallback_scale(size), s);
        return;
    }
    while (*s) {
        const glyph *g = glyph_for(next_code(&s), size);
        if (!g) continue;
        if (g->texture) vita2d_draw_texture_tint(g->texture, x + g->left, baseline - g->top, color);
        x += g->advance;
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
    if (!face) return fallback ? vita2d_pgf_text_width(fallback, fallback_scale(size), s) : 0;
    int width = 0;
    while (*s) {
        const glyph *g = glyph_for(next_code(&s), size);
        if (g) width += g->advance;
    }
    return width;
}

int text_centred_baseline(int middle, int size)
{
    /* How high capitals stand above the baseline: the H's, as drawn */
    int capitals = (int)(size * 0.7f + 0.5f);
    if (face) {
        const glyph *h = glyph_for('H', size);
        if (h && h->texture) capitals = h->top - 1;
    }
    return middle + capitals / 2;
}
