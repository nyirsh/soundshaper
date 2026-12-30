/*
 * The PS3 under the app (platform.h): the screen, the pads, the XMB's requests, /dev_hdd0/game and r3patch.
 *
 * The screen is set up as vitals' PS3 app does it (github.com/nyirsh/vitals, ps3/vitals-app/src/platform_ps3.c): two display buffers in
 * the RSX's memory, and a canvas at the screen's own size in the main memory mapped for the RSX, which its 2D engine copies into the
 * back buffer before each flip. The app's 960x544 layout is drawn into the canvas in software, as big as fits and in the middle, so its
 * text is drawn at the screen's resolution rather than scaled up.
 */
#include "platform.h"
#include "shape.h"
#include "ps3.h"

#include <cell/cell_fs.h>
#include <cell/pad.h>
#include <cell/sysutil.h>
#include <malloc.h>
#include <ppu-types.h>
#include <rsx/gcm_sys.h>
#include <rsx/rsx.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/memory.h>
#include <sys/process.h>
#include <sys/stat.h>
#include <sys/sys_time.h>
#include <sysutil/video.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

#include "text.h"

SYS_PROCESS_PARAM(1001, 0x100000);

static const platform_title TITLES[] = {
    {"NPUA80543", "USA"},
    {"NPEA00289", "Europe"},
    {"NPJA00081", "Japan"},
    {"NPHA80210", "Hong Kong"},
};

const platform_info platform = {
    .name = "PS3",
    .mods_root = "/dev_hdd0/soundshaper",
    .games_place = "/dev_hdd0/game",
    .repatch_root = "/dev_hdd0/rePatch",
    .l_name = "L1",
    .r_name = "R1",
    .titles = TITLES,
    .title_count = (int)(sizeof(TITLES) / sizeof(TITLES[0])),
};

static int exists(const char *path)
{
    CellFsStat st;
    return cellFsStat(path, &st) == CELL_FS_SUCCEEDED;
}

/* ---- The screen ---- */

#define CB_SIZE 0x100000
#define HOST_SIZE (32 * 1024 * 1024)
#define GCM_LABEL_INDEX 255
#define FLIP_TIMEOUT_US 2000000
/* The canvas when the screen is not 16:9 at 720 or more, which the RSX scales to it */
#define FALLBACK_WIDTH 1280
#define FALLBACK_HEIGHT 720

static gcmContextData *context;
static uint32_t *buffers[2];
static u32 buffer_offsets[2], canvas_offset;
static uint16_t screen_width, screen_height;
static int current, shown;
static volatile int exit_requested, system_menu, system_drawing;

/* What is drawn in, and where the layout is in it */
uint32_t *ps3_canvas;
int ps3_canvas_width = FALLBACK_WIDTH, ps3_canvas_height = FALLBACK_HEIGHT;
float ps3_scale = 1.0f;
int ps3_left, ps3_top;

static int wait_rsx_idle(void)
{
    u32 label = 1;
    rsxSetWriteBackendLabel(context, GCM_LABEL_INDEX, label);
    rsxSetWaitLabel(context, GCM_LABEL_INDEX, label);
    label++;
    rsxSetWriteBackendLabel(context, GCM_LABEL_INDEX, label);
    rsxFlushBuffer(context);
    for (int waited = 0; *(vu32 *)gcmGetLabelAddress(GCM_LABEL_INDEX) != label; waited += 30)
    {
        if (waited >= 2000000)
            return -1;
        usleep(30);
    }
    return 0;
}

static int wait_flip(void)
{
    int waited = 0;
    while (gcmGetFlipStatus() != 0)
    {
        if (waited >= FLIP_TIMEOUT_US)
            return 0;
        usleep(200);
        waited += 200;
    }
    gcmResetFlipStatus();
    return 1;
}

