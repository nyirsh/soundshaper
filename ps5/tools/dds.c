/*
 * A PNG as the .dds the PS5 wants an app's big pictures in: 3840x2160, BC7. Runs on the building machine.
 *   dds in.png out.dds
 * Every 4x4 block is in BC7's mode 6: two colours, and for each pixel how far it is from one to the other, in 16 steps.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#define WIDTH 3840
#define HEIGHT 2160

static const int WEIGHTS[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

typedef struct
{
    uint8_t bytes[16];
    int at;
} bits;

static void put(bits *b, unsigned value, int count)
{
    for (int i = 0; i < count; i++, b->at++)
        b->bytes[b->at / 8] |= (uint8_t)((value >> i & 1) << b->at % 8);
}

/* A colour as mode 6 keeps it: 7 bits, and an eighth all four channels share, which is 1 here as the picture is opaque */
static int stored(float v)
{
    int q = (int)lrintf((v - 1) / 2);
    return q < 0 ? 0 : q > 127 ? 127 : q;
}

/* The pixels' places between two stored colours, and how far off it all is */
static int64_t fit(const uint8_t px[16][3], const int ends[2][3], int index[16])
{
    int64_t error = 0;
    for (int i = 0; i < 16; i++)
    {
        int least = 1 << 30;
        for (int w = 0; w < 16; w++)
        {
            int d = 0;
            for (int c = 0; c < 3; c++)
            {
                int a = ends[0][c] * 2 + 1, b = ends[1][c] * 2 + 1, v = ((64 - WEIGHTS[w]) * a + WEIGHTS[w] * b + 32) >> 6;
                d += (v - px[i][c]) * (v - px[i][c]);
            }
            if (d < least)
                least = d, index[i] = w;
        }
        error += least;
    }
    return error;
}

static int64_t encode(const uint8_t px[16][3], uint8_t out[16])
{
    float mean[3] = {0}, axis[3] = {1, 1, 1}, cov[3][3] = {{0}};
    for (int i = 0; i < 16; i++)
        for (int c = 0; c < 3; c++)
            mean[c] += px[i][c] / 16.0f;
    for (int i = 0; i < 16; i++)
        for (int a = 0; a < 3; a++)
            for (int b = 0; b < 3; b++)
                cov[a][b] += (px[i][a] - mean[a]) * (px[i][b] - mean[b]);
    /* The line the block's colours are along */
    for (int n = 0; n < 8; n++)
    {
        float next[3] = {0}, size = 0;
        for (int a = 0; a < 3; a++)
            for (int b = 0; b < 3; b++)
                next[a] += cov[a][b] * axis[b];
        for (int a = 0; a < 3; a++)
            size += next[a] * next[a];
        if (size < 1e-6f)
            break;
        for (int a = 0; a < 3; a++)
            axis[a] = next[a] / sqrtf(size);
    }
    float low = 1e9f, high = -1e9f, length = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
    for (int i = 0; i < 16; i++)
    {
        float t = 0;
        for (int c = 0; c < 3; c++)
            t += (px[i][c] - mean[c]) * axis[c] / length;
        low = t < low ? t : low;
        high = t > high ? t : high;
    }
    int best[2][3], best_index[16], ends[2][3], index[16];
    for (int c = 0; c < 3; c++)
        ends[0][c] = stored(mean[c] + low * axis[c]), ends[1][c] = stored(mean[c] + high * axis[c]);
    int64_t error = INT64_MAX;
    /* The two colours that suit the places best, then the places again */
    for (int n = 0; n < 4; n++)
    {
        int64_t now = fit(px, (const int(*)[3])ends, index);
        if (now >= error)
            break;
        error = now;
        memcpy(best, ends, sizeof(best));
        memcpy(best_index, index, sizeof(best_index));
        float aa = 0, ab = 0, bb = 0, ax[3] = {0}, bx[3] = {0};
        for (int i = 0; i < 16; i++)
        {
            float b = WEIGHTS[index[i]] / 64.0f, a = 1 - b;
            aa += a * a, ab += a * b, bb += b * b;
            for (int c = 0; c < 3; c++)
                ax[c] += a * px[i][c], bx[c] += b * px[i][c];
        }
        float det = aa * bb - ab * ab;
        if (fabsf(det) < 1e-4f)
            break;
        for (int c = 0; c < 3; c++)
            ends[0][c] = stored((ax[c] * bb - bx[c] * ab) / det), ends[1][c] = stored((bx[c] * aa - ax[c] * ab) / det);
    }
    /* The first pixel's place is written without its top bit, so it must be in the first half: else the two colours change places */
    int turned = best_index[0] > 7;
    bits b = {{0}, 0};
    put(&b, 1 << 6, 7);
    for (int c = 0; c < 3; c++)
        put(&b, (unsigned)best[turned][c], 7), put(&b, (unsigned)best[!turned][c], 7);
    put(&b, 127, 7), put(&b, 127, 7), put(&b, 1, 1), put(&b, 1, 1);
    for (int i = 0; i < 16; i++)
        put(&b, (unsigned)(turned ? 15 - best_index[i] : best_index[i]), i ? 4 : 3);
    memcpy(out, b.bytes, 16);
    return error;
}

int main(int argc, char **argv)
{
    int w, h, n;
    uint8_t *image = argc == 3 ? stbi_load(argv[1], &w, &h, &n, 3) : 0;
    if (!image || w != WIDTH || h != HEIGHT)
        return fprintf(stderr, "dds <%dx%d png> <dds>\n", WIDTH, HEIGHT), 1;
    size_t size = WIDTH / 4 * (HEIGHT / 4) * 16;
    uint8_t *out = malloc(size);
    double error = 0;
    for (int y = 0; y < HEIGHT; y += 4)
        for (int x = 0; x < WIDTH; x += 4)
        {
            uint8_t px[16][3];
            for (int i = 0; i < 16; i++)
                memcpy(px[i], image + ((size_t)(y + i / 4) * WIDTH + x + i % 4) * 3, 3);
            error += (double)encode((const uint8_t(*)[3])px, out + ((size_t)(y / 4) * (WIDTH / 4) + x / 4) * 16);
        }
    uint32_t header[37] = {0x20534444, 124, 0xa1007, HEIGHT, WIDTH, (uint32_t)size, 0, 1};
    header[19] = 32, header[20] = 4, header[21] = 0x30315844; /* "DX10": */
    header[27] = 0x1000;
    header[32] = 98, header[33] = 3, header[35] = 1; /* BC7_UNORM, a 2D picture, one of it */
    FILE *f = fopen(argv[2], "wb");
    if (!f || fwrite(header, 1, sizeof(header), f) != sizeof(header) || fwrite(out, 1, size, f) != size || fclose(f) != 0)
        return fprintf(stderr, "%s cannot be written\n", argv[2]), 1;
    printf("%s: %.2f off on average, of 255\n", argv[2], sqrt(error / (WIDTH * HEIGHT * 3.0)));
    return 0;
}
