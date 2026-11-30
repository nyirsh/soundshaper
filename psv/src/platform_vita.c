/* The Vita under the app (platform.h): vita2d's screen, the pad, ux0:app and rePatch, and the game's data mounted as the system
 * decrypts it */
#include "platform.h"

#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <vita2d.h>

#include <stdio.h>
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

void gfx_circle(int x, int y, int radius, unsigned c) { vita2d_draw_fill_circle(x, y, radius, color(c)); }

gfx_image *gfx_image_load(const unsigned char *data, size_t len)
{
    if (len >= 8 && memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0)
        return (gfx_image *)vita2d_load_PNG_buffer(data);
    if (len >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF)
        return (gfx_image *)vita2d_load_JPEG_buffer(data, len);
    return 0;
}

int gfx_image_width(const gfx_image *image) { return vita2d_texture_get_width((const vita2d_texture *)image); }

int gfx_image_height(const gfx_image *image) { return vita2d_texture_get_height((const vita2d_texture *)image); }

void gfx_image_draw(const gfx_image *image, float x, float y, float scale)
{
    vita2d_draw_texture_scale((const vita2d_texture *)image, x, y, scale, scale);
}

void gfx_image_free(gfx_image *image)
{
    if (!image)
        return;
    /* Not while the GPU may still be drawing it */
    vita2d_wait_rendering_done();
    vita2d_free_texture((vita2d_texture *)image);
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
