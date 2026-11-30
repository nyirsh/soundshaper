#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <vita2d.h>

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "http.h"
#include "mods.h"
#include "server.h"
#include "text.h"

#define MODS_ROOT "ux0:data/soundshaper"
#define BASE_NAME "game_data.psarc"
#define PATCH_NAME "patch_data001.psarc"
#define INSTALLED_NAME "mods.json"
#define LEGACY_INSTALLED_NAME "mods.txt" /* what earlier versions wrote there; removed when found */

#define SS_USA_TITLEID "PCSA00003"
#define SS_EU_TITLEID "PCSF00076"
#define SS_ASIA_TITLEID "PCSD00027"
#define SS_JP_TITLEID "PCSC00024"

static const struct
{
    const char *id, *region;
} TITLES[] = {
    {SS_USA_TITLEID, "USA"},
    {SS_EU_TITLEID, "Europe"},
    {SS_ASIA_TITLEID, "Asia"},
    {SS_JP_TITLEID, "Japan"},
};
#define TITLE_COUNT (int)(sizeof(TITLES) / sizeof(TITLES[0]))

#define BACKGROUND RGBA8(214, 195, 159, 255)
#define TEXT RGBA8(75, 58, 52, 255)
#define MUTED RGBA8(148, 130, 125, 255)
#define SELECTION RGBA8(75, 58, 52, 255)
#define SELECTED_TEXT BACKGROUND
#define SELECTED_FOLDER RGBA8(168, 150, 120, 255)
#define GOOD RGBA8(40, 125, 145, 255)
#define BAD RGBA8(218, 87, 81, 255)
#define CHANGED RGBA8(150, 118, 25, 255)

/* The selected mod's author, version and description, in a panel of its own above the notes */
#define DESC_SIZE 16
#define DESC_LINES 4
#define DESC_LINE_HEIGHT 19
#define DESC_WIDTH 900
#define DESC_LINE_LEN 200
#define DESC_PANEL (12 + (1 + DESC_LINES) * DESC_LINE_HEIGHT)

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* ---- The copies of the game ---- */

static int installed_titles[TITLE_COUNT], title_count, current = -1;
static int choosing, chooser_selected;

static const char *game_id(void) { return TITLES[installed_titles[current]].id; }

static void installed_list_path(const char *id, char *out, size_t len)
{
    snprintf(out, len, "ux0:rePatch/%s/" INSTALLED_NAME, id);
}

static void find_games(void)
{
    title_count = 0;
    for (int i = 0; i < TITLE_COUNT; i++)
    {
        char path[64];
        snprintf(path, sizeof(path), "ux0:app/%s", TITLES[i].id);
        if (exists(path))
            installed_titles[title_count++] = i;
    }
}

/* ---- The mods ---- */

static mod_info *mods;
static int mod_count, selected, scroll;
static int missing_installed; /* mods mods.json names whose folders are gone */

/* Chosen mods whose folders now have a newer version than the one installed */
static int update_count(void)
{
    int n = 0;
    for (int i = 0; i < mod_count; i++)
        if (mods[i].enabled && mods[i].update)
            n++;
    return n;
}

/* Whether the choice differs from what is installed, or a chosen mod has an update */
static int changed(void)
{
    if (missing_installed || update_count())
        return 1;
    for (int i = 0; i < mod_count; i++)
        if (mods[i].enabled != mods[i].installed)
            return 1;
    return 0;
}

static void say_in(unsigned color, const char *message);
static void draw(void);
static int row_count(void);

static int panel_height(void)
{
    return row_count() ? DESC_PANEL : 0;
}

/* The bytes of s that fit in max_w pixels in this size, never part of a UTF-8 character: at least one character */
static size_t fit_prefix(const char *s, int size, int max_w)
{
    char piece[DESC_LINE_LEN];
    size_t n = 0, best = 0;
    while (s[n] && n + 1 < sizeof(piece))
    {
        n++;
        while (s[n] && ((unsigned char)s[n] & 0xC0) == 0x80)
            n++;
        memcpy(piece, s, n);
        piece[n] = 0;
        if (text_width(size, piece) > max_w && best)
            break;
        best = n;
    }
    return best;
}

/*
 * s wrapped to lines of at most max_w pixels, at spaces and at line breaks (a word longer than a line is broken). Up to max_lines go
 * in lines; when there is more, the last ends in "...". Returns how many lines.
 */
static int wrap_text(const char *s, int size, int max_w, char lines[][DESC_LINE_LEN], int max_lines)
{
    int n = 0, more = 0;
    char cur[DESC_LINE_LEN];
    size_t cl = 0;
    cur[0] = 0;
#define PUSH_LINE()                                                  \
    do                                                               \
    {                                                                \
        if (n < max_lines)                                           \
            snprintf(lines[n], DESC_LINE_LEN, "%s", cur);            \
        else                                                         \
            more = 1;                                                \
        n++;                                                         \
        cur[0] = 0;                                                  \
        cl = 0;                                                      \
    } while (0)

    while (*s && !more)
    {
        if (*s == '\n')
        {
            PUSH_LINE();
            s++;
            continue;
        }
        if (*s == ' ' || *s == '\r' || *s == '\t')
        {
            s++;
            continue;
        }
        size_t wl = 0;
        while (s[wl] && s[wl] != ' ' && s[wl] != '\n' && s[wl] != '\r' && s[wl] != '\t')
            wl++;
        char word[DESC_LINE_LEN];
        while (wl > 0 && !more)
        {
            size_t take = wl < sizeof(word) - 1 ? wl : sizeof(word) - 1;
            /* Never cut a UTF-8 character in two */
            while (take < wl && take > 0 && ((unsigned char)s[take] & 0xC0) == 0x80)
                take--;
            memcpy(word, s, take);
            word[take] = 0;
            char joined[DESC_LINE_LEN * 2];
            snprintf(joined, sizeof(joined), "%s%s%s", cur, cl ? " " : "", word);
            if (strlen(joined) < DESC_LINE_LEN && text_width(size, joined) <= max_w)
            {
                snprintf(cur, sizeof(cur), "%s", joined);
                cl = strlen(cur);
                s += take;
                wl -= take;
            }
            else if (cl)
            {
                PUSH_LINE();
            }
            else
            {
                /* A word wider than a whole line */
                size_t part = fit_prefix(word, size, max_w);
                memcpy(cur, word, part);
                cur[part] = 0;
                cl = part;
                s += part;
                wl -= part;
                PUSH_LINE();
            }
        }
    }
    if (!more && cl)
        PUSH_LINE();
#undef PUSH_LINE
    if (more)
    {
        /* The last line shown ends in "...", cut back until it fits */
        char *last = lines[max_lines - 1];
        size_t len = strlen(last);
        for (;;)
        {
            char with[DESC_LINE_LEN + 4];
            snprintf(with, sizeof(with), "%s...", last);
            if (text_width(size, with) <= max_w || len == 0)
            {
                snprintf(last, DESC_LINE_LEN, "%s", with);
                break;
            }
            do
                len--;
            while (len > 0 && ((unsigned char)last[len] & 0xC0) == 0x80);
            last[len] = 0;
        }
        return max_lines;
    }
    return n < max_lines ? n : max_lines;
}

/* Chooses a mod, or not, with the mods it needs or that need it; and says which others that changed */
static void toggle(int index)
{
    char *before = malloc(mod_count);
    if (!before)
        return;
    for (int i = 0; i < mod_count; i++)
        before[i] = (char)!!mods[i].enabled;
    int on = !mods[index].enabled;
    mods_set_enabled(mods, mod_count, index, on);

    char message[160], names[140] = "";
    int others = 0;
    for (int i = 0; i < mod_count; i++)
    {
        if (i == index || before[i] == !!mods[i].enabled)
            continue;
        size_t used = strlen(names);
        if (used + strlen(mods[i].title) + 3 < sizeof(names))
            snprintf(names + used, sizeof(names) - used, "%s%s", others ? ", " : "", mods[i].title);
        else if (used + 4 < sizeof(names) && !strstr(names, "..."))
            snprintf(names + used, sizeof(names) - used, "...");
        others++;
    }
    free(before);
    if (!others)
        return;
    /* Choosing a mod chooses what it needs; un-choosing one un-chooses what needs it */
    snprintf(message, sizeof(message), on ? "Also chose what %s needs: %s." : "Also un-chose what needed %s: %s.", mods[index].title, names);
    say_in(CHANGED, message);
}