static void on_system_event(uint64_t status, uint64_t parameter, void *user)
{
    (void)parameter, (void)user;
    if (status == CELL_SYSUTIL_REQUEST_EXITGAME)
        exit_requested = 1;
    else if (status == CELL_SYSUTIL_SYSTEM_MENU_OPEN)
        system_menu = 1;
    else if (status == CELL_SYSUTIL_SYSTEM_MENU_CLOSE)
        system_menu = 0;
    else if (status == CELL_SYSUTIL_DRAWING_BEGIN)
        system_drawing = 1;
    else if (status == CELL_SYSUTIL_DRAWING_END)
        system_drawing = 0;
}

static int display_init(void)
{
    sys_addr_t host = 0;
    if (sys_memory_allocate(HOST_SIZE, SYS_MEMORY_PAGE_SIZE_1M, &host) != 0)
        return -1;
    rsxInit(&context, CB_SIZE, HOST_SIZE, (void *)(uintptr_t)host);
    if (!context)
        return -1;
    videoState state;
    videoResolution resolution;
    if (videoGetState(VIDEO_PRIMARY, 0, &state) != 0 || state.state != 0)
        return -1;
    /* The console's own mode, as the XMB has it */
    uint8_t chosen = state.displayMode.resolution;
    if (videoGetResolution(chosen, &resolution) != 0)
        return -1;
    videoConfiguration configuration;
    memset(&configuration, 0, sizeof(configuration));
    configuration.resolution = chosen;
    configuration.format = VIDEO_BUFFER_FORMAT_XRGB;
    configuration.pitch = resolution.width * sizeof(u32);
    configuration.aspect = state.displayMode.aspect;
    wait_rsx_idle();
    if (videoConfigure(VIDEO_PRIMARY, &configuration, NULL, 0) != 0)
        return -1;
    gcmSetFlipMode(GCM_FLIP_VSYNC);
    gcmResetFlipStatus();
    screen_width = resolution.width;
    screen_height = resolution.height;
    for (int i = 0; i < 2; ++i)
    {
        int pitch = screen_width * (int)sizeof(u32);
        buffers[i] = rsxMemalign(64, (u32)pitch * screen_height);
        if (!buffers[i] || rsxAddressToOffset(buffers[i], &buffer_offsets[i]) != 0 ||
            gcmSetDisplayBuffer(i, buffer_offsets[i], pitch, screen_width, screen_height) != 0)
            return -1;
        memset(buffers[i], 0, (size_t)pitch * screen_height);
    }
    /* The canvas right after the command buffer, in the main memory rsxInit mapped for the RSX: the screen's size when it is 16:9 at
       720 or more (so it is copied as it is), else 1280x720, which the RSX scales */
    ps3_canvas = (uint32_t *)(uintptr_t)(host + CB_SIZE);
    if (rsxAddressToOffset(ps3_canvas, &canvas_offset) != 0)
        return -1;
    if (screen_height >= FALLBACK_HEIGHT && (int)screen_width * 9 == (int)screen_height * 16 &&
        (size_t)screen_width * screen_height * sizeof(uint32_t) <= HOST_SIZE - CB_SIZE)
    {
        ps3_canvas_width = screen_width;
        ps3_canvas_height = screen_height;
    }
    memset(ps3_canvas, 0, (size_t)ps3_canvas_width * ps3_canvas_height * sizeof(uint32_t));
    /* The layout as big as fits, in the middle */
    float sx = (float)ps3_canvas_width / SCREEN_WIDTH, sy = (float)ps3_canvas_height / SCREEN_HEIGHT;
    ps3_scale = sx < sy ? sx : sy;
    ps3_left = (int)((ps3_canvas_width - SCREEN_WIDTH * ps3_scale) / 2);
    ps3_top = (int)((ps3_canvas_height - SCREEN_HEIGHT * ps3_scale) / 2);
    cellSysutilRegisterCallback(0, on_system_event, NULL);
    return 0;
}

