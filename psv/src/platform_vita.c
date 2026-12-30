/* The Vita under the app (platform.h): vita2d's screen, the pad, ux0:app and rePatch, and the game's data mounted as the system
 * decrypts it */
#include "platform.h"
#include "shape.h"

#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <vita2d.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "text.h"

static const platform_title TITLES[] = {
    {"PCSA00003", "USA"},
    {"PCSF00076", "Europe"},
    {"PCSD00027", "Asia"},
    {"PCSC00024", "Japan"},
};

const platform_info platform = {
    .name = "Vita",
    .mods_root = "ux0:data/soundshaper",
    .games_place = "ux0:app",
    .repatch_root = "ux0:rePatch",
    .l_name = "L",
    .r_name = "R",
    .titles = TITLES,
    .title_count = (int)(sizeof(TITLES) / sizeof(TITLES[0])),
};

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* vita2d's colours are 0xAABBGGRR */
static unsigned color(unsigned rgb)
{
    return RGBA8(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, 255);
}

int platform_init(void)
{
    vita2d_init();
    text_init();
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(platform.mods_root, 0777);
    return 0;
}

/* The app is left with the PS button */
int platform_exit_requested(void) { return 0; }

void gfx_begin(unsigned clear)
{
    vita2d_set_clear_color(color(clear));
    vita2d_start_drawing();
    vita2d_clear_screen();
}

void gfx_end(void)
{
    vita2d_end_drawing();
    vita2d_swap_buffers();
}

void gfx_rect(int x, int y, int w, int h, unsigned c) { vita2d_draw_rectangle(x, y, w, h, color(c)); }

/*
 * vita2d's own circles have rough edges, so each shape is a texture of what it covers, made the first time it is drawn and kept, and drawn
 * tinted, as text_vita.c does with glyphs. The app draws few different ones.
 */
#define SHAPES 96
typedef struct
{
    float dx, dy, width, part_x, part_y; /* its other end from its first, and where in its pixel it starts */
    int left, top;                       /* the texture, from that pixel */
    vita2d_texture *texture;
} shape;

static const shape *shape_for(float dx, float dy, float width, float part_x, float part_y)
{
    static shape shapes[SHAPES];
    static int count;
    for (int i = 0; i < count; i++)
        if (shapes[i].dx == dx && shapes[i].dy == dy && shapes[i].width == width && shapes[i].part_x == part_x && shapes[i].part_y == part_y)
            return &shapes[i];
    if (count == SHAPES)
        return 0;
    float r = width / 2;
    int left = (int)((dx < 0 ? dx : 0) - r) - 2, top = (int)((dy < 0 ? dy : 0) - r) - 2;
    int w = (int)((dx > 0 ? dx : 0) + r) + 4 - left, h = (int)((dy > 0 ? dy : 0) + r) + 4 - top;
    vita2d_texture *t = vita2d_create_empty_texture_format(w, h, SCE_GXM_TEXTURE_FORMAT_U8_R111);
    if (!t)
        return 0;
    unsigned char *pixels = vita2d_texture_get_datap(t);
    unsigned stride = vita2d_texture_get_stride(t);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            unsigned cover = shape_cover(left + x + 0.5f, top + y + 0.5f, part_x, part_y, part_x + dx, part_y + dy, r);
            pixels[y * stride + x] = cover > 255 ? 255 : cover;
        }
    vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
    shapes[count] = (shape){dx, dy, width, part_x, part_y, left, top, t};
    return &shapes[count++];
}

void gfx_line(float x0, float y0, float x1, float y1, float width, unsigned c)
{
    int x = (int)x0, y = (int)y0;
    const shape *s = shape_for(x1 - x0, y1 - y0, width, x0 - x, y0 - y);
    if (s)
        vita2d_draw_texture_tint(s->texture, x + s->left, y + s->top, color(c));
    else if (x0 == x1 && y0 == y1)
        vita2d_draw_fill_circle(x0, y0, width / 2, color(c));
    else
        vita2d_draw_line(x0, y0, x1, y1, color(c));
}

void gfx_circle(int x, int y, int radius, unsigned c) { gfx_line(x, y, x, y, 2 * radius, c); }

/* An image, and it at half its size, for drawing it smaller than that: the GPU mixes only four pixels, so a big one would look rough */
struct gfx_image
{
    vita2d_texture *whole, *half;
};

static vita2d_texture *halved(const vita2d_texture *t)
{
    int w = vita2d_texture_get_width(t) / 2, h = vita2d_texture_get_height(t) / 2;
    /* Four bytes a pixel, as vita2d's PNGs have */
    if (w < 64 || h < 64 || vita2d_texture_get_format(t) != SCE_GXM_TEXTURE_FORMAT_A8B8G8R8)
        return 0;
    vita2d_texture *half = vita2d_create_empty_texture_format(w, h, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8);
    if (!half)
        return 0;
    const unsigned char *from = vita2d_texture_get_datap(t);
    unsigned char *to = vita2d_texture_get_datap(half);
    unsigned from_stride = vita2d_texture_get_stride(t), to_stride = vita2d_texture_get_stride(half);
    for (int y = 0; y < h; y++)
    {
        const unsigned char *a = from + 2 * y * from_stride, *b = a + from_stride;
        for (int x = 0; x < w * 4; x++)
        {
            int at = x / 4 * 8 + x % 4;
            to[y * to_stride + x] = (a[at] + a[at + 4] + b[at] + b[at + 4] + 2) / 4;
        }
    }
    return half;
}

