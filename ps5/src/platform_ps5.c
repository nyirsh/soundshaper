/*
 * The PS5 under the app (platform.h), as a PS5 app of its own: the screen, the pad, and /data/soundshaper. The drawing and the text are
 * the PS4's (ps4/src/canvas_ps4.c, text_ps4.c), which have nothing of that console in them.
 *
 * It is a folder in /data/homebrew that ShadowMountPlus puts on the home screen, and which it gives /data to when it starts. The game is
 * the PS4's: as there, only the game can read its files, so the SoundShaper payload's plugin copies its scripts to
 * /data/soundshaper/game/<TITLE ID>, and gives the game the archives in /data/soundshaper/psarcs/<TITLE ID>.
 *
 * The screen's setup and layout follow ps5-native-app-boilerplate, Copyright (C) 2026 BlackBearReloaded.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "platform.h"
#include "ps4.h"
#include "ps5.h"

#include <emmintrin.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "text.h"

#define ROOT "/data/soundshaper"
#define GAMES ROOT "/game"
/* What the plugin writes last there: the copies are whole once it is */
#define COPIED "source.txt"

static const platform_title TITLES[] = {
    {"CUSA00090", "USA"},
    {"CUSA00040", "Europe"},
    {"CUSA00154", "Japan"},
    {"CUSA00175", "Asia"},
};

static char no_game[120] = "Sound Shapes is not ready for mods yet.";
static char no_game_hint[200] = "Start it once with the SoundShaper payload, wait for \"Ready for mods\", then open this app again.";

const platform_info platform = {
    .name = "PS5",
    .mods_root = ROOT "/mods",
    .games_place = GAMES,
    .repatch_root = ROOT "/psarcs",
    .l_name = "L1",
    .r_name = "R1",
    .start_name = "OPTIONS",
    .select_name = "TOUCH PAD",
    .no_game = no_game,
    .no_game_hint = no_game_hint,
    .mods_archive_only = 1,
    .titles = TITLES,
    .title_count = (int)(sizeof(TITLES) / sizeof(TITLES[0])),
};

void ps5_log(const char *format, ...)
{
    char line[400] = "[SoundShaper] ";
    size_t at = strlen(line);
    va_list args;
    va_start(args, format);
    vsnprintf(line + at, sizeof(line) - at - 1, format, args);
    va_end(args);
    strcat(line, "\n");
    sceKernelDebugOutText(0, line);
}

/* What stops the app, said in a notification: an app started this way must not end by itself, or it crashes, so it waits to be closed */
static void stop(const char *what, int result)
{
    static struct
    {
        uint8_t reserved[45];
        char message[3075];
    } request;
    snprintf(request.message, sizeof(request.message), "SoundShaper cannot start: %s (0x%08X). Close it from the PS menu.", what,
             (unsigned)result);
    ps5_log("%s", request.message);
    sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
    for (;;)
        usleep(1000000);
}

/* ---- The screen: two buffers, each frame's canvas copied into the one not shown ---- */

#define BUFFER_SIZE 0x1000000
#define BUFFER_ALIGNMENT 0x200000
#define WRITE_COMBINED 3
#define CPU_GPU_READ_WRITE 0x33
#define PIXEL_FORMAT_R8G8B8A8_SRGB 0x8000000022000000ull
#define FLIP_VSYNC 1

/* The screen's memory is in blocks of 128 x 128 pixels, 64 KB each, and in a block in tiles of 4 x 8 pixels, in this order */
#define BLOCK 128
#define BLOCK_BYTES 0x10000
#define BLOCKS_WIDE ((CANVAS_WIDTH + BLOCK - 1) / BLOCK)

static int video = -1;
static uint8_t *buffers[2];
static int current;

static size_t tile_at(unsigned x, unsigned y)
{
    unsigned in_block = ((y << 5) & 0xf00) ^ ((y << 9) & 0x1000) ^ ((y << 8) & 0x4000) ^ ((x << 5) & 0x380) ^ ((x << 4) & 0x400) ^
                        ((x << 6) & 0x800) ^ ((x << 9) & 0xa000);
    return (size_t)(y / BLOCK * BLOCKS_WIDE + x / BLOCK) * BLOCK_BYTES + in_block;
}