/* The canvas into display buffer index, scaled to the screen by the RSX's 2D engine; the flip queued after it waits for it */
static void rsx_copy_canvas(int index)
{
    /* The canvas's last writes out of the PPU's caches, before the RSX reads it */
    __asm__ volatile("sync" ::: "memory");
    gcmTransferScale scale;
    gcmTransferSurface surface;
    memset(&scale, 0, sizeof(scale));
    memset(&surface, 0, sizeof(surface));
    scale.conversion = GCM_TRANSFER_CONVERSION_TRUNCATE;
    scale.format = GCM_TRANSFER_SCALE_FORMAT_X8R8G8B8;
    scale.operation = GCM_TRANSFER_OPERATION_SRCCOPY;
    scale.clipW = screen_width;
    scale.clipH = screen_height;
    scale.outW = screen_width;
    scale.outH = screen_height;
    scale.ratioX = rsxGetFixedSint32((float)ps3_canvas_width / (float)screen_width);
    scale.ratioY = rsxGetFixedSint32((float)ps3_canvas_height / (float)screen_height);
    scale.inW = (u16)ps3_canvas_width;
    scale.inH = (u16)ps3_canvas_height;
    scale.pitch = (u16)(ps3_canvas_width * sizeof(uint32_t));
    scale.origin = GCM_TRANSFER_ORIGIN_CENTER;
    scale.interp = GCM_TRANSFER_INTERPOLATOR_LINEAR;
    scale.offset = canvas_offset;
    surface.format = GCM_TRANSFER_SURFACE_FORMAT_A8R8G8B8;
    surface.pitch = (u16)(screen_width * sizeof(uint32_t));
    surface.offset = buffer_offsets[index];
    rsxSetTransferScaleMode(context, GCM_TRANSFER_MAIN_TO_LOCAL, GCM_TRANSFER_SURFACE);
    rsxSetTransferScaleSurface(context, &scale, &surface);
}

/* The canvas shown at the next vertical blank, waiting for it, which is what paces the app */
static void show_frame(void)
{
    rsx_copy_canvas(current);
    if (gcmSetFlip(context, current) == 0)
    {
        rsxFlushBuffer(context);
        gcmSetWaitFlip(context);
        if (wait_flip())
            shown = 1;
    }
    current ^= 1;
}

static void display_close(void)
{
    if (context && shown)
    {
        gcmSetWaitFlip(context);
        rsxFinish(context, 1);
    }
}

static void poll_system(void)
{
    cellSysutilCheckCallback();
    /* While the system draws over the app, a frame flipped every vertical blank, as a game keeps drawing */
    if ((system_menu || system_drawing) && shown)
        show_frame();
}

int platform_init(void)
{
    if (display_init() < 0)
        return -1;
    atexit(display_close);
    text_init();
    cellPadInit(7);
    mkdir(platform.mods_root, 0777);
    return 0;
}

int platform_exit_requested(void)
{
    poll_system();
    return exit_requested;
}

/* ---- Drawing: the layout's pixels to the canvas's ---- */

static inline int to_x(float x) { return ps3_left + (int)(x * ps3_scale + 0.5f); }
static inline int to_y(float y) { return ps3_top + (int)(y * ps3_scale + 0.5f); }

/* A rectangle in the canvas's pixels, clipped to it */
static void fill(int x0, int y0, int x1, int y1, uint32_t color)
{
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > ps3_canvas_width)
        x1 = ps3_canvas_width;
    if (y1 > ps3_canvas_height)
        y1 = ps3_canvas_height;
    for (int y = y0; y < y1; y++)
    {
        uint32_t *row = ps3_canvas + (size_t)y * ps3_canvas_width;
        for (int x = x0; x < x1; x++)
            row[x] = color;
    }
}

void gfx_begin(unsigned clear)
{
    fill(0, 0, ps3_canvas_width, ps3_canvas_height, clear);
}

