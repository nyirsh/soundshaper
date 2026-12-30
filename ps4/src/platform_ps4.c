/*
 * The PS4 under the app (platform.h): the screen, the pad, and /data/soundshaper. The PS5 has an app of its own (ps5/).
 *
 * The game's files are in an encrypted package that only the game itself can read. So the SoundShaper plugin
 * (gitlab.com/soundshaper/soundshaper-ps4-plugin), which runs in the game, copies its scripts to /data/soundshaper/game/<TITLE ID> the
 * first time the game starts, and gives the game the archives in /data/soundshaper/psarcs/<TITLE ID>.
 */
#include "platform.h"
#include "ps4.h"

#include <orbis/Pad.h>
#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>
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
static char no_game_hint[200] = "Start it once with the SoundShaper plugin, wait for \"Ready for mods\", then open this app again.";

const platform_info platform = {
    .name = "PS4",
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

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* ---- The screen: two buffers, each frame's canvas copied into the one not shown ---- */

#define BUFFER_SIZE (CANVAS_WIDTH * SCREEN_ROWS * 4)
#define BUFFER_ALIGNMENT 0x200000
#define VIDEO_MEMORY ((2 * (size_t)BUFFER_SIZE + BUFFER_ALIGNMENT - 1) / BUFFER_ALIGNMENT * BUFFER_ALIGNMENT)
#define WRITE_COMBINED 3
#define CPU_GPU_READ_WRITE 0x33
#define PIXEL_FORMAT_A8R8G8B8_SRGB 0x80000000u

static int video = -1;
static uint32_t *buffers[2];
static int current;
static int64_t frame;
static OrbisKernelEqueue flips;

static int display_init(void)
{
    video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, 0);
    if (video < 0)
        return -1;
    if (sceKernelCreateEqueue(&flips, "soundshaper flips") < 0 || sceVideoOutAddFlipEvent(flips, video, 0) < 0)
        return -1;
    off_t direct = 0;
    void *memory = 0;
    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), VIDEO_MEMORY, BUFFER_ALIGNMENT, WRITE_COMBINED, &direct) < 0 ||
        sceKernelMapDirectMemory(&memory, VIDEO_MEMORY, CPU_GPU_READ_WRITE, 0, direct, BUFFER_ALIGNMENT) < 0)
        return -1;
    memset(memory, 0, VIDEO_MEMORY);
    buffers[0] = memory;
    buffers[1] = buffers[0] + BUFFER_SIZE / 4;
    OrbisVideoOutBufferAttribute attribute;
    memset(&attribute, 0, sizeof(attribute));
    sceVideoOutSetBufferAttribute(&attribute, PIXEL_FORMAT_A8R8G8B8_SRGB, ORBIS_VIDEO_OUT_TILING_MODE_LINEAR,
                                  ORBIS_VIDEO_OUT_ASPECT_RATIO_16_9, CANVAS_WIDTH, SCREEN_ROWS, CANVAS_WIDTH);
    if (sceVideoOutRegisterBuffers(video, 0, (void *const *)buffers, 2, &attribute) < 0)
        return -1;
    sceVideoOutSetFlipRate(video, ORBIS_VIDEO_OUT_FLIP_60HZ);
    return 0;
}

/* Shown at the next vertical blank, waiting for it, which is what paces the app */
void gfx_end(void)
{
    const uint32_t *from = ps4_canvas + (CANVAS_HEIGHT - SCREEN_ROWS) / 2 * CANVAS_WIDTH;
    uint32_t *to = buffers[current];
    for (size_t i = 0; i < CANVAS_WIDTH * SCREEN_ROWS; i++)
        to[i] = from[i] | 0xff000000u;
    frame++;
    if (sceVideoOutSubmitFlip(video, current, ORBIS_VIDEO_OUT_FLIP_VSYNC, frame) < 0)
    {
        usleep(16000);
        return;
    }
    for (;;)
    {
        OrbisVideoOutFlipStatus status;
        memset(&status, 0, sizeof(status));
        if (sceVideoOutGetFlipStatus(video, &status) < 0 || status.flipArg >= frame)
            break;
        OrbisKernelEvent event;
        int count;
        OrbisKernelUseconds timeout = 1000000;
        if (sceKernelWaitEqueue(flips, &event, 1, &count, &timeout) != 0)
            break;
    }
    current ^= 1;
}

/* ---- The pad ---- */

static int pad = -1;

static void pad_init(void)
{
    int32_t user = 0;
    sceUserServiceInitialize(0);
    sceUserServiceGetInitialUser(&user);
    scePadInit();
    pad = scePadOpen(user, ORBIS_PAD_PORT_TYPE_STANDARD, 0, 0);
}

unsigned platform_buttons(void)
{
    static const struct
    {
        unsigned pad, app;
    } BUTTONS[] = {
        {ORBIS_PAD_BUTTON_UP, BUTTON_UP},
        {ORBIS_PAD_BUTTON_DOWN, BUTTON_DOWN},
        {ORBIS_PAD_BUTTON_LEFT, BUTTON_LEFT},
        {ORBIS_PAD_BUTTON_RIGHT, BUTTON_RIGHT},
        {ORBIS_PAD_BUTTON_CROSS, BUTTON_CROSS},
        {ORBIS_PAD_BUTTON_CIRCLE, BUTTON_CIRCLE},
        {ORBIS_PAD_BUTTON_SQUARE, BUTTON_SQUARE},
        {ORBIS_PAD_BUTTON_TRIANGLE, BUTTON_TRIANGLE},
        {ORBIS_PAD_BUTTON_OPTIONS, BUTTON_START},
        {ORBIS_PAD_BUTTON_TOUCH_PAD, BUTTON_SELECT},
        {ORBIS_PAD_BUTTON_L1, BUTTON_L},
        {ORBIS_PAD_BUTTON_R1, BUTTON_R},
    };
    OrbisPadData data;
    memset(&data, 0, sizeof(data));
    /* While the system's own screens are over the app, its buttons are not for the app, and the top bit says so */
    if (scePadReadState(pad, &data) < 0 || !data.connected || (data.buttons & 0x80000000u))
        return 0;
    unsigned out = 0;
    for (size_t i = 0; i < sizeof(BUTTONS) / sizeof(BUTTONS[0]); i++)
        out |= data.buttons & BUTTONS[i].pad ? BUTTONS[i].app : 0;
    /* The left stick pushed up or down is the D-pad's up or down */
    out |= data.leftStick.y < 50 ? BUTTON_UP : 0;
    out |= data.leftStick.y > 205 ? BUTTON_DOWN : 0;
    return out;
}

/* ---- The folders and the game ---- */

/* A folder the game, this app and FTP can all write in, as each is another user of the console */
static int make_folder(const char *path)
{
    mkdir(path, 0777);
    sceKernelChmod(path, 0777);
    return exists(path) ? 0 : -1;
}

int platform_init(void)
{
    if (display_init() < 0)
        return -1;
    text_init();
    pad_init();
    if (make_folder(ROOT) < 0 || make_folder(ROOT "/mods") < 0 || make_folder(ROOT "/psarcs") < 0)
    {
        snprintf(no_game, sizeof(no_game), "SoundShaper cannot use %s.", ROOT);
        snprintf(no_game_hint, sizeof(no_game_hint),
                 "Load GoldHEN first, then open this app again.");
    }
    sceSystemServiceHideSplashScreen();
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
        snprintf(err, err_len, "Start Sound Shapes once with the SoundShaper plugin first.");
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