/* The mods, chosen as the current game has them installed; or, with keep_choice, as they were chosen */
static void load_mods(int keep_choice)
{
    /* What was chosen, by folder, to keep across reading the folder again */
    char **chosen = 0;
    int chosen_count = 0;
    if (keep_choice)
    {
        chosen = calloc(mod_count ? mod_count : 1, sizeof(char *));
        for (int i = 0; chosen && i < mod_count; i++)
            if (mods[i].enabled)
                chosen[chosen_count++] = strdup(mods[i].folder);
    }

    free(mods);
    mods = 0;
    mods_list(MODS_ROOT, &mods, &mod_count);
    missing_installed = 0;
    if (current >= 0)
    {
        char path[128], missing[512];
        installed_list_path(game_id(), path, sizeof(path));
        missing_installed = mods_read_installed(path, mods, mod_count, missing, sizeof(missing));
        if (missing_installed && !keep_choice)
        {
            char message[200];
            snprintf(message, sizeof(message), "Installed, but no longer in %s: %s. START removes %s.", MODS_ROOT,
                     strtok(missing, "\n"), missing_installed == 1 ? "it" : "them");
            say_in(CHANGED, message);
        }
    }
    if (keep_choice)
    {
        for (int i = 0; i < mod_count; i++)
        {
            mods[i].enabled = 0;
            for (int k = 0; k < chosen_count; k++)
                if (strcmp(chosen[k], mods[i].folder) == 0)
                    mods[i].enabled = 1;
        }
        for (int k = 0; k < chosen_count; k++)
            free(chosen[k]);
    }
    free(chosen);
    /* What the chosen mods need, chosen too: a list installed before a mod needed another may not have it */
    for (int i = 0; i < mod_count; i++)
        if (mods[i].enabled && mods[i].valid)
            mods_set_enabled(mods, mod_count, i, 1);
    /* Installed mods that have a newer version in their folders now */
    int updates = update_count();
    if (updates && !keep_choice)
    {
        char message[200];
        int first = 0;
        while (!(mods[first].enabled && mods[first].update))
            first++;
        if (updates == 1)
            snprintf(message, sizeof(message), "%s has an update (version %s to %s). START installs it.", mods[first].title,
                     mods[first].installed_version, mods[first].version);
        else
            snprintf(message, sizeof(message), "%d installed mods have updates, such as %s. START installs them.", updates,
                     mods[first].title);
        say_in(CHANGED, message);
    }
    if (selected >= row_count())
        selected = row_count() ? row_count() - 1 : 0;
}

/* ---- The mods on the server ---- */

static server_mod *online;
static int online_count, online_loading;

/* The local mod with that id, whether or not it can be installed: or -1 */
static int local_with_id(const char *id)
{
    for (int i = 0; i < mod_count; i++)
        if (mods[i].id[0] && strcmp(mods[i].id, id) == 0)
            return i;
    return -1;
}

/* Whether the server has a higher version of a mod than the one in the mods folder */
static int online_newer(const server_mod *s, int local)
{
    return local >= 0 && (!mods[local].valid || strtod(s->version, 0) > strtod(mods[local].version, 0));
}

/* ---- The screen ---- */

/* The bar at the bottom of the screen (544 high), and what is drawn in it */
#define BAR_Y 509
#define BAR RGBA8(75, 58, 52, 255)
#define BAR_TEXT BACKGROUND

/* Notes on the main screen, such as installed mods that are gone: just above the bar, when there are any */
#define LOG_LINES 8
#define NOTE_HEIGHT 19
static char log_lines[LOG_LINES][160];
static unsigned log_colors[LOG_LINES];

static int note_count(void)
{
    int n = 0;
    for (int i = 0; i < LOG_LINES; i++)
        n += log_lines[i][0] != 0;
    return n;
}

/* The mods' list: from its first row's baseline, a row each this high, down to the notes or the bar */
#define LIST_TOP 108
#define ROW_HEIGHT 26

static int visible_rows(void)
{
    int notes = note_count();
    int bottom = BAR_Y - 6 - (notes ? notes * NOTE_HEIGHT + 8 : 0) - panel_height();
    int rows = (bottom - (LIST_TOP - 20)) / ROW_HEIGHT;
    return rows < 1 ? 1 : rows;
}

/* The install screen: what it does, line by line, and how it ended */
#define TASK_LINES 64
#define TASK_VISIBLE 11
#define TASK_SIZE 18
#define STATUS_SIZE 21
/* The middle of the status line under the install's lines */
#define STATUS_MIDDLE 474
enum
{
    TASK_RUNNING,
    TASK_DONE,
    TASK_WARNING,
    TASK_FAILED
};
static char task_lines[TASK_LINES][160];
static unsigned task_colors[TASK_LINES];
static int task_open, task_state, task_count;
static char task_status[160];
static const char *task_title = "Installing mods";

/* A control in the bar: up to two buttons, drawn as the Vita marks them, then what they do */
typedef enum
{
    GLYPH_NONE,
    GLYPH_CROSS,
    GLYPH_CIRCLE,
    GLYPH_SQUARE,
    GLYPH_DPAD,
    GLYPH_STICK,
    GLYPH_START,
    GLYPH_SELECT,
    GLYPH_TRIANGLE,
    GLYPH_L,
    GLYPH_R
} glyph;
typedef struct
{
    glyph button, also;
    const char *label;
} hint;

/* The middle of the bar, which its buttons and their labels are centred on */
#define BAR_MIDDLE (BAR_Y + (544 - BAR_Y) / 2)

/* START and SELECT are their names on a key cap, in this size */
#define KEY_SIZE 13
/* The bars' labels, in this size */
#define BAR_SIZE 18

/* Buttons drawn as their names on a key cap: START, SELECT and the shoulder buttons */
static int is_key(glyph g) { return g == GLYPH_START || g == GLYPH_SELECT || g == GLYPH_L || g == GLYPH_R; }

static const char *key_name(glyph g)
{
    return g == GLYPH_START ? "START" : g == GLYPH_SELECT ? "SELECT" : g == GLYPH_L ? "L" : "R";
}

static int key_width(glyph g) { return text_width(KEY_SIZE, key_name(g)) + 14; }

/* How much room a button takes in the bar */
static int glyph_width(glyph g)
{
    return is_key(g) ? key_width(g) + 8 : 22;
}

/* A button's symbol in a 16-pixel square at x, y, in colour c over the colour under it */
static void draw_glyph(int x, int y, glyph g, unsigned c, unsigned under)
{
    if (is_key(g))
    {
        /* Its name, in the colour under it, on a key cap with rounded corners */
        int w = key_width(g), h = 20, top = y + 8 - h / 2;
        vita2d_draw_rectangle(x + 2, top, w - 4, h, c);
        vita2d_draw_rectangle(x, top + 2, w, h - 4, c);
        vita2d_draw_rectangle(x + 1, top + 1, w - 2, h - 2, c);
        text_draw(x + 7, text_centred_baseline(y + 8, KEY_SIZE), under, KEY_SIZE, key_name(g));
    }
    else if (g == GLYPH_CROSS)
    {
        for (int i = 0; i < 13; i++)
        {
            vita2d_draw_rectangle(x + 1 + i, y + 1 + i, 2, 2, c);
            vita2d_draw_rectangle(x + 13 - i, y + 1 + i, 2, 2, c);
        }
    }
    else if (g == GLYPH_CIRCLE)
    {
        vita2d_draw_fill_circle(x + 8, y + 8, 7, c);
        vita2d_draw_fill_circle(x + 8, y + 8, 5, under);
    }
    else if (g == GLYPH_SQUARE)
    {
        vita2d_draw_rectangle(x + 2, y + 2, 12, 2, c);
        vita2d_draw_rectangle(x + 2, y + 12, 12, 2, c);
        vita2d_draw_rectangle(x + 2, y + 2, 2, 12, c);
        vita2d_draw_rectangle(x + 12, y + 2, 2, 12, c);
    }
    else if (g == GLYPH_TRIANGLE)
    {
        /* Its outline: two sides of 2-pixel steps from the top, and the base */
        for (int i = 0; i < 12; i++)
        {
            vita2d_draw_rectangle(x + 7 - i / 2, y + 1 + i, 2, 2, c);
            vita2d_draw_rectangle(x + 7 + i / 2, y + 1 + i, 2, 2, c);
        }
        vita2d_draw_rectangle(x + 1, y + 12, 14, 2, c);
    }
    else if (g == GLYPH_DPAD)
    {
        vita2d_draw_rectangle(x + 6, y + 1, 4, 14, c);
        vita2d_draw_rectangle(x + 1, y + 6, 14, 4, c);
    }
    else if (g == GLYPH_STICK)
    {
        vita2d_draw_fill_circle(x + 8, y + 8, 7, c);
        vita2d_draw_fill_circle(x + 8, y + 8, 5, under);
        vita2d_draw_fill_circle(x + 8, y + 8, 3, c);
    }
}

/* The bar at the bottom: each control's button, then what it does */
static void draw_bar(const hint *hints, int count)
{
    vita2d_draw_rectangle(0, BAR_Y, 960, 544 - BAR_Y, BAR);
    int x = 28;
    for (int i = 0; i < count; i++)
    {
        glyph buttons[2] = {hints[i].button, hints[i].also};
        for (int b = 0; b < 2; b++)
        {
            if (buttons[b] == GLYPH_NONE)
                continue;
            draw_glyph(x, BAR_MIDDLE - 8, buttons[b], BAR_TEXT, BAR);
            x += glyph_width(buttons[b]);
        }
        text_draw(x, text_centred_baseline(BAR_MIDDLE, BAR_SIZE), BAR_TEXT, BAR_SIZE, hints[i].label);
        x += text_width(BAR_SIZE, hints[i].label) + 34;
    }
}