/* While a file named "screenshot" is in the mods folder, the screen is also saved there as screenshot.bmp, every two seconds: a
   screenshot from RPCS3 or the console, for working on the app (make ps3 screenshot) */
static void save_screenshot(void)
{
    static uint64_t last;
    char path[128];
    uint64_t now = sys_time_get_system_time();
    if (last && now - last < 2000000)
        return;
    last = now;
    snprintf(path, sizeof(path), "%s/screenshot", platform.mods_root);
    if (!exists(path))
        return;
    snprintf(path, sizeof(path), "%s/screenshot.bmp", platform.mods_root);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    const uint32_t row = (uint32_t)ps3_canvas_width * 3, size = row * (uint32_t)ps3_canvas_height;
    uint8_t head[54] = {'B', 'M'};
    uint32_t fields[][2] = {{2, 54 + size}, {10, 54}, {14, 40}, {18, (uint32_t)ps3_canvas_width}, {22, (uint32_t)ps3_canvas_height},
                            {34, size}};
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++)
        for (int b = 0; b < 4; b++)
            head[fields[i][0] + b] = (uint8_t)(fields[i][1] >> (8 * b));
    head[26] = 1;
    head[28] = 24;
    fwrite(head, 1, sizeof(head), f);
    static uint8_t line[1920 * 3];
    for (int y = ps3_canvas_height - 1; y >= 0; --y)
    {
        const uint32_t *px = ps3_canvas + (size_t)y * ps3_canvas_width;
        for (int x = 0; x < ps3_canvas_width && x < 1920; ++x)
        {
            line[x * 3] = (uint8_t)px[x];
            line[x * 3 + 1] = (uint8_t)(px[x] >> 8);
            line[x * 3 + 2] = (uint8_t)(px[x] >> 16);
        }
        fwrite(line, 1, row, f);
    }
    fclose(f);
}

void gfx_end(void)
{
    poll_system();
    save_screenshot();
    show_frame();
}

void gfx_rect(int x, int y, int w, int h, unsigned color)
{
    fill(to_x(x), to_y(y), to_x(x + w), to_y(y + h), color);
}

void gfx_line(float x0, float y0, float x1, float y1, float width, unsigned color)
{
    shape_draw(ps3_canvas, ps3_canvas_width, ps3_canvas_height, ps3_left + x0 * ps3_scale, ps3_top + y0 * ps3_scale,
               ps3_left + x1 * ps3_scale, ps3_top + y1 * ps3_scale, width * ps3_scale / 2, color);
}