gfx_image *gfx_image_load(const unsigned char *data, size_t len)
{
    vita2d_texture *t = 0;
    if (len >= 8 && memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0)
        t = vita2d_load_PNG_buffer(data);
    else if (len >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF)
        t = vita2d_load_JPEG_buffer(data, len);
    if (!t)
        return 0;
    gfx_image *image = malloc(sizeof(*image));
    if (!image)
    {
        vita2d_free_texture(t);
        return 0;
    }
    image->whole = t;
    image->half = halved(t);
    vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    if (image->half)
        vita2d_texture_set_filters(image->half, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    return image;
}

int gfx_image_width(const gfx_image *image) { return vita2d_texture_get_width(image->whole); }

int gfx_image_height(const gfx_image *image) { return vita2d_texture_get_height(image->whole); }

void gfx_image_draw(const gfx_image *image, float x, float y, float scale)
{
    if (image->half && scale <= 0.5f)
        vita2d_draw_texture_scale(image->half, x, y, scale * 2, scale * 2);
    else
        vita2d_draw_texture_scale(image->whole, x, y, scale, scale);
}

void gfx_image_free(gfx_image *image)
{
    if (!image)
        return;
    /* Not while the GPU may still be drawing it */
    vita2d_wait_rendering_done();
    vita2d_free_texture(image->whole);
    if (image->half)
        vita2d_free_texture(image->half);
    free(image);
}

unsigned platform_buttons(void)
{
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    sceCtrlPeekBufferPositive(0, &pad, 1);
    unsigned b = pad.buttons, out = 0;
    out |= b & SCE_CTRL_UP ? BUTTON_UP : 0;
    out |= b & SCE_CTRL_DOWN ? BUTTON_DOWN : 0;
    out |= b & SCE_CTRL_LEFT ? BUTTON_LEFT : 0;
    out |= b & SCE_CTRL_RIGHT ? BUTTON_RIGHT : 0;
    out |= b & SCE_CTRL_CROSS ? BUTTON_CROSS : 0;
    out |= b & SCE_CTRL_CIRCLE ? BUTTON_CIRCLE : 0;
    out |= b & SCE_CTRL_SQUARE ? BUTTON_SQUARE : 0;
    out |= b & SCE_CTRL_TRIANGLE ? BUTTON_TRIANGLE : 0;
    out |= b & SCE_CTRL_START ? BUTTON_START : 0;
    out |= b & SCE_CTRL_SELECT ? BUTTON_SELECT : 0;
    out |= b & (SCE_CTRL_LTRIGGER | SCE_CTRL_L1) ? BUTTON_L : 0;
    out |= b & (SCE_CTRL_RTRIGGER | SCE_CTRL_R1) ? BUTTON_R : 0;
    /* The left stick pushed up or down is the D-pad's up or down */
    out |= pad.ly < 50 ? BUTTON_UP : 0;
    out |= pad.ly > 205 ? BUTTON_DOWN : 0;
    return out;
}

int platform_game_installed(const char *id)
{
    char path[64];
    snprintf(path, sizeof(path), "ux0:app/%s", id);
    return exists(path);
}

/* The game's data as the system decrypts it: app_path alone, or with its patch over it */
static int mount(const char *app_path, const char *patch_path, char *point, platform_say say)
{
    memset(point, 0, 16);
    int r = sceAppMgrGameDataMount(app_path, patch_path, NULL, point);
    if (r < 0)
        point[0] = 0;
    char message[160];
    snprintf(message, sizeof(message), "Mounting %s%s%s: %s (0x%08X)", app_path, patch_path ? " + " : "", patch_path ? patch_path : "",
             r >= 0 ? point : "failed", (unsigned)r);
    say(r < 0, message);
    return r;
}

int platform_game_open(const char *id, game_data *data, platform_say say, char *err, size_t err_len)
{
    char app[128], patch[128];
    memset(data, 0, sizeof(*data));
    snprintf(app, sizeof(app), "ux0:app/%s", id);
    snprintf(patch, sizeof(patch), "ux0:patch/%s", id);
    data->patched = exists(patch);

    /* Both at once, which shows the patch's files over the game's; or each on its own */
    if (data->patched && mount(app, patch, data->mounts[0], say) >= 0)
    {
        snprintf(data->base, sizeof(data->base), "%s", data->mounts[0]);
        snprintf(data->patch, sizeof(data->patch), "%s", data->mounts[0]);
    }
    else
    {
        if (mount(app, NULL, data->mounts[1], say) >= 0)
            snprintf(data->base, sizeof(data->base), "%s", data->mounts[1]);
        if (data->patched && mount(patch, NULL, data->mounts[2], say) >= 0)
            snprintf(data->patch, sizeof(data->patch), "%s", data->mounts[2]);
    }
    if (!data->base[0] && !data->patch[0])
    {
        snprintf(err, err_len, "The game's data could not be read. Is unsafe homebrew enabled in HENkaku's settings?");
        platform_game_close(data);
        return -1;
    }
    return 0;
}

void platform_game_close(game_data *data)
{
    for (int i = 0; i < 3; i++)
        if (data->mounts[i][0])
        {
            sceAppMgrUmount(data->mounts[i]);
            data->mounts[i][0] = 0;
        }
}