/* A rectangle with rounded corners */
static void draw_card(int x, int y, int w, int h, unsigned c)
{
    const int r = 10;
    vita2d_draw_rectangle(x + r, y, w - 2 * r, h, c);
    vita2d_draw_rectangle(x, y + r, w, h - 2 * r, c);
    vita2d_draw_fill_circle(x + r, y + r, r, c);
    vita2d_draw_fill_circle(x + w - r, y + r, r, c);
    vita2d_draw_fill_circle(x + r, y + h - r, r, c);
    vita2d_draw_fill_circle(x + w - r, y + h - r, r, c);
}

/* How an install ended, as a mark in an 18-pixel square at x, y: a tick, a cross, an exclamation mark, or > while it runs */
static void draw_mark(int x, int y, int state, unsigned c)
{
    if (state == TASK_DONE)
    {
        for (int i = 0; i < 6; i++)
            vita2d_draw_rectangle(x + i, y + 8 + i, 3, 3, c);
        for (int i = 0; i < 13; i++)
            vita2d_draw_rectangle(x + 5 + i, y + 13 - i, 3, 3, c);
    }
    else if (state == TASK_FAILED)
    {
        for (int i = 0; i < 15; i++)
        {
            vita2d_draw_rectangle(x + i, y + i, 3, 3, c);
            vita2d_draw_rectangle(x + 14 - i, y + i, 3, 3, c);
        }
    }
    else if (state == TASK_WARNING)
    {
        vita2d_draw_rectangle(x + 7, y, 4, 11, c);
        vita2d_draw_rectangle(x + 7, y + 14, 4, 4, c);
    }
    else
    {
        text_draw(x + 2, text_centred_baseline(y + 9, STATUS_SIZE), c, STATUS_SIZE, ">");
    }
}

static void draw_header(void)
{
    text_draw(30, 40, TEXT, 26, "SoundShaper");
    if (current >= 0 && !choosing)
    {
        text_drawf(30, 72, TEXT, 20, "Game Version: %s (%s)", TITLES[installed_titles[current]].region, game_id());
        /* Which of the copies found this is, at the right of the same row */
        char counter[16];
        snprintf(counter, sizeof(counter), "%d/%d", current + 1, title_count);
        text_draw(930 - text_width(20, counter), 72, MUTED, 20, counter);
    }
}

static void draw_task(void)
{
    text_draw(30, 116, TEXT, 23, task_title);
    draw_card(28, 135, 904, 306, RGBA8(199, 179, 142, 255));
    int first = task_count > TASK_VISIBLE ? task_count - TASK_VISIBLE : 0;
    for (int i = first; i < task_count; i++)
        text_draw(48, 163 + (i - first) * 26, task_colors[i], TASK_SIZE, task_lines[i]);

    unsigned tone = task_state == TASK_DONE ? GOOD : task_state == TASK_FAILED ? BAD
                                                 : task_state == TASK_WARNING  ? CHANGED
                                                                               : TEXT;
    draw_mark(30, STATUS_MIDDLE - 9, task_state, tone);
    text_draw(60, text_centred_baseline(STATUS_MIDDLE, STATUS_SIZE), tone, STATUS_SIZE, task_status);

    static const hint waiting = {GLYPH_NONE, GLYPH_NONE, "Please wait and keep your Vita turned on."};
    static const hint back = {GLYPH_CIRCLE, GLYPH_NONE, "Back"};
    draw_bar(task_state == TASK_RUNNING ? &waiting : &back, 1);
}

/* ---- A mod's details: all of its description, its changelog, and its screenshots ---- */

#define DETAILS_TOP 150             /* the first line of text */
#define DETAILS_LINES 96            /* lines of text kept, at most */
#define DETAILS_VISIBLE 17          /* lines of text that fit above the bar */
#define DETAILS_TEXT_WIDE 900       /* how wide the text is without screenshots */
#define DETAILS_TEXT_NARROW 440     /* and with, which are at its right */
#define SHOT_X 490
#define SHOT_Y 132
#define SHOT_W 440
#define SHOT_H 248                  /* 16:9, as the game's screen */

static int details_open, details_scroll, details_shot, details_line_count;
static int details_mod = -1, details_online = -1; /* which mod it is: in the mods folder, or on the server */
static mod_info details_info;                     /* what it shows of it */
static char details_version_note[64];             /* after its version: which version is installed or downloaded, when another */
static char details_lines[DETAILS_LINES][DESC_LINE_LEN];
static unsigned details_colors[DETAILS_LINES];
static vita2d_texture *details_texture;
static char details_note[160]; /* why the screenshot is not shown, when it is not */

/* Text wrapped onto the details' lines, in a colour */
static void details_add(const char *text, unsigned color, int width)
{
    int room = DETAILS_LINES - details_line_count;
    if (room <= 0)
        return;
    int n = wrap_text(text, DESC_SIZE, width, details_lines + details_line_count, room);
    if (n > room)
        n = room;
    for (int i = 0; i < n; i++)
        details_colors[details_line_count + i] = color;
    details_line_count += n;
}

static void details_free_texture(void)
{
    if (details_texture)
    {
        /* Not while the GPU may still be drawing it */
        vita2d_wait_rendering_done();
        vita2d_free_texture(details_texture);
        details_texture = 0;
    }
}

/* A screenshot loaded from its bytes: PNG and JPEG, by what they start with; WebP and others are said, not shown */
static void details_decode(const unsigned char *data, size_t len, const char *name)
{
    if (len >= 8 && memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0)
        details_texture = vita2d_load_PNG_buffer(data);
    else if (len >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF)
        details_texture = vita2d_load_JPEG_buffer(data, len);
    else if (len >= 12 && memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "WEBP", 4) == 0)
    {
        snprintf(details_note, sizeof(details_note), "WebP images can't be shown here, only on the website.");
        return;
    }
    else
    {
        snprintf(details_note, sizeof(details_note), "Not a PNG, JPEG or WebP image: %s", name);
        return;
    }
    if (!details_texture)
        snprintf(details_note, sizeof(details_note), "Could not be loaded: %s", name);
}

/* The screenshot shown loaded: from the mod's folder, or from the server */
static void details_load_shot(void)
{
    details_free_texture();
    details_note[0] = 0;
    const mod_info *m = &details_info;
    if (details_shot >= m->screenshot_count)
        return;
    buf data = {0};
    char name[64];
    if (details_online >= 0)
    {
        char path[256], err[256];
        int status;
        snprintf(name, sizeof(name), "screenshot %d", details_shot + 1);
        snprintf(path, sizeof(path), SERVER_API "/mods/id/%s/screenshots/%d", online[details_online].id, details_shot);
        snprintf(details_note, sizeof(details_note), "Loading...");
        draw();
        details_note[0] = 0;
        if (http_init(err, sizeof(err)) < 0 || http_get(path, &data, &status, 0, 0, err, sizeof(err)) < 0)
            snprintf(details_note, sizeof(details_note), "%s", err);
        else if (status != 200)
            snprintf(details_note, sizeof(details_note), "The server has no %s (%d).", name, status);
        else
            details_decode((const unsigned char *)data.data, data.len, name);
    }
    else
    {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s/%s", MODS_ROOT, m->folder, m->screenshots[details_shot]);
        snprintf(name, sizeof(name), "%.63s", m->screenshots[details_shot]);
        if (read_file(path, &data) < 0)
            snprintf(details_note, sizeof(details_note), "Not found: %s", m->screenshots[details_shot]);
        else
            details_decode((const unsigned char *)data.data, data.len, m->screenshots[details_shot]);
    }
    buf_free(&data);
}

/* The name of a mod a mod needs: from the mods folder, or the server, else its id */
static const char *dependency_name(const char *id)
{
    int k = mods_find(mods, mod_count, id);
    if (k >= 0)
        return mods[k].title;
    k = server_find(online, online_count, id);
    return k >= 0 ? online[k].name : id;
}

/* The details' text, from details_info, and an extra muted line under its description (who uploaded it, say) */
static void details_fill(const char *extra)
{
    const mod_info *m = &details_info;
    details_scroll = details_shot = details_line_count = 0;
    int width = m->screenshot_count ? DETAILS_TEXT_NARROW : DETAILS_TEXT_WIDE;
    if (m->dependency_count)
    {
        char needs[DESC_LINE_LEN * 4] = "Needs: ";
        for (int d = 0; d < m->dependency_count; d++)
        {
            size_t used = strlen(needs);
            snprintf(needs + used, sizeof(needs) - used, "%s%s", d ? ", " : "", dependency_name(m->dependencies[d]));
        }
        details_add(needs, MUTED, width);
        details_add("", TEXT, width);
    }
    details_add(m->description[0] ? m->description : "No description.", m->description[0] ? TEXT : MUTED, width);
    if (extra && extra[0])
    {
        details_add("", TEXT, width);
        details_add(extra, MUTED, width);
    }
    if (m->repository_url[0])
    {
        char source[MOD_URL_LEN + 16];
        snprintf(source, sizeof(source), "Source: %s", m->repository_url);
        details_add("", TEXT, width);
        details_add(source, MUTED, width);
    }
    if (m->changelog[0])
    {
        char heading[64];
        snprintf(heading, sizeof(heading), "What's new in version %s", m->version);
        details_add("", TEXT, width);
        details_add(heading, GOOD, width);
        details_add(m->changelog, TEXT, width);
    }
    details_open = 1;
    details_load_shot();
}

