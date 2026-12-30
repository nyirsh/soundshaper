/*
 * Drawing on the PS4 (platform.h's gfx_ functions, but for gfx_end), as the PS3's app does it: in software, into a canvas in memory,
 * which platform_ps4.c shows. The layout is drawn at twice its size, so its text is drawn at the screen's resolution. Nothing in here
 * or in text_ps4.c is the console's, so tests/preview_main.c runs them on a computer.
 */
#include "ps4.h"

#include <stdlib.h>

#include "platform.h"
#include "shape.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

uint32_t ps4_canvas[CANVAS_WIDTH * CANVAS_HEIGHT];

/* ---- Drawing: the layout's pixels to the canvas's ---- */

static inline int to_x(float x) { return (int)(x * CANVAS_SCALE + 0.5f); }
static inline int to_y(float y) { return (int)(y * CANVAS_SCALE + 0.5f); }

/* A rectangle in the canvas's pixels, clipped to it */
static void fill(int x0, int y0, int x1, int y1, uint32_t color)
{
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > CANVAS_WIDTH)
        x1 = CANVAS_WIDTH;
    if (y1 > CANVAS_HEIGHT)
        y1 = CANVAS_HEIGHT;
    for (int y = y0; y < y1; y++)
    {
        uint32_t *row = ps4_canvas + (size_t)y * CANVAS_WIDTH;
        for (int x = x0; x < x1; x++)
            row[x] = color;
    }
}

void gfx_begin(unsigned clear)
{
    fill(0, 0, CANVAS_WIDTH, CANVAS_HEIGHT, clear);
}

void gfx_rect(int x, int y, int w, int h, unsigned color)
{
    fill(to_x(x), to_y(y), to_x(x + w), to_y(y + h), color);
}

void gfx_line(float x0, float y0, float x1, float y1, float width, unsigned color)
{
    shape_draw(ps4_canvas, CANVAS_WIDTH, CANVAS_HEIGHT, x0 * CANVAS_SCALE, y0 * CANVAS_SCALE, x1 * CANVAS_SCALE, y1 * CANVAS_SCALE,
               width * CANVAS_SCALE / 2, color);
}

void gfx_circle(int x, int y, int radius, unsigned color) { gfx_line(x, y, x, y, 2 * radius, color); }

struct gfx_image
{
    int width, height;
    uint32_t pixels[]; /* 0xRRGGBB */
};

gfx_image *gfx_image_load(const unsigned char *data, size_t len)
{
    int w, h, channels;
    unsigned char *rgb = stbi_load_from_memory(data, (int)len, &w, &h, &channels, 3);
    if (!rgb)
        return 0;
    gfx_image *image = malloc(sizeof(gfx_image) + (size_t)w * h * sizeof(uint32_t));
    if (image)
    {
        image->width = w;
        image->height = h;
        for (size_t i = 0; i < (size_t)w * h; i++)
            image->pixels[i] = (uint32_t)rgb[i * 3] << 16 | (uint32_t)rgb[i * 3 + 1] << 8 | rgb[i * 3 + 2];
    }
    stbi_image_free(rgb);
    return image;
}

int gfx_image_width(const gfx_image *image) { return image->width; }

int gfx_image_height(const gfx_image *image) { return image->height; }

/* Two pixels mixed, weight w (0 to 256) of the second */
static inline uint32_t mix(uint32_t a, uint32_t b, uint32_t w)
{
    uint32_t rb = (((a & 0xff00ffu) * (256 - w) + (b & 0xff00ffu) * w) >> 8) & 0xff00ffu;
    uint32_t g = (((a & 0x00ff00u) * (256 - w) + (b & 0x00ff00u) * w) >> 8) & 0x00ff00u;
    return rb | g;
}

void gfx_image_draw(const gfx_image *image, float x, float y, float scale)
{
    int x0 = to_x(x), y0 = to_y(y), x1 = to_x(x + image->width * scale), y1 = to_y(y + image->height * scale);
    if (x1 <= x0 || y1 <= y0)
        return;
    /* Bilinear, from the canvas's pixel back to the image's */
    float step_x = (float)image->width / (x1 - x0), step_y = (float)image->height / (y1 - y0);
    for (int py = y0 < 0 ? 0 : y0; py < y1 && py < CANVAS_HEIGHT; py++)
    {
        float fy = (py - y0 + 0.5f) * step_y - 0.5f;
        if (fy < 0)
            fy = 0;
        int sy = (int)fy, ny = sy + 1 < image->height ? sy + 1 : sy;
        uint32_t wy = (uint32_t)((fy - sy) * 256);
        const uint32_t *top = image->pixels + (size_t)sy * image->width, *bottom = image->pixels + (size_t)ny * image->width;
        uint32_t *row = ps4_canvas + (size_t)py * CANVAS_WIDTH;
        for (int px = x0 < 0 ? 0 : x0; px < x1 && px < CANVAS_WIDTH; px++)
        {
            float fx = (px - x0 + 0.5f) * step_x - 0.5f;
            if (fx < 0)
                fx = 0;
            int sx = (int)fx, nx = sx + 1 < image->width ? sx + 1 : sx;
            uint32_t wx = (uint32_t)((fx - sx) * 256);
            row[px] = mix(mix(top[sx], top[nx], wx), mix(bottom[sx], bottom[nx], wx), wy);
        }
    }
}

void gfx_image_free(gfx_image *image) { free(image); }
