#ifndef SOUNDSHAPER_PLATFORM_H
#define SOUNDSHAPER_PLATFORM_H

#include <stddef.h>

/*
 * What each console provides for the app (app.c), which is the same on all of them: the screen, the pads, where the game and the mods are,
 * and reading the game's data. The Vita's is psv/src, the PS3's ps3/src, the PS4's ps4/src. text.h and http.h are theirs too.
 *
 * The app lays its screen out in SCREEN_WIDTH x SCREEN_HEIGHT, the Vita's own; the PS3 and the PS4 draw that layout bigger, to fit
 * their screens.
 */

#define SCREEN_WIDTH 960
#define SCREEN_HEIGHT 544

/* A colour, 0xRRGGBB */
#define RGB(r, g, b) ((unsigned)(r) << 16 | (unsigned)(g) << 8 | (unsigned)(b))

/* ---- The console ---- */

/* A copy of the game the app can install mods for */
typedef struct
{
    const char *id, *region;
} platform_title;

typedef struct
{
    const char *name;           /* in a sentence: "Vita", "PS3", "PS4" */
    const char *mods_root;      /* the mods folder, with no '/' at its end */
    const char *games_place;    /* where the game is looked for, as people know it: "ux0:app" */
    const char *repatch_root;   /* the folder whose <TITLE ID> folders rePatch (or r3patch, or the PS4's plugin) loads over the game */
    const char *l_name, *r_name; /* the shoulder buttons, as the bar names them */
    const char *start_name, *select_name; /* and START and SELECT, where the console calls them something else: else null */
    /* What to say when no copy of the game is found, and what to do about it; null for "not installed", and where it was looked for */
    const char *no_game, *no_game_hint;
    int mods_archive_only; /* mods can only go in an archive of their own after the game's: the PS4's plugin loads no other */
    const platform_title *titles;
    int title_count;
} platform_info;

extern const platform_info platform;

/* The screen, the font and the pads, and the mods folder made: 0, or -1 when the app cannot run */
int platform_init(void);
/* 1 once the system has asked the app to quit (the PS3's XMB) */
int platform_exit_requested(void);

/* ---- Drawing, between gfx_begin and gfx_end, in the layout's pixels ---- */

void gfx_begin(unsigned clear);
void gfx_end(void);
void gfx_rect(int x, int y, int w, int h, unsigned color);
/* A circle, and a line with round ends: both with smooth edges (shape.h) */
void gfx_circle(int x, int y, int radius, unsigned color);
void gfx_line(float x0, float y0, float x1, float y1, float width, unsigned color);

/* An image: a PNG or a JPEG from its bytes, or null when it cannot be loaded */
typedef struct gfx_image gfx_image;
gfx_image *gfx_image_load(const unsigned char *data, size_t len);
int gfx_image_width(const gfx_image *image);
int gfx_image_height(const gfx_image *image);
void gfx_image_draw(const gfx_image *image, float x, float y, float scale);
void gfx_image_free(gfx_image *image);

/* ---- The pads: the buttons held, as one mask, the left stick up or down as the D-pad's ---- */

enum
{
    BUTTON_UP = 1 << 0,
    BUTTON_DOWN = 1 << 1,
    BUTTON_LEFT = 1 << 2,
    BUTTON_RIGHT = 1 << 3,
    BUTTON_CROSS = 1 << 4,
    BUTTON_CIRCLE = 1 << 5,
    BUTTON_SQUARE = 1 << 6,
    BUTTON_TRIANGLE = 1 << 7,
    BUTTON_START = 1 << 8,
    BUTTON_SELECT = 1 << 9,
    BUTTON_L = 1 << 10,
    BUTTON_R = 1 << 11
};

unsigned platform_buttons(void);

/* ---- The game ---- */

/* Whether that copy of the game is installed */
int platform_game_installed(const char *id);

/*
 * The game's data opened for reading, as folders the archives are found in: base, the game's own, and patch, its update's, either empty
 * when it cannot be had (on the Vita, both may be one folder, the patch's files over the game's). patched says whether the game has an
 * update. say tells what it does. 0, or -1 with err saying why nothing could be read.
 */
typedef struct
{
    char base[256], patch[256];
    int patched;
    char mounts[3][16]; /* what game_data_close undoes */
} game_data;

typedef void (*platform_say)(int bad, const char *message);
int platform_game_open(const char *id, game_data *data, platform_say say, char *err, size_t err_len);
void platform_game_close(game_data *data);

#endif