static void open_details(int index)
{
    details_mod = index;
    details_online = -1;
    details_info = mods[index];
    if (details_info.update)
        snprintf(details_version_note, sizeof(details_version_note), " (%s installed)", details_info.installed_version);
    else
        details_version_note[0] = 0;
    details_fill(0);
}

/* A size in bytes, for people */
static void format_size(long long bytes, char *out, size_t len)
{
    if (bytes < 1024)
        snprintf(out, len, "%lld bytes", bytes);
    else if (bytes < 1024 * 1024)
        snprintf(out, len, "%lld KB", (bytes + 512) / 1024);
    else
        snprintf(out, len, "%.1f MB", bytes / (1024.0 * 1024.0));
}

/* A server mod's details: what the list said, and its changelog, which only its versions have */
static void open_online_details(int index)
{
    const server_mod *s = &online[index];
    details_mod = -1;
    details_online = index;
    memset(&details_info, 0, sizeof(details_info));
    mod_info *m = &details_info;
    snprintf(m->title, sizeof(m->title), "%s", s->name);
    snprintf(m->id, sizeof(m->id), "%s", s->mod_id);
    snprintf(m->version, sizeof(m->version), "%s", s->version);
    snprintf(m->author, sizeof(m->author), "%s", s->author);
    snprintf(m->description, sizeof(m->description), "%s", s->description);
    snprintf(m->category, sizeof(m->category), "%s", s->category);
    snprintf(m->repository_url, sizeof(m->repository_url), "%s", s->repository_url);
    memcpy(m->dependencies, s->dependencies, sizeof(m->dependencies));
    m->dependency_count = s->dependency_count;
    m->screenshot_count = s->screenshot_count < MOD_MAX_SCREENSHOTS ? s->screenshot_count : MOD_MAX_SCREENSHOTS;
    m->valid = 1;

    int local = local_with_id(s->mod_id);
    if (local >= 0 && mods[local].valid && strcmp(mods[local].version, s->version) != 0)
        snprintf(details_version_note, sizeof(details_version_note), " (you have %s)", mods[local].version);
    else
        details_version_note[0] = 0;

    char path[256], err[256];
    int status;
    buf answer = {0};
    snprintf(path, sizeof(path), SERVER_API "/mods/id/%s/versions?count=1", s->id);
    if (http_init(err, sizeof(err)) == 0 && http_get(path, &answer, &status, 0, 0, err, sizeof(err)) == 0 && status == 200)
        server_parse_changelog(answer.data, answer.len, m->changelog, sizeof(m->changelog));
    buf_free(&answer);

    char size[32], extra[200];
    format_size(s->file_size, size, sizeof(size));
    snprintf(extra, sizeof(extra), "Uploaded by %s   |   %d download%s   |   %s", s->uploader[0] ? s->uploader : "someone", s->downloads,
             s->downloads == 1 ? "" : "s", size);
    details_fill(extra);
}

static void close_details(void)
{
    details_free_texture();
    details_open = 0;
}

static void draw_details(void)
{
    const mod_info *m = &details_info;
    text_draw(30, 108, TEXT, 23, m->title);
    text_drawf(30, 132, GOOD, DESC_SIZE, "By %s   |   Version %s%s   |   %s", m->author, m->version, details_version_note, m->category);

    for (int i = details_scroll; i < details_line_count && i < details_scroll + DETAILS_VISIBLE; i++)
        text_draw(30, DETAILS_TOP + 14 + (i - details_scroll) * DESC_LINE_HEIGHT, details_colors[i], DESC_SIZE, details_lines[i]);
    if (details_scroll + DETAILS_VISIBLE < details_line_count)
        text_draw(30, DETAILS_TOP + 14 + DETAILS_VISIBLE * DESC_LINE_HEIGHT, MUTED, DESC_SIZE, "...");

    if (m->screenshot_count)
    {
        int top = SHOT_Y + 18;
        draw_card(SHOT_X, top, SHOT_W, SHOT_H, RGBA8(199, 179, 142, 255));
        if (details_texture)
        {
            /* As big as fits, keeping its shape, in the middle of the card */
            float w = vita2d_texture_get_width(details_texture), h = vita2d_texture_get_height(details_texture);
            float scale = SHOT_W / w < SHOT_H / h ? SHOT_W / w : SHOT_H / h;
            vita2d_draw_texture_scale(details_texture, SHOT_X + (SHOT_W - w * scale) / 2, top + (SHOT_H - h * scale) / 2, scale, scale);
        }
        else
        {
            char lines[3][DESC_LINE_LEN];
            int n = wrap_text(details_note, DESC_SIZE, SHOT_W - 40, lines, 3);
            for (int l = 0; l < n && l < 3; l++)
                text_draw(SHOT_X + 20, top + SHOT_H / 2 + (l - n / 2) * DESC_LINE_HEIGHT, MUTED, DESC_SIZE, lines[l]);
        }
        char counter[32];
        snprintf(counter, sizeof(counter), "Screenshot %d of %d", details_shot + 1, m->screenshot_count);
        text_draw(SHOT_X + SHOT_W - text_width(DESC_SIZE, counter), top + SHOT_H + 22, MUTED, DESC_SIZE, counter);
    }

    hint hints[3];
    int n = 0;
    hints[n++] = (hint){GLYPH_CIRCLE, GLYPH_NONE, "Back"};
    if (details_line_count > DETAILS_VISIBLE)
        hints[n++] = (hint){GLYPH_DPAD, GLYPH_STICK, "Scroll"};
    if (m->screenshot_count > 1)
        hints[n++] = (hint){GLYPH_L, GLYPH_R, "Screenshots"};
    draw_bar(hints, n);
}

/* ---- The mods on the server, in the list ---- */

/* The server's mods the mods folder does not have: how many, and which is the nth of them */
static int extra_count(void)
{
    int n = 0;
    for (int i = 0; i < online_count; i++)
        n += local_with_id(online[i].mod_id) < 0;
    return n;
}

static int extra_at(int nth)
{
    for (int i = 0; i < online_count; i++)
        if (local_with_id(online[i].mod_id) < 0 && nth-- == 0)
            return i;
    return -1;
}

/* The list's rows: the mods folder's mods, then the server's that it does not have */
static int row_count(void) { return mod_count + extra_count(); }

/* The server mod a row is, or -1 for one of the mods folder's */
static int row_online(int row) { return row >= mod_count ? extra_at(row - mod_count) : -1; }

/* The server's mod of a mods folder's mod, when the server has a newer version of it, or it can't be installed and the server has it */
static int row_update(int row)
{
    if (row >= mod_count || !mods[row].id[0])
        return -1;
    int k = server_find(online, online_count, mods[row].id);
    return k >= 0 && online_newer(&online[k], row) ? k : -1;
}

/* A server mod's author, version and description, in the panel under the list, as a local mod's are */
static void draw_online_panel(const server_mod *s, int top)
{
    char lines[DESC_LINES][DESC_LINE_LEN];
    int first = 0;
    if (s->dependency_count)
    {
        char needs[DESC_LINE_LEN * 2] = "Needs: ";
        for (int d = 0; d < s->dependency_count; d++)
        {
            size_t used = strlen(needs);
            snprintf(needs + used, sizeof(needs) - used, "%s%s", d ? ", " : "", dependency_name(s->dependencies[d]));
        }
        first = wrap_text(needs, DESC_SIZE, DESC_WIDTH, lines, 1);
    }
    int n = first + wrap_text(s->description, DESC_SIZE, DESC_WIDTH, lines + first, DESC_LINES - first);
    text_drawf(30, top + 24, GOOD, DESC_SIZE, "By %s   |   Version %s   |   %s   |   On the server, %d download%s", s->author, s->version,
               s->category, s->downloads, s->downloads == 1 ? "" : "s");
    for (int l = 0; l < n; l++)
        text_draw(30, top + 24 + (l + 1) * DESC_LINE_HEIGHT, l < first ? MUTED : TEXT, DESC_SIZE, lines[l]);
    if (n == first)
        text_draw(30, top + 24 + (first + 1) * DESC_LINE_HEIGHT, MUTED, DESC_SIZE, "No description.");
}

/* How wide the bar's controls are, as draw_bar lays them out */
static int bar_width(const hint *hints, int count)
{
    int x = 28;
    for (int i = 0; i < count; i++)
    {
        if (hints[i].button != GLYPH_NONE)
            x += glyph_width(hints[i].button);
        if (hints[i].also != GLYPH_NONE)
            x += glyph_width(hints[i].also);
        x += text_width(BAR_SIZE, hints[i].label) + 34;
    }
    return x - 34;
}