/* Its edges on whole pixels, as gfx_rect's are, so that the corners of a rectangle meet its sides whatever the scale is */
void gfx_circle(int x, int y, int radius, unsigned color)
{
    int left = to_x(x - radius), right = to_x(x + radius), top = to_y(y - radius), bottom = to_y(y + radius);
    float cx = (left + right) / 2.0f, cy = (top + bottom) / 2.0f, r = (right - left + bottom - top) / 4.0f;
    shape_draw(ps3_canvas, ps3_canvas_width, ps3_canvas_height, cx, cy, cx, cy, r, color);
}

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
    for (int py = y0 < 0 ? 0 : y0; py < y1 && py < ps3_canvas_height; py++)
    {
        float fy = (py - y0 + 0.5f) * step_y - 0.5f;
        if (fy < 0)
            fy = 0;
        int sy = (int)fy, ny = sy + 1 < image->height ? sy + 1 : sy;
        uint32_t wy = (uint32_t)((fy - sy) * 256);
        const uint32_t *top = image->pixels + (size_t)sy * image->width, *bottom = image->pixels + (size_t)ny * image->width;
        uint32_t *row = ps3_canvas + (size_t)py * ps3_canvas_width;
        for (int px = x0 < 0 ? 0 : x0; px < x1 && px < ps3_canvas_width; px++)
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

/* ---- The pads: every pad's buttons together ---- */

unsigned platform_buttons(void)
{
    /* A pad's last report stays until it sends another (len 0 means nothing changed) */
    static uint16_t digital1[CELL_PAD_MAX_PORT_NUM], digital2[CELL_PAD_MAX_PORT_NUM];
    static uint8_t left_y[CELL_PAD_MAX_PORT_NUM];
    CellPadInfo2 info;
    unsigned out = 0;
    if (cellPadGetInfo2(&info) != CELL_PAD_OK)
        return 0;
    for (unsigned port = 0; port < CELL_PAD_MAX_PORT_NUM; ++port)
    {
        if ((info.port_status[port] & CELL_PAD_STATUS_CONNECTED) == 0)
        {
            digital1[port] = digital2[port] = 0;
            left_y[port] = 128;
            continue;
        }
        CellPadData data;
        if (cellPadGetData(port, &data) == CELL_PAD_OK && data.len > 0)
        {
            digital1[port] = data.button[CELL_PAD_BTN_OFFSET_DIGITAL1];
            digital2[port] = data.button[CELL_PAD_BTN_OFFSET_DIGITAL2];
            left_y[port] = (uint8_t)data.button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y];
        }
        unsigned d1 = digital1[port], d2 = digital2[port];
        out |= d1 & CELL_PAD_CTRL_UP ? BUTTON_UP : 0;
        out |= d1 & CELL_PAD_CTRL_DOWN ? BUTTON_DOWN : 0;
        out |= d1 & CELL_PAD_CTRL_LEFT ? BUTTON_LEFT : 0;
        out |= d1 & CELL_PAD_CTRL_RIGHT ? BUTTON_RIGHT : 0;
        out |= d1 & CELL_PAD_CTRL_START ? BUTTON_START : 0;
        out |= d1 & CELL_PAD_CTRL_SELECT ? BUTTON_SELECT : 0;
        out |= d2 & CELL_PAD_CTRL_CROSS ? BUTTON_CROSS : 0;
        out |= d2 & CELL_PAD_CTRL_CIRCLE ? BUTTON_CIRCLE : 0;
        out |= d2 & CELL_PAD_CTRL_SQUARE ? BUTTON_SQUARE : 0;
        out |= d2 & CELL_PAD_CTRL_TRIANGLE ? BUTTON_TRIANGLE : 0;
        out |= d2 & CELL_PAD_CTRL_L1 ? BUTTON_L : 0;
        out |= d2 & CELL_PAD_CTRL_R1 ? BUTTON_R : 0;
        /* The left stick pushed up or down is the D-pad's up or down */
        out |= left_y[port] < 50 ? BUTTON_UP : 0;
        out |= left_y[port] > 205 ? BUTTON_DOWN : 0;
    }
    return out;
}

/* ---- The game: a PSN game's folder in /dev_hdd0/game, its update installed into the same folder ---- */

int platform_game_installed(const char *id)
{
    char path[64];
    snprintf(path, sizeof(path), "/dev_hdd0/game/%s/USRDIR", id);
    return exists(path);
}

/*
 * The game's files are plain in its USRDIR, which r3patch's /dev_hdd0/rePatch/<TITLE ID> has the layout of. An update puts its archives
 * beside the game's, so both are read from there.
 */
int platform_game_open(const char *id, game_data *data, platform_say say, char *err, size_t err_len)
{
    memset(data, 0, sizeof(*data));
    snprintf(data->base, sizeof(data->base), "/dev_hdd0/game/%s/USRDIR", id);
    if (!exists(data->base))
    {
        snprintf(err, err_len, "%s is not there.", data->base);
        return -1;
    }
    snprintf(data->patch, sizeof(data->patch), "%s", data->base);
    data->patched = 1;
    char message[300];
    snprintf(message, sizeof(message), "Reading %s", data->base);
    say(0, message);
    return 0;
}

void platform_game_close(game_data *data) { (void)data; }
