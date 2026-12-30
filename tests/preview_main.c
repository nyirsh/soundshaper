/*
 * The PS4's app on a computer, for looking at its screens (make preview): the same app.c, drawing and text, with the console's folders
 * under a folder here, no server, and the buttons from the command line. Each screen that differs from the last is saved.
 *   soundshaper-preview <root> <out> [BUTTON...]
 * root has what the console has in /data/soundshaper (mods/, game/<title ID>/, psarcs/). The buttons are the app's (UP DOWN CROSS
 * LEFT RIGHT TRIANGLE CIRCLE SQUARE START SELECT L R, or WAIT for none), pressed one by one; the screens go to out/00.ppm, 01.ppm and so on.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "http.h"
#include "platform.h"
#include "ps4.h"
#include "server.h"
#include "text.h"

static const platform_title TITLES[] = {{"CUSA00090", "USA"}, {"CUSA00040", "Europe"}, {"CUSA00154", "Japan"}, {"CUSA00175", "Asia"}};

/* What differs on the PS5, for comparing with its app (tests/ps5_test.sh) */
#ifdef PREVIEW_PS5
#define NAME "PS5"
#define READING "Reading /data/soundshaper/game/CUSA00090"
#define NO_SERVER "Could not reach the server: is the PS5 online? (0x80431063)"
#else
#define NAME "PS4"
#define READING "Reading the game's scripts"
#define NO_SERVER "There is no server here."
#endif

/* The PS4's (ps4/src/platform_ps4.c), with paths from the current folder: main goes to root */
const platform_info platform = {
    .name = NAME,
    .mods_root = "mods",
    .games_place = "game",
    .repatch_root = "psarcs",
    .l_name = "L1",
    .r_name = "R1",
    .start_name = "OPTIONS",
    .select_name = "TOUCH PAD",
    .no_game = "Sound Shapes is not ready for mods yet.",
    .no_game_hint = "Start it once with the SoundShaper plugin, wait for \"Ready for mods\", then open this app again.",
    .mods_archive_only = 1,
    .titles = TITLES,
    .title_count = 4,
};

static char **presses;
static int press_count, press_at, released = 1, screens;
static char out_folder[1024];

int platform_init(void) { return text_init(); }
int platform_exit_requested(void) { return press_at >= press_count && released > 1; }

unsigned platform_buttons(void)
{
    static const char *NAMES[] = {"UP", "DOWN", "LEFT", "RIGHT", "CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "START", "SELECT", "L", "R"};
    /* Let go between two presses, as the app sees a press by its start */
    if (released++ < 1 || press_at >= press_count)
        return 0;
    released = 0;
    const char *name = presses[press_at++];
    if (strcmp(name, "WAIT") == 0)
        return 0;
    for (int i = 0; i < 12; i++)
        if (strcmp(name, NAMES[i]) == 0)
            return 1u << i;
    fprintf(stderr, "no button %s\n", name);
    exit(2);
}

void gfx_end(void)
{
    static uint32_t last[CANVAS_WIDTH * CANVAS_HEIGHT];
    if (screens && memcmp(last, ps4_canvas, sizeof(last)) == 0)
        return;
    memcpy(last, ps4_canvas, sizeof(last));
    char path[1100];
    snprintf(path, sizeof(path), "%s/%02d.ppm", out_folder, screens++);
    FILE *f = fopen(path, "wb");
    if (!f)
        exit(1);
    fprintf(f, "P6 %d %d 255\n", CANVAS_WIDTH, SCREEN_ROWS);
    const uint32_t *from = ps4_canvas + (CANVAS_HEIGHT - SCREEN_ROWS) / 2 * CANVAS_WIDTH;
    for (size_t i = 0; i < CANVAS_WIDTH * SCREEN_ROWS; i++)
    {
        unsigned char rgb[3] = {(unsigned char)(from[i] >> 16), (unsigned char)(from[i] >> 8), (unsigned char)from[i]};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int platform_game_installed(const char *id)
{
    char path[128];
    struct stat st;
    snprintf(path, sizeof(path), "game/%s/source.txt", id);
    return stat(path, &st) == 0;
}

int platform_game_open(const char *id, game_data *data, platform_say say, char *err, size_t err_len)
{
    (void)err, (void)err_len;
    memset(data, 0, sizeof(*data));
    snprintf(data->base, sizeof(data->base), "game/%s", id);
    snprintf(data->patch, sizeof(data->patch), "game/%s", id);
    data->patched = 1;
    say(0, READING);
    return 0;
}

void platform_game_close(game_data *data) { (void)data; }

int http_init(char *err, size_t err_len)
{
    snprintf(err, err_len, "%s", NO_SERVER);
    return -1;
}

int http_get(const char *path, buf *out, int *status, http_progress progress, void *ctx, char *err, size_t err_len)
{
    (void)path, (void)out, (void)status, (void)progress, (void)ctx;
    return http_init(err, err_len);
}

int app_main(void);

int main(int argc, char **argv)
{
    if (argc < 3 || !realpath(argv[2], out_folder) || chdir(argv[1]) != 0)
    {
        fprintf(stderr, "usage: %s <root> <out> [BUTTON...]\n", argv[0]);
        return 2;
    }
    presses = argv + 3;
    press_count = argc - 3;
    return app_main();
}