static void draw(void)
{
    vita2d_start_drawing();
    vita2d_clear_screen();
    draw_header();

    if (task_open)
    {
        draw_task();
    }
    else if (title_count == 0)
    {
        text_draw(30, 90, BAD, 20, "Sound Shapes is not installed.");
        text_draw(30, 116, MUTED, 17,
                  "Looked for " SS_USA_TITLEID ", " SS_EU_TITLEID ", " SS_ASIA_TITLEID " and " SS_JP_TITLEID " in ux0:app.");
        draw_bar(0, 0);
    }
    else if (choosing)
    {
        text_draw(30, 80, TEXT, 20, "Which copy of Sound Shapes?");
        for (int i = 0; i < title_count; i++)
        {
            const char *id = TITLES[installed_titles[i]].id;
            char path[128];
            installed_list_path(id, path, sizeof(path));
            if (i == chooser_selected)
                vita2d_draw_rectangle(22, 116 + i * 28 - 20, 916, 27, SELECTION);
            text_drawf(30, 116 + i * 28, i == chooser_selected ? SELECTED_TEXT : TEXT, 20, "%s (%s)%s",
                       TITLES[installed_titles[i]].region, id, exists(path) ? "   mods installed" : "");
        }
        static const hint chooser[] = {{GLYPH_DPAD, GLYPH_STICK, "Choose"}, {GLYPH_CROSS, GLYPH_NONE, "Toggle"}};
        draw_bar(chooser, 2);
    }
    else if (details_open)
    {
        draw_details();
    }
    else
    {
        int y = LIST_TOP, rows = visible_rows(), total = row_count();
        if (total == 0)
        {
            text_draw(30, y, MUTED, 20, "No mods: put each in a folder of its own in " MODS_ROOT "/");
            text_draw(30, y + ROW_HEIGHT, MUTED, 17, "Every mod needs a mod.json: name, id, version, author, description, category, platforms, entities.");
            if (online_loading)
                text_draw(30, y + 2 * ROW_HEIGHT, MUTED, 17, "Getting the mods on the server...");
        }
        for (int i = scroll; i < total && i < scroll + rows; i++, y += ROW_HEIGHT)
        {
            if (i == selected)
                vita2d_draw_rectangle(22, y - 20, 916, 26, SELECTION);
            /* A line between the mods folder's mods and the server's, above the first of the server's */
            if (i == mod_count && i > scroll && i != selected && i - 1 != selected)
                vita2d_draw_rectangle(22, y - 21, 916, 1, MUTED);
            int o = row_online(i);
            if (o >= 0)
            {
                /* One of the server's, not downloaded: its version and size at the right */
                const server_mod *s = &online[o];
                text_drawf(30, y, i == selected ? SELECTED_TEXT : MUTED, 20, "[  ] %s", s->name);
                char size[32], right[96];
                format_size(s->file_size, size, sizeof(size));
                snprintf(right, sizeof(right), "on the server: version %s, %s", s->version, size);
                text_draw(930 - text_width(16, right), y, i == selected ? SELECTED_FOLDER : MUTED, 16, right);
                continue;
            }
            const mod_info *m = &mods[i];
            int newer = row_update(i);
            unsigned color = i == selected ? SELECTED_TEXT : TEXT;
            text_drawf(30, y, color, 20, "%s %s", m->enabled ? "[x]" : "[  ]", m->title);
            /* A mod without a good mod.json cannot be chosen: what is wrong with it is at the right, in red */
            if (!m->valid)
                text_draw(930 - text_width(16, m->error), y, BAD, 16, m->error);
            /* At the right, a chosen mod with an update says so, in ochre, and so does a mod the server has a newer version of; a
               chosen mod another chosen mod needs says so; any other, its folder when its name is not that already: taupe, or a dimmed
               beige on the bar */
            else if ((m->enabled && m->update) || newer >= 0)
            {
                char right[96];
                if (m->enabled && m->update)
                    snprintf(right, sizeof(right), "update: version %s to %s", m->installed_version, m->version);
                else
                    snprintf(right, sizeof(right), "version %s on the server", online[newer].version);
                text_draw(930 - text_width(16, right), y, i == selected ? SELECTED_FOLDER : CHANGED, 16, right);
            }
            else
            {
                char right[160];
                int by = m->enabled ? mods_needed_by(mods, mod_count, i) : -1;
                if (by >= 0)
                    snprintf(right, sizeof(right), "needed by %s", mods[by].title);
                else
                    snprintf(right, sizeof(right), "%s", strcmp(m->title, m->folder) != 0 ? m->folder : "");
                if (right[0])
                    text_draw(930 - text_width(16, right), y, i == selected ? SELECTED_FOLDER : MUTED, 16, right);
            }
        }
        /* While the server's mods are being got, where they will be */
        if (online_loading && total && y < BAR_Y - panel_height() - note_count() * NOTE_HEIGHT - 20)
            text_draw(30, y, MUTED, 17, "Getting the mods on the server...");
        /* The selected mod's author, version and description, above the notes */
        int notes = note_count();
        int top = BAR_Y - 6 - (notes ? notes * NOTE_HEIGHT + 8 : 0) - DESC_PANEL;
        if (total && row_online(selected) >= 0)
        {
            vita2d_draw_rectangle(22, top, 916, 1, MUTED);
            draw_online_panel(&online[row_online(selected)], top);
        }
        else if (mod_count && selected < mod_count)
        {
            const mod_info *m = &mods[selected];
            vita2d_draw_rectangle(22, top, 916, 1, MUTED);
            if (m->valid)
            {
                char lines[DESC_LINES][DESC_LINE_LEN];
                /* The mods it needs, by name, on a line of their own above the description */
                int first = 0;
                if (m->dependency_count)
                {
                    char needs[DESC_LINE_LEN * 2] = "Needs: ";
                    for (int d = 0; d < m->dependency_count; d++)
                    {
                        int k = mods_find(mods, mod_count, m->dependencies[d]);
                        size_t used = strlen(needs);
                        snprintf(needs + used, sizeof(needs) - used, "%s%s", d ? ", " : "", k >= 0 ? mods[k].title : m->dependencies[d]);
                    }
                    first = wrap_text(needs, DESC_SIZE, DESC_WIDTH, lines, 1);
                }
                int n = first + wrap_text(m->description, DESC_SIZE, DESC_WIDTH, lines + first, DESC_LINES - first);
                if (m->update)
                    text_drawf(30, top + 24, GOOD, DESC_SIZE, "By %s   |   Version %s (%s installed)   |   %s", m->author, m->version,
                               m->installed_version, m->category);
                else
                    text_drawf(30, top + 24, GOOD, DESC_SIZE, "By %s   |   Version %s   |   %s", m->author, m->version, m->category);
                for (int l = 0; l < n; l++)
                    text_draw(30, top + 24 + (l + 1) * DESC_LINE_HEIGHT, l < first ? MUTED : TEXT, DESC_SIZE, lines[l]);
                if (n == first)
                    text_draw(30, top + 24 + (first + 1) * DESC_LINE_HEIGHT, MUTED, DESC_SIZE, "No description.");
            }
            else
            {
                text_draw(30, top + 24, BAD, DESC_SIZE, "This mod cannot be installed:");
                text_draw(30, top + 24 + DESC_LINE_HEIGHT, TEXT, DESC_SIZE, m->error);
                text_draw(30, top + 24 + 2 * DESC_LINE_HEIGHT, MUTED, DESC_SIZE,
                          "It needs a mod.json with a name, id, version, author, description, category, platforms and entities.");
            }
        }
        /* The notes, the newest last, ending just above the bar */
        int note_y = BAR_Y - 10 - (note_count() - 1) * NOTE_HEIGHT;
        for (int i = 0; i < LOG_LINES; i++)
        {
            if (!log_lines[i][0])
                continue;
            text_draw(30, note_y, log_colors[i], 16, log_lines[i]);
            note_y += NOTE_HEIGHT;
        }

        /* Install only when the choice differs from what is installed */
        hint hints[8];
        int n = 0, online_row = total ? row_online(selected) : -1, update = total ? row_update(selected) : -1;
        if (total)
            hints[n++] = (hint){GLYPH_DPAD, GLYPH_STICK, "Choose"};
        if (online_row >= 0)
            hints[n++] = (hint){GLYPH_CROSS, GLYPH_NONE, "Download"};
        else if (mod_count && mods[selected].valid)
            hints[n++] = (hint){GLYPH_CROSS, GLYPH_NONE, "Toggle"};
        if (online_row >= 0 || (mod_count && selected < mod_count && mods[selected].valid))
            hints[n++] = (hint){GLYPH_TRIANGLE, GLYPH_NONE, "Details"};
        if (update >= 0)
            hints[n++] = (hint){GLYPH_R, GLYPH_NONE, mods[selected].valid ? "Update" : "Download Again"};
        if (title_count > 1)
            hints[n++] = (hint){GLYPH_SQUARE, GLYPH_NONE, "Change Game"};
        hints[n++] = (hint){GLYPH_SELECT, GLYPH_NONE, "Refresh"};
        if (changed())
            hints[n++] = (hint){GLYPH_START, GLYPH_NONE, "Install"};
        /* When they do not all fit, Choose goes, as the D-pad is plain enough */
        if (bar_width(hints, n) > 940 && total)
        {
            memmove(hints, hints + 1, sizeof(hint) * (size_t)(n - 1));
            n--;
        }
        draw_bar(hints, n);
    }

    vita2d_end_drawing();
    vita2d_swap_buffers();
}

