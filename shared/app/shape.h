#ifndef SOUNDSHAPER_SHAPE_H
#define SOUNDSHAPER_SHAPE_H

#include <stdint.h>

/*
 * Lines with round ends, and circles (a line from a point to itself), with smooth edges: what every console's gfx_line and gfx_circle
 * draw. Positions and radius are in the screen's pixels.
 */

/* How much of the pixel whose middle is x, y the line covers: 0 to 256 */
static inline unsigned shape_cover(float x, float y, float x0, float y0, float x1, float y1, float radius)
{
    float dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy, along = 0;
    if (length > 0)
    {
        along = ((x - x0) * dx + (y - y0) * dy) / length;
        along = along < 0 ? 0 : along > 1 ? 1 : along;
    }
    float ox = x - x0 - along * dx, oy = y - y0 - along * dy, away = ox * ox + oy * oy, inside = radius - 0.5f, outside = radius + 0.5f;
    if (away >= outside * outside)
        return 0;
    if (inside > 0 && away <= inside * inside)
        return 256;
    return (unsigned)((outside - __builtin_sqrtf(away)) * 256);
}

/* The line drawn into a canvas of 0xRRGGBB pixels */
static inline void shape_draw(uint32_t *canvas, int width, int height, float x0, float y0, float x1, float y1, float radius, uint32_t color)
{
    float low_x = x0 < x1 ? x0 : x1, high_x = x0 < x1 ? x1 : x0, low_y = y0 < y1 ? y0 : y1, high_y = y0 < y1 ? y1 : y0;
    int left = (int)(low_x - radius) - 1, right = (int)(high_x + radius) + 2, top = (int)(low_y - radius) - 1, bottom = (int)(high_y + radius) + 2;
    if (left < 0)
        left = 0;
    if (top < 0)
        top = 0;
    if (right > width)
        right = width;
    if (bottom > height)
        bottom = height;
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++)
        {
            uint32_t w = shape_cover(x + 0.5f, y + 0.5f, x0, y0, x1, y1, radius);
            uint32_t *at = canvas + (size_t)y * width + x;
            if (w >= 256)
                *at = color;
            else if (w)
                *at = ((((*at & 0xff00ffu) * (256 - w) + (color & 0xff00ffu) * w) >> 8) & 0xff00ffu) |
                      ((((*at & 0x00ff00u) * (256 - w) + (color & 0x00ff00u) * w) >> 8) & 0x00ff00u);
        }
}

#endif