/* The canvas's 0xRRGGBB to the screen's R, G, B, A bytes, tile by tile, past the processor's cache, as the screen does not read that */
static void show_canvas(uint8_t *to)
{
    const uint32_t *from = ps4_canvas + (CANVAS_HEIGHT - SCREEN_ROWS) / 2 * CANVAS_WIDTH;
    const __m128i green = _mm_set1_epi32(0x0000ff00), low = _mm_set1_epi32(0xff), opaque = _mm_set1_epi32((int)0xff000000);
    for (unsigned y = 0; y < SCREEN_ROWS; y += 8)
        for (unsigned x = 0; x < CANVAS_WIDTH; x += 4)
        {
            __m128i *tile = (__m128i *)(to + tile_at(x, y));
            const uint32_t *row = from + (size_t)y * CANVAS_WIDTH + x;
            for (int i = 0; i < 8; i++, row += CANVAS_WIDTH)
            {
                __m128i p = _mm_loadu_si128((const __m128i *)row);
                __m128i red = _mm_and_si128(_mm_srli_epi32(p, 16), low), blue = _mm_slli_epi32(_mm_and_si128(p, low), 16);
                _mm_stream_si128(tile + i, _mm_or_si128(_mm_or_si128(red, blue), _mm_or_si128(_mm_and_si128(p, green), opaque)));
            }
        }
    _mm_sfence();
}

static void display_init(void)
{
    video = sceVideoOutOpen(0xff, 0, 0, 0);
    if (video < 0)
        stop("no screen", video);
    int64_t physical = 0;
    void *memory = 0;
    int result = sceKernelAllocateDirectMemory(0, (int64_t)sceKernelGetDirectMemorySize(), 2 * BUFFER_SIZE, BUFFER_ALIGNMENT, WRITE_COMBINED,
                                               &physical);
    if (result >= 0)
        result = sceKernelMapDirectMemory(&memory, 2 * BUFFER_SIZE, CPU_GPU_READ_WRITE, 0, physical, BUFFER_ALIGNMENT);
    if (result < 0)
        stop("no memory for the screen", result);
    buffers[0] = memory;
    buffers[1] = buffers[0] + BUFFER_SIZE;
    show_canvas(buffers[0]);
    show_canvas(buffers[1]);
    /* Each buffer's pixels, and three things it does without */
    void *addresses[2][4] = {{buffers[0]}, {buffers[1]}};
    _Alignas(8) uint8_t attribute[80] = {0};
    sceVideoOutSetFlipRate(video, 0);
    sceVideoOutSetBufferAttribute2(attribute, PIXEL_FORMAT_R8G8B8A8_SRGB, 0, CANVAS_WIDTH, SCREEN_ROWS, 0, 0, 0);
    result = sceVideoOutRegisterBuffers2(video, 0, 0, addresses, 2, attribute, 0, 0);
    if (result < 0)
        stop("the screen cannot be set up", result);
}

/* Shown at the next vertical blank, waiting for it, which is what paces the app */
void gfx_end(void)
{
    static int failed;
    show_canvas(buffers[current]);
    int result = sceVideoOutSubmitFlip(video, current, FLIP_VSYNC, 0);
    if (result < 0)
    {
        if (!failed++)
            ps5_log("a frame was not shown (0x%08X)", (unsigned)result);
        usleep(16000);
        return;
    }
    /* A second at most, should the screen never answer */
    for (int i = 0; i < 60 && sceVideoOutIsFlipPending(video) > 0; i++)
        sceVideoOutWaitVblank(video);
    current ^= 1;
}

/* ---- The pad ---- */

/* What the app reads of a pad's record, which is longer; there is room for one far longer than any known */
typedef struct
{
    uint32_t buttons;
    uint8_t left_x, left_y, right_x, right_y;
} pad_data;

static int pad = -1;