/* A line: in the install screen's list while it is open, else in the main screen's notes */
static void say_in(unsigned color, const char *message)
{
    if (task_open)
    {
        if (task_count == TASK_LINES)
        {
            memmove(task_lines, task_lines + 1, sizeof(task_lines[0]) * (TASK_LINES - 1));
            memmove(task_colors, task_colors + 1, sizeof(task_colors[0]) * (TASK_LINES - 1));
            task_count--;
        }
        snprintf(task_lines[task_count], sizeof(task_lines[0]), "%s", message);
        task_colors[task_count++] = color;
    }
    else
    {
        memmove(log_lines, log_lines + 1, sizeof(log_lines[0]) * (LOG_LINES - 1));
        memmove(log_colors, log_colors + 1, sizeof(log_colors[0]) * (LOG_LINES - 1));
        snprintf(log_lines[LOG_LINES - 1], sizeof(log_lines[0]), "%s", message);
        log_colors[LOG_LINES - 1] = color;
    }
    draw();
}

static void say(void *ctx, const char *message)
{
    (void)ctx;
    unsigned color = strncmp(message, "Skipped", 7) == 0 ? BAD : TEXT;
    /* Progress replaces the line before it, rather than filling the screen */
    if (task_open && task_count && strncmp(message, "Progress:", 9) == 0 && strncmp(task_lines[task_count - 1], "Progress:", 9) == 0)
    {
        snprintf(task_lines[task_count - 1], sizeof(task_lines[0]), "%s", message);
        draw();
        return;
    }
    say_in(color, message);
}

/* How the install ended, shown under its lines */
static void finish(int state, const char *status)
{
    task_state = state;
    snprintf(task_status, sizeof(task_status), "%s", status);
    draw();
}

/* ---- Getting mods from the server ---- */

/* Every PS Vita mod the server has, by name, a page at a time, listed under the mods folder's; what went wrong, said in the notes */
static void load_online(void)
{
    online_loading = 1;
    draw();

    char err[256], why[300] = "";
    buf answer = {0};
    server_mod *got = 0;
    int got_count = 0;
    if (http_init(err, sizeof(err)) < 0)
        snprintf(why, sizeof(why), "%s", err);
    for (int from = 0, pages = 0; !why[0] && from >= 0 && pages < 50; pages++)
    {
        char path[256];
        int status, next = -1;
        snprintf(path, sizeof(path), SERVER_API "/mods?platform=psvita&orderBy=name&descending=false&count=%d&from=%d", SERVER_PAGE_SIZE,
                 from);
        if (http_get(path, &answer, &status, 0, 0, err, sizeof(err)) < 0)
        {
            snprintf(why, sizeof(why), "%s", err);
            break;
        }
        if (server_parse_mods(answer.data, answer.len, &got, &got_count, &next, err, sizeof(err)) < 0)
        {
            if (status != 200 && server_parse_error(answer.data, answer.len, err, sizeof(err)) < 0)
                snprintf(err, sizeof(err), "the server answered %d.", status);
            snprintf(why, sizeof(why), "%s", err);
            break;
        }
        /* Never the same page again */
        from = next > from ? next : -1;
    }
    buf_free(&answer);
    online_loading = 0;

    /* The server's mods out of the list, as they could not be had; the mods folder's still there */
    const char *host = strstr(SERVER_URL, "://") ? strstr(SERVER_URL, "://") + 3 : SERVER_URL;
    if (why[0])
    {
        free(got);
        free(online);
        online = 0;
        online_count = 0;
        char message[400];
        snprintf(message, sizeof(message), "No mods from %s: %s SELECT tries again.", host, why);
        say_in(MUTED, message);
    }
    else
    {
        free(online);
        online = got;
        online_count = got_count;
        int updates = 0, first = -1;
        for (int i = 0; i < mod_count; i++)
            if (row_update(i) >= 0 && mods[i].valid)
            {
                updates++;
                if (first < 0)
                    first = i;
            }
        if (updates)
        {
            char message[200];
            if (updates == 1)
                snprintf(message, sizeof(message), "%s has a newer version on %s: select it and press R to get it.", mods[first].title, host);
            else
                snprintf(message, sizeof(message), "%d of your mods have newer versions on %s, such as %s: R on one gets it.", updates, host,
                         mods[first].title);
            say_in(CHANGED, message);
        }
    }
    if (selected >= row_count())
        selected = row_count() ? row_count() - 1 : 0;
}

/* A download's progress, as a line that replaces itself, said when its percentage changes */
static void download_progress(void *ctx, long long got, long long total)
{
    int *last = ctx;
    if (total <= 0)
        return;
    int percent = (int)(got * 100 / total);
    if (percent == *last)
        return;
    *last = percent;
    char message[32];
    snprintf(message, sizeof(message), "Progress: %d%%", percent);
    say(0, message);
}

/* One server mod downloaded into the mods folder, said line by line: 0, or -1 when it was not */
static int download_one(const server_mod *s)
{
    char size[32], message[300], path[256], err[512], folder[256];
    format_size(s->file_size, size, sizeof(size));
    snprintf(message, sizeof(message), "Downloading %s, version %s (%s)", s->name, s->version, size);
    say_in(TEXT, message);

    buf zip = {0};
    int status, last = -1, result = -1;
    snprintf(path, sizeof(path), SERVER_API "/mods/id/%s/download", s->id);
    if (http_get(path, &zip, &status, download_progress, &last, err, sizeof(err)) < 0)
    {
        snprintf(message, sizeof(message), "Skipped %s: %s", s->name, err);
    }
    else if (status != 200)
    {
        if (server_parse_error(zip.data, zip.len, err, sizeof(err)) < 0)
            snprintf(err, sizeof(err), "the server answered %d", status);
        snprintf(message, sizeof(message), "Skipped %s: %s", s->name, err);
    }
    else
    {
        server_folder_for(MODS_ROOT, mods, mod_count, s->mod_id, folder, sizeof(folder));
        if (server_install_zip(MODS_ROOT, folder, zip.data, zip.len, s->file_size, s->sha256, err, sizeof(err)) < 0)
        {
            snprintf(message, sizeof(message), "Skipped %s: %s", s->name, err);
        }
        else
        {
            snprintf(message, sizeof(message), "Put it in %s/%s", MODS_ROOT, folder);
            result = 0;
        }
    }
    buf_free(&zip);
    say(0, message);
    return result;
}

/*
 * A server mod downloaded into the mods folder, with the mods it needs that the folder does not have (or has, but can't install), and
 * chosen, so that START installs it.
 */
static void download_online(int index)
{
    task_title = "Downloading mods";
    task_open = 1;
    task_count = 0;
    task_state = TASK_RUNNING;
    snprintf(task_status, sizeof(task_status), "Downloading...");
    draw();

    char err[256];
    if (http_init(err, sizeof(err)) < 0)
    {
        finish(TASK_FAILED, err);
        return;
    }
    char *wanted = calloc((size_t)online_count, 1);
    if (!wanted)
    {
        finish(TASK_FAILED, "Out of memory.");
        return;
    }
    /* What it needs, and what they need, that is not in the mods folder already */
    wanted[index] = 1;
    for (int more = 1; more;)
    {
        more = 0;
        for (int i = 0; i < online_count; i++)
            for (int d = 0; wanted[i] && d < online[i].dependency_count; d++)
            {
                const char *id = online[i].dependencies[d];
                int k = server_find(online, online_count, id);
                if (mods_find(mods, mod_count, id) >= 0 || k < 0 || wanted[k])
                    continue;
                wanted[k] = 1;
                more = 1;
            }
    }
    for (int i = 0; i < online_count; i++)
        for (int d = 0; wanted[i] && d < online[i].dependency_count; d++)
        {
            const char *id = online[i].dependencies[d];
            if (mods_find(mods, mod_count, id) < 0 && server_find(online, online_count, id) < 0)
            {
                char message[300];
                snprintf(message, sizeof(message), "%s needs %s, which is neither in your mods nor on the server.", online[i].name, id);
                say_in(BAD, message);
            }
        }

    /* The mod first, then what it needs */
    int tried = 0, got = 0, got_it = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < online_count; i++)
        {
            if (!wanted[i] || (pass == 0) != (i == index))
                continue;
            tried++;
            if (download_one(&online[i]) == 0)
            {
                got++;
                got_it |= i == index;
            }
            /* The next one's folder is chosen knowing this one's */
            load_mods(1);
        }
    free(wanted);

    /* Chosen, with what it needs, so START is there to install them */
    int k = got_it ? mods_find(mods, mod_count, online[index].mod_id) : -1;
    if (k >= 0)
    {
        mods_set_enabled(mods, mod_count, k, 1);
        /* Its row, now with the mods folder's */
        selected = k;
    }
    char message[200];
    if (got == tried)
    {
        if (k >= 0 && changed())
            snprintf(message, sizeof(message), "Downloaded %s%s, and chose it in your mods: START installs it.", online[index].name,
                     got > 1 ? " and what it needs" : "");
        else
            snprintf(message, sizeof(message), "Downloaded %s%s.", online[index].name, got > 1 ? " and what it needs" : "");
        finish(TASK_DONE, message);
    }
    else if (got)
    {
        snprintf(message, sizeof(message), "Downloaded %d of %d mods; see above.", got, tried);
        finish(TASK_WARNING, message);
    }
    else
    {
        finish(TASK_FAILED, tried > 1 ? "Nothing could be downloaded." : "It could not be downloaded.");
    }
}

/* ---- Installing ---- */

/* Where in a folder an archive is (its path relative to the folder), looking a few folders deep */
static int find_archive(const char *folder, const char *relative, const char *name, char *found, size_t found_len, int depth)
{
    char path[512];
    snprintf(path, sizeof(path), relative[0] ? "%s/%s" : "%s%s", folder, relative);
    dir_entry *entries;
    int entry_count;
    if (list_dir(path, &entries, &entry_count) < 0)
        return -1;
    int result = -1;
    for (int e = 0; result < 0 && e < entry_count; e++)
    {
        const char *entry = entries[e].name;
        if (entry[0] == '.')
            continue;
        char child[512];
        snprintf(child, sizeof(child), relative[0] ? "%s/%s" : "%s%s", relative, entry);
        if (strcmp(entry, name) == 0)
        {
            snprintf(found, found_len, "%s", child);
            result = 0;
        }
        else if (depth > 0 && entries[e].is_dir && strcmp(entry, "sce_sys") != 0 && strcmp(entry, "sce_module") != 0)
        {
            result = find_archive(folder, child, name, found, found_len, depth - 1);
        }
    }
    free(entries);
    return result;
}

/* The game's data as the system decrypts it: app_path alone, or with its patch over it */
static int mount(const char *app_path, const char *patch_path, char *point)
{
    memset(point, 0, 16);
    int r = sceAppMgrGameDataMount(app_path, patch_path, NULL, point);
    char message[160];
    snprintf(message, sizeof(message), "Mounting %s%s%s: %s (0x%08X)", app_path, patch_path ? " + " : "", patch_path ? patch_path : "",
             r >= 0 ? point : "failed", (unsigned)r);
    say_in(r >= 0 ? TEXT : BAD, message);
    return r;
}

/* Whether a file is named as an archive is: SoundShaper's own may be the game's two, or another patch archive */
static int is_archive_name(const char *name)
{
    size_t n = strlen(name);
    return n > 6 && strcmp(name + n - 6, ".psarc") == 0;
}

/* Whether the archive at path is one SoundShaper made */
static int is_ours(const char *path)
{
    psarc a;
    char err[256];
    if (psarc_open(&a, path, err, sizeof(err)) < 0)
        return 0;
    int ours = psarc_find(&a, MODS_MARKER) >= 0;
    psarc_close(&a);
    return ours;
}

/* Removes the archives SoundShaper made in the game's rePatch folder, wherever in it they are */
static int remove_archives(const char *folder, const char *relative, int depth)
{
    char path[512];
    snprintf(path, sizeof(path), relative[0] ? "%s/%s" : "%s%s", folder, relative);
    dir_entry *entries;
    int entry_count;
    if (list_dir(path, &entries, &entry_count) < 0)
        return 0;
    int removed = 0;
    for (int e = 0; e < entry_count; e++)
    {
        const char *entry = entries[e].name;
        if (entry[0] == '.')
            continue;
        char child[512], full[512];
        snprintf(child, sizeof(child), relative[0] ? "%s/%s" : "%s%s", relative, entry);
        snprintf(full, sizeof(full), "%s/%s", folder, child);
        if (entries[e].is_dir)
        {
            if (depth > 0)
                removed += remove_archives(folder, child, depth - 1);
            continue;
        }
        if (!is_archive_name(entry))
            continue;
        if (!is_ours(full))
            continue;
        char message[600];
        snprintf(message, sizeof(message), "Deleting %s", full);
        say_in(TEXT, message);
        if (remove(full) == 0)
            removed++;
        else
            say_in(BAD, "It could not be deleted.");
    }
    free(entries);
    return removed;
}

/* The installed list earlier versions wrote, a mods.txt: not used any more, so it goes, quietly */
static void remove_legacy_list(const char *id)
{
    char path[128];
    snprintf(path, sizeof(path), "ux0:rePatch/%s/" LEGACY_INSTALLED_NAME, id);
    if (exists(path))
        remove(path);
}

/* Everything SoundShaper installed for the game: its archives and mods.json, each said as it is deleted */
static void remove_installed(const char *id)
{
    char folder[128], list[128];
    snprintf(folder, sizeof(folder), "ux0:rePatch/%s", id);
    int removed = remove_archives(folder, "", 2);
    installed_list_path(id, list, sizeof(list));
    if (exists(list))
    {
        char message[160];
        snprintf(message, sizeof(message), "Deleting %s", list);
        say_in(TEXT, message);
        remove(list);
        removed++;
    }
    remove_legacy_list(id);
    if (!removed)
        say_in(TEXT, "Nothing of SoundShaper's was installed.");
}

/*
 * rePatch shows the game's rePatch folder over any later mount of its patch folder, SoundShaper's included, so reading the game's
 * archives would read SoundShaper's own instead. Its overlay works file by file, so with SoundShaper's archive set aside (renamed),
 * the game's own shows through again.
 */
#define SET_ASIDE_SUFFIX ".soundshaper-old"
enum
{
    STASH_SET_ASIDE, /* SoundShaper's archives renamed out of the way */
    STASH_RESTORE,   /* back, where nothing has taken their place */
    STASH_DISCARD    /* deleted, as a new install has taken their place */
};

static int stash(const char *folder, const char *relative, int depth, int action)
{
    char path[512];
    snprintf(path, sizeof(path), relative[0] ? "%s/%s" : "%s%s", folder, relative);
    dir_entry *entries;
    int entry_count;
    if (list_dir(path, &entries, &entry_count) < 0)
        return 0;
    int count = 0;
    for (int e = 0; e < entry_count; e++)
    {
        const char *entry = entries[e].name;
        if (entry[0] == '.')
            continue;
        char child[512], full[512], other[540];
        snprintf(child, sizeof(child), relative[0] ? "%s/%s" : "%s%s", relative, entry);
        snprintf(full, sizeof(full), "%s/%s", folder, child);
        if (entries[e].is_dir)
        {
            if (depth > 0)
                count += stash(folder, child, depth - 1, action);
            continue;
        }
        size_t n = strlen(full), suffix = strlen(SET_ASIDE_SUFFIX);
        int set_aside = n > suffix && strcmp(full + n - suffix, SET_ASIDE_SUFFIX) == 0;
        if (action == STASH_SET_ASIDE)
        {
            if (set_aside || !is_archive_name(entry) || !is_ours(full))
                continue;
            snprintf(other, sizeof(other), "%s" SET_ASIDE_SUFFIX, full);
            remove(other);
            if (rename(full, other) == 0)
                count++;
        }
        else if (set_aside)
        {
            snprintf(other, sizeof(other), "%.*s", (int)(n - suffix), full);
            if (action == STASH_DISCARD)
                count += remove(full) == 0;
            else if (!exists(other))
                count += rename(full, other) == 0;
        }
    }
    free(entries);
    return count;
}