static void pad_init(void)
{
    int user = 0;
    sceUserServiceInitialize(0);
    int result = sceUserServiceGetInitialUser(&user);
    scePadInit();
    pad = result < 0 ? result : scePadOpen(user, 0, 0, 0);
    ps5_log("controller 0x%08X", (unsigned)pad);
}

unsigned platform_buttons(void)
{
    static const struct
    {
        unsigned pad, app;
    } BUTTONS[] = {
        {0x10, BUTTON_UP},        {0x40, BUTTON_DOWN},      {0x80, BUTTON_LEFT},       {0x20, BUTTON_RIGHT},
        {0x4000, BUTTON_CROSS},   {0x2000, BUTTON_CIRCLE},  {0x8000, BUTTON_SQUARE},   {0x1000, BUTTON_TRIANGLE},
        {0x8, BUTTON_START},      {0x100000, BUTTON_SELECT}, {0x400, BUTTON_L},        {0x800, BUTTON_R},
    };
    static _Alignas(16) uint8_t record[4096];
    static unsigned held;
    static int stick_seen; /* it has been in its middle: until then, what is there may not be a stick */
    if (pad < 0)
        return 0;
    int count = scePadRead(pad, record, 1);
    /* None is no news: what was held still is */
    if (count <= 0)
        return count < 0 ? held = 0 : held;
    pad_data data;
    memcpy(&data, record, sizeof(data));
    held = 0;
    /* While the system's own screens are over the app, its buttons are not for the app, and the top bit says so */
    if (data.buttons & 0x80000000u)
        return 0;
    for (size_t i = 0; i < sizeof(BUTTONS) / sizeof(BUTTONS[0]); i++)
        held |= data.buttons & BUTTONS[i].pad ? BUTTONS[i].app : 0;
    /* The left stick pushed up or down is the D-pad's up or down */
    stick_seen |= data.left_y > 100 && data.left_y < 155;
    if (stick_seen)
        held |= data.left_y < 50 ? BUTTON_UP : data.left_y > 205 ? BUTTON_DOWN : 0;
    return held;
}

/* ---- The folders and the game ---- */

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* A folder the game, this app and FTP can all write in, as each is another user of the console */
static int make_folder(const char *path)
{
    mkdir(path, 0777);
    chmod(path, 0777);
    if (exists(path))
        return 0;
    ps5_log("no %s (%d)", path, errno);
    return -1;
}

int platform_init(void)
{
    ps5_log("SoundShaper " SOUNDSHAPER_VERSION);
    display_init();
    ps5_log("screen ready");
    if (text_init() < 0)
        ps5_log("no font");
    pad_init();
    if (make_folder(ROOT) < 0 || make_folder(ROOT "/mods") < 0 || make_folder(ROOT "/psarcs") < 0)
    {
        snprintf(no_game, sizeof(no_game), "SoundShaper cannot use %s.", ROOT);
        snprintf(no_game_hint, sizeof(no_game_hint), "Start ShadowMountPlus, then open this app again.");
    }
    sceSystemServiceHideSplashScreen();
    ps5_log("started");
    return 0;
}

/* The app is left with the PS button */
int platform_exit_requested(void) { return 0; }

int platform_game_installed(const char *id)
{
    char path[128];
    snprintf(path, sizeof(path), GAMES "/%s/" COPIED, id);
    return exists(path);
}

int platform_game_open(const char *id, game_data *data, platform_say say, char *err, size_t err_len)
{
    memset(data, 0, sizeof(*data));
    if (!platform_game_installed(id))
    {
        snprintf(err, err_len, "Start Sound Shapes once with the SoundShaper payload first.");
        return -1;
    }
    snprintf(data->base, sizeof(data->base), GAMES "/%s", id);
    snprintf(data->patch, sizeof(data->patch), "%s", data->base);
    data->patched = 1;
    char message[300];
    snprintf(message, sizeof(message), "Reading %s", data->base);
    say(0, message);
    return 0;
}

void platform_game_close(game_data *data) { (void)data; }