static void install(void)
{
    const char *id = game_id();
    char repatch_folder[128];
    int stashed = 0, replaced = 0;
    snprintf(repatch_folder, sizeof(repatch_folder), "ux0:rePatch/%s", id);
    char app[128], patch[128], merged[16] = {0}, app_point[16] = {0}, patch_point[16] = {0};
    char base_rel[256] = "", patch_rel[256] = "", base_file[512], patch_file[512], out[512], tmp[520], list[128], err[512];
    psarc base, patch_archive;
    int have_base = 0, have_patch = 0;
    memset(&base, 0, sizeof(base));
    memset(&patch_archive, 0, sizeof(patch_archive));
    snprintf(app, sizeof(app), "ux0:app/%s", id);
    snprintf(patch, sizeof(patch), "ux0:patch/%s", id);
    installed_list_path(id, list, sizeof(list));
    int patched = exists(patch);

    /* The install screen, until the install ends and O goes back */
    task_title = "Installing mods";
    task_open = 1;
    task_count = 0;
    task_state = TASK_RUNNING;
    snprintf(task_status, sizeof(task_status), "Installing...");
    draw();

    /* Nothing chosen: what was installed goes, and the game plays as it is */
    int any = 0;
    for (int i = 0; i < mod_count; i++)
        any |= mods[i].enabled;
    if (!any)
    {
        remove_installed(id);
        finish(TASK_DONE, "Done");
        goto done;
    }

    /* An install cut short may have left its archive set aside: back first; then out of the way of reading the game's own */
    stash(repatch_folder, "", 2, STASH_RESTORE);
    if (stash(repatch_folder, "", 2, STASH_SET_ASIDE))
        say_in(TEXT, "Setting the installed mods aside, to read the game's own files");
    stashed = 1;

    /* Both at once, which shows the patch's files over the game's; or each on its own */
    const char *base_point = 0, *patch_point_used = 0;
    if (patched && mount(app, patch, merged) >= 0)
    {
        base_point = patch_point_used = merged;
    }
    else
    {
        if (mount(app, NULL, app_point) >= 0)
            base_point = app_point;
        if (patched && mount(patch, NULL, patch_point) >= 0)
            patch_point_used = patch_point;
    }
    if (!base_point && !patch_point_used)
    {
        finish(TASK_FAILED, "The game's data could not be read. Is unsafe homebrew enabled in HENkaku's settings?");
        goto done;
    }

    if (base_point && find_archive(base_point, "", BASE_NAME, base_rel, sizeof(base_rel), 2) == 0)
    {
        snprintf(base_file, sizeof(base_file), "%s/%s", base_point, base_rel);
        if (psarc_open(&base, base_file, err, sizeof(err)) == 0)
            have_base = 1;
        else
            say_in(BAD, err);
    }
    if (patch_point_used && find_archive(patch_point_used, "", PATCH_NAME, patch_rel, sizeof(patch_rel), 2) == 0)
    {
        snprintf(patch_file, sizeof(patch_file), "%s/%s", patch_point_used, patch_rel);
        if (psarc_open(&patch_archive, patch_file, err, sizeof(err)) == 0)
            have_patch = 1;
        else
            say_in(BAD, err);
    }

    /* Without the patch, mods go into the game's own archive */
    const psarc *target = have_patch ? &patch_archive : have_base ? &base
                                                                  : 0;
    const char *target_rel = have_patch ? patch_rel : base_rel;
    if (!target)
    {
        finish(TASK_FAILED, "The game's archives were not found in its data.");
        goto done;
    }
    {
        char message[160];
        snprintf(message, sizeof(message), "Read %s%s%s", have_base ? base_rel : "", have_base && have_patch ? " and " : "",
                 have_patch ? patch_rel : "");
        say_in(TEXT, message);
    }

    /*
     * A patched game reads up to four patch archives, patch_data001 to 004, each over the ones before: the mods go in one of their own,
     * after the game's, with just the files they change, and the game's archives stay as they are. Else, they go into the game's own
     * archive, written whole.
     */
    int only_changes = 0;
    char out_name[64] = "";
    const char *slash = strrchr(target_rel, '/');
    int dir_len = slash ? (int)(slash - target_rel) : 0;
    if (have_patch && strcmp(slash ? slash + 1 : target_rel, PATCH_NAME) == 0)
    {
        for (int n = 2; n <= 4 && !only_changes; n++)
        {
            char mounted[700];
            snprintf(out_name, sizeof(out_name), "patch_data%03d.psarc", n);
            snprintf(mounted, sizeof(mounted), "%s/%.*s%s%s", patch_point_used, dir_len, target_rel, dir_len ? "/" : "", out_name);
            /* A number the game itself does not use, or one SoundShaper wrote before */
            if (!exists(mounted) || is_ours(mounted))
                only_changes = 1;
        }
    }
    if (only_changes)
        snprintf(out, sizeof(out), "ux0:rePatch/%s/%.*s%s%s", id, dir_len, target_rel, dir_len ? "/" : "", out_name);
    else
        snprintf(out, sizeof(out), "ux0:rePatch/%s/%s", id, target_rel);
    snprintf(tmp, sizeof(tmp), "%s.tmp", out);
    if (make_parents(out) < 0)
    {
        finish(TASK_FAILED, "ux0:rePatch could not be made.");
        goto done;
    }

    mods_result result;
    if (mods_build(MODS_ROOT, mods, mod_count, have_patch && have_base ? &base : 0, target, tmp, only_changes, &result, say, 0, err, sizeof(err)) < 0)
    {
        finish(TASK_FAILED, err);
        remove(tmp);
        goto done;
    }
    if (result.files == 0)
    {
        /* Every chosen mod was skipped: nothing of theirs is installed */
        remove_installed(id);
        replaced = 1;
        finish(TASK_FAILED, "No mod could be applied: the game plays as it is.");
        goto done;
    }
    remove(out);
    if (rename(tmp, out) != 0)
    {
        finish(TASK_FAILED, "The archive was made, but could not be put in place.");
        remove(tmp);
        goto done;
    }
    replaced = 1;
    if (mods_write_installed(list, mods, mod_count) < 0)
        say_in(BAD, "mods.json could not be written.");
    remove_legacy_list(id);
    {
        char message[160];
        snprintf(message, sizeof(message), "Installed %d mod%s%s.", result.applied, result.applied == 1 ? "" : "s",
                 result.failed ? "; some were skipped (see above)" : "");
        finish(result.failed ? TASK_WARNING : TASK_DONE, message);
    }
done:
    if (have_base)
        psarc_close(&base);
    if (have_patch)
        psarc_close(&patch_archive);
    if (merged[0])
        sceAppMgrUmount(merged);
    if (app_point[0])
        sceAppMgrUmount(app_point);
    if (patch_point[0])
        sceAppMgrUmount(patch_point);
    /* What was set aside goes once something has taken its place, else it is back as it was */
    if (stashed)
        stash(repatch_folder, "", 2, replaced ? STASH_DISCARD : STASH_RESTORE);
    /* What is installed now, keeping the choice: a mod that was skipped stays chosen, so START can install it once it is fixed */
    load_mods(1);
}

static void choose_game(int index)
{
    current = index;
    choosing = 0;
    selected = scroll = 0;
    load_mods(0);
}

int main(void)
{
    vita2d_init();
    vita2d_set_clear_color(BACKGROUND);
    text_init();
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);

    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(MODS_ROOT, 0777);
    find_games();
    if (title_count == 1)
        choose_game(0);
    else if (title_count > 1)
        choosing = 1;
    if (title_count)
        load_online();

    SceCtrlData pad;
    unsigned last = 0;
    for (;;)
    {
        sceCtrlPeekBufferPositive(0, &pad, 1);
        /* The left stick pushed up or down is the D-pad's up or down */
        unsigned buttons = pad.buttons | (pad.ly < 50 ? SCE_CTRL_UP : 0) | (pad.ly > 205 ? SCE_CTRL_DOWN : 0);
        unsigned pressed = buttons & ~last;
        last = buttons;

        /* The app is left with the PS button, as there is nothing to save */
        if (task_open)
        {
            /* O goes back to the mods, once the install has ended */
            if (task_state != TASK_RUNNING && (pressed & SCE_CTRL_CIRCLE))
                task_open = 0;
        }
        else if (title_count == 0)
        {
            /* Nothing to do */
        }
        else if (choosing)
        {
            if ((pressed & SCE_CTRL_DOWN) && chooser_selected + 1 < title_count)
                chooser_selected++;
            if ((pressed & SCE_CTRL_UP) && chooser_selected > 0)
                chooser_selected--;
            if (pressed & SCE_CTRL_CROSS)
                choose_game(chooser_selected);
        }
        else if (details_open)
        {
            if (pressed & SCE_CTRL_CIRCLE)
                close_details();
            if ((pressed & SCE_CTRL_DOWN) && details_scroll + DETAILS_VISIBLE < details_line_count)
                details_scroll++;
            if ((pressed & SCE_CTRL_UP) && details_scroll > 0)
                details_scroll--;
            int shots = details_info.screenshot_count;
            if (shots > 1 && (pressed & (SCE_CTRL_RTRIGGER | SCE_CTRL_R1 | SCE_CTRL_RIGHT)))
            {
                details_shot = (details_shot + 1) % shots;
                details_load_shot();
            }
            if (shots > 1 && (pressed & (SCE_CTRL_LTRIGGER | SCE_CTRL_L1 | SCE_CTRL_LEFT)))
            {
                details_shot = (details_shot + shots - 1) % shots;
                details_load_shot();
            }
        }
        else
        {
            int total = row_count();
            if ((pressed & SCE_CTRL_DOWN) && selected + 1 < total)
                selected++;
            if ((pressed & SCE_CTRL_UP) && selected > 0)
                selected--;
            /* The chosen row kept in view, and no empty rows at the end while there are mods above */
            int rows = visible_rows();
            if (selected < scroll)
                scroll = selected;
            if (selected >= scroll + rows)
                scroll = selected - rows + 1;
            if (scroll > 0 && total - scroll < rows)
                scroll = total > rows ? total - rows : 0;
            int online_row = total ? row_online(selected) : -1, update = total ? row_update(selected) : -1;
            /* X: chooses one of the mods folder's, or downloads one of the server's */
            if ((pressed & SCE_CTRL_CROSS) && online_row >= 0)
                download_online(online_row);
            else if ((pressed & SCE_CTRL_CROSS) && selected < mod_count && mods[selected].valid)
                toggle(selected);
            else if ((pressed & SCE_CTRL_TRIANGLE) && online_row >= 0)
                open_online_details(online_row);
            else if ((pressed & SCE_CTRL_TRIANGLE) && selected < mod_count && mods[selected].valid)
                open_details(selected);
            /* R: the server's newer version of one of the mods folder's */
            else if ((pressed & (SCE_CTRL_RTRIGGER | SCE_CTRL_R1)) && update >= 0)
                download_online(update);
            else if (pressed & SCE_CTRL_SELECT)
            {
                load_mods(1);
                load_online();
            }
            else if ((pressed & SCE_CTRL_SQUARE) && title_count > 1)
            {
                chooser_selected = current;
                choosing = 1;
            }
            else if ((pressed & SCE_CTRL_START) && changed())
                install();
        }
        draw();
    }
}