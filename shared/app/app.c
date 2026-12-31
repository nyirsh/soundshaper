/*
 * SoundShaper, the same on the Vita, the PS3 and the PS4: the mods folder's mods and the server's, chosen and installed into the game's rePatch
 * folder. What differs between the consoles is under platform.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "http.h"
#include "mods.h"
#include "platform.h"
#include "server.h"
#include "header_logo.h"
#include "start_screen.h"
#include "text.h"

#define MODS_ROOT platform.mods_root
#define BASE_NAME "game_data.psarc"
#define PATCH_NAME "patch_data001.psarc"
#define MODS_NAME "patch_data002.psarc" /* what SoundShaper writes for a patched game */
#define START_SCREEN_NAME "patch_data003.psarc" /* and next to it, its start screen, for as long as there are mods */
#define CONFIG_NAME "config.json" /* in the mods folder: a file, so the mods' list (folders only) leaves it out */
#define INSTALLED_NAME "mods.json"
#define LEGACY_INSTALLED_NAME "mods.txt" /* what earlier versions wrote there; removed when found */

/* The copies of the game this console has (platform.h) */
#define TITLES platform.titles
#define TITLE_COUNT platform.title_count
#define MAX_TITLES 8

#define BACKGROUND RGB(240, 227, 221)
#define TEXT RGB(75, 58, 52)
#define MUTED RGB(125, 103, 96)
#define GOOD RGB(28, 108, 126)
#define BAD RGB(190, 48, 48)
#define CHANGED RGB(140, 88, 16)
#define WHITE RGB(255, 255, 255)
#define CORAL RGB(244, 102, 107) /* what is on, and what is selected */
#define CORAL_TEXT RGB(58, 21, 19)
#define PEACH RGB(247, 207, 180)
#define PEACH_TEXT RGB(112, 52, 42)
#define SAND RGB(226, 209, 201)
#define TRACK RGB(205, 185, 176) /* what is off, and what is empty */

/* Text of several lines, in the details */
#define DESC_SIZE 16
#define DESC_LINE_HEIGHT 19
#define DESC_LINE_LEN 200

/* The buttons that install and reload, as the console's pad names them */
static const char *start_name(void) { return platform.start_name ? platform.start_name : "START"; }
static const char *select_name(void) { return platform.select_name ? platform.select_name : "SELECT"; }

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* ---- The copies of the game ---- */

static int installed_titles[MAX_TITLES], title_count, current = -1;
static int choosing, chooser_selected;

static const char *game_id(void) { return TITLES[installed_titles[current]].id; }

static void installed_list_path(const char *id, char *out, size_t len)
{
    snprintf(out, len, "%s/%s/" INSTALLED_NAME, platform.repatch_root, id);
}

static void find_games(void)
{
    title_count = 0;
    for (int i = 0; i < TITLE_COUNT && title_count < MAX_TITLES; i++)
        if (platform_game_installed(TITLES[i].id))
            installed_titles[title_count++] = i;
}

/* ---- The mods ---- */

static mod_info *mods;
static int mod_count, selected, scroll;
static int mods_unreadable;   /* the mods folder is there, but what is in it cannot be listed */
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
static void find_extras(void);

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
    snprintf(message, sizeof(message), on ? "Also turned on what %s needs: %s." : "Also turned off what needed %s: %s.", mods[index].title, names);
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
    mods_unreadable = mods_list(MODS_ROOT, &mods, &mod_count) < 0 && exists(MODS_ROOT);
    find_extras();
    missing_installed = 0;
    if (current >= 0)
    {
        char path[128], missing[512];
        installed_list_path(game_id(), path, sizeof(path));
        missing_installed = mods_read_installed(path, mods, mod_count, missing, sizeof(missing));
        if (missing_installed && !keep_choice)
        {
            char message[200];
            snprintf(message, sizeof(message), "Installed, but no longer in %s: %s. %s removes %s.", MODS_ROOT,
                     strtok(missing, "\n"), start_name(), missing_installed == 1 ? "it" : "them");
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
            snprintf(message, sizeof(message), "%s has an update (version %s to %s). %s installs it.", mods[first].title,
                     mods[first].installed_version, mods[first].version, start_name());
        else
            snprintf(message, sizeof(message), "%d installed mods have updates, such as %s. %s installs them.", updates,
                     mods[first].title, start_name());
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

/* The server's mods the mods folder does not have. Found when either changes, as every frame asks for them many times */
static int *extras, extra_count;

static void find_extras(void)
{
    free(extras);
    extra_count = 0;
    extras = online_count ? malloc(sizeof(int) * (size_t)online_count) : 0;
    for (int i = 0; extras && i < online_count; i++)
        if (local_with_id(online[i].mod_id) < 0)
            extras[extra_count++] = i;
}

/* ---- The screen ---- */

/* The bar at the bottom of the screen (544 high), and what is drawn in it */
#define BAR_Y 509
#define BAR RGB(75, 58, 52)
#define BAR_TEXT BACKGROUND

/* Notes on the main screen, such as installed mods that are gone: just above the bar, when there are any */
#define LOG_LINES 8
static char log_lines[LOG_LINES][160];
static unsigned log_colors[LOG_LINES];

static int note_count(void)
{
    int n = 0;
    for (int i = 0; i < LOG_LINES; i++)
        n += log_lines[i][0] != 0;
    return n;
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
    return g == GLYPH_START ? start_name() : g == GLYPH_SELECT ? select_name() : g == GLYPH_L ? platform.l_name : platform.r_name;
}

static int key_width(glyph g) { return text_width(KEY_SIZE, key_name(g)) + 14; }

/* How much room a button takes in the bar */
static int glyph_width(glyph g)
{
    return is_key(g) ? key_width(g) + 8 : 22;
}

/* A rectangle with rounded corners of radius r */
static void draw_round(int x, int y, int w, int h, int r, unsigned c)
{
    gfx_rect(x + r, y, w - 2 * r, h, c);
    gfx_rect(x, y + r, w, h - 2 * r, c);
    gfx_circle(x + r, y + r, r, c);
    gfx_circle(x + w - r, y + r, r, c);
    gfx_circle(x + r, y + h - r, r, c);
    gfx_circle(x + w - r, y + h - r, r, c);
}

/* A button's symbol in a 16-pixel square at x, y, in colour c over the colour under it */
static void draw_glyph(int x, int y, glyph g, unsigned c, unsigned under)
{
    if (is_key(g))
    {
        /* Its name, in the colour under it, on a key cap */
        draw_round(x, y - 2, key_width(g), 20, 4, c);
        text_draw(x + 7, text_centred_baseline(y + 8, KEY_SIZE), under, KEY_SIZE, key_name(g));
    }
    else if (g == GLYPH_CROSS)
    {
        gfx_line(x + 2.5f, y + 2.5f, x + 13.5f, y + 13.5f, 2, c);
        gfx_line(x + 13.5f, y + 2.5f, x + 2.5f, y + 13.5f, 2, c);
    }
    else if (g == GLYPH_CIRCLE)
    {
        gfx_circle(x + 8, y + 8, 7, c);
        gfx_circle(x + 8, y + 8, 5, under);
    }
    else if (g == GLYPH_SQUARE)
    {
        gfx_rect(x + 2, y + 2, 12, 2, c);
        gfx_rect(x + 2, y + 12, 12, 2, c);
        gfx_rect(x + 2, y + 2, 2, 12, c);
        gfx_rect(x + 12, y + 2, 2, 12, c);
    }
    else if (g == GLYPH_TRIANGLE)
    {
        gfx_line(x + 8, y + 2.5f, x + 14.5f, y + 13.5f, 2, c);
        gfx_line(x + 1.5f, y + 13.5f, x + 8, y + 2.5f, 2, c);
        gfx_line(x + 1.5f, y + 13.5f, x + 14.5f, y + 13.5f, 2, c);
    }
    else if (g == GLYPH_DPAD)
    {
        gfx_rect(x + 6, y + 1, 4, 14, c);
        gfx_rect(x + 1, y + 6, 14, 4, c);
    }
    else if (g == GLYPH_STICK)
    {
        gfx_circle(x + 8, y + 8, 7, c);
        gfx_circle(x + 8, y + 8, 5, under);
        gfx_circle(x + 8, y + 8, 3, c);
    }
}

/* The bar at the bottom: each control's button, then what it does */
static void draw_bar(const hint *hints, int count)
{
    gfx_rect(0, BAR_Y, 960, 544 - BAR_Y, BAR);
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


/* How an install ended, as a mark in an 18-pixel square at x, y: a tick, a cross, an exclamation mark, or > while it runs */
static void draw_mark(int x, int y, int state, unsigned c)
{
    if (state == TASK_DONE)
    {
        gfx_line(x + 2, y + 10, x + 7, y + 15, 3, c);
        gfx_line(x + 7, y + 15, x + 18, y + 4, 3, c);
    }
    else if (state == TASK_FAILED)
    {
        gfx_line(x + 2, y + 2, x + 16, y + 16, 3, c);
        gfx_line(x + 16, y + 2, x + 2, y + 16, 3, c);
    }
    else if (state == TASK_WARNING)
    {
        gfx_line(x + 9, y + 2, x + 9, y + 10, 4, c);
        gfx_circle(x + 9, y + 16, 2, c);
    }
    else
    {
        text_draw(x + 2, text_centred_baseline(y + 9, STATUS_SIZE), c, STATUS_SIZE, ">");
    }
}

static gfx_image *header_logo;

static void draw_header(void)
{
    if (header_logo)
        gfx_image_draw(header_logo, 16, 14, 40.0f / gfx_image_width(header_logo));
    text_draw(68, 42, TEXT, 24, "SoundShaper");
    if (current >= 0 && !choosing)
    {
        char game[64];
        snprintf(game, sizeof(game), "%s, %s", TITLES[installed_titles[current]].region, game_id());
        int w = text_width(16, game) + 30;
        draw_round(944 - w, 19, w, 30, 15, SAND);
        text_draw(944 - w + 15, text_centred_baseline(34, 16), TEXT, 16, game);
    }
}

static void draw_task(void)
{
    text_draw(30, 116, TEXT, 23, task_title);
    draw_round(28, 135, 904, 306, 14, WHITE);
    int first = task_count > TASK_VISIBLE ? task_count - TASK_VISIBLE : 0;
    for (int i = first; i < task_count; i++)
        text_draw(48, 163 + (i - first) * 26, task_colors[i], TASK_SIZE, task_lines[i]);

    unsigned tone = task_state == TASK_DONE ? GOOD : task_state == TASK_FAILED ? BAD
                                                 : task_state == TASK_WARNING  ? CHANGED
                                                                               : TEXT;
    draw_mark(30, STATUS_MIDDLE - 9, task_state, tone);
    text_draw(60, text_centred_baseline(STATUS_MIDDLE, STATUS_SIZE), tone, STATUS_SIZE, task_status);

    static char wait_text[64];
    snprintf(wait_text, sizeof(wait_text), "Please wait and keep your %s turned on.", platform.name);
    const hint waiting = {GLYPH_NONE, GLYPH_NONE, wait_text};
    static const hint back = {GLYPH_CIRCLE, GLYPH_NONE, "Back"};
    draw_bar(task_state == TASK_RUNNING ? &waiting : &back, 1);
}

/* ---- A mod's details: all of its description, its changelog, and its screenshots ---- */

#define DETAILS_TOP 150             /* the first line of text */
#define DETAILS_LINES 96            /* lines of text kept, at most */
#define DETAILS_VISIBLE 17          /* lines of text that fit above the bar */
#define DETAILS_TEXT_WIDE 890       /* how wide the text is without screenshots */
#define DETAILS_TEXT_NARROW 440     /* and with, which are at its right */
#define SHOT_X 486
#define SHOT_Y 132
#define SHOT_W 440
#define SHOT_H 248                  /* 16:9, as the game's screen */

static int details_open, details_scroll, details_shot, details_line_count;
static int details_mod = -1, details_online = -1; /* which mod it is: in the mods folder, or on the server */
static mod_info details_info;                     /* what it shows of it */
static char details_version_note[64];             /* after its version: which version is installed or downloaded, when another */
static char details_lines[DETAILS_LINES][DESC_LINE_LEN];
static unsigned details_colors[DETAILS_LINES];
static gfx_image *details_texture;
static char details_note[160]; /* why the screenshot is not shown, when it is not */

/* Text wrapped onto the details' lines, in a colour */
static void details_add(const char *text, unsigned color, int width)
{
    int room = DETAILS_LINES - details_line_count;
    if (room <= 0)
        return;
    int n = text[0] ? wrap_text(text, DESC_SIZE, width, details_lines + details_line_count, room) : 1;
    if (!text[0])
        details_lines[details_line_count][0] = 0;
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
        gfx_image_free(details_texture);
        details_texture = 0;
    }
}

/* A screenshot loaded from its bytes: PNG and JPEG, by what they start with; WebP and others are said, not shown */
static void details_decode(const unsigned char *data, size_t len, const char *name)
{
    if ((len >= 8 && memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0) || (len >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF))
        details_texture = gfx_image_load(data, len);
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

static const char *category_name(const char *key);

static void draw_details(void)
{
    const mod_info *m = &details_info;
    draw_round(16, 68, 928, 424, 14, WHITE);
    text_draw(34, 104, TEXT, 23, m->title);
    text_drawf(34, 128, MUTED, DESC_SIZE, "By %s, version %s%s, %s", m->author, m->version, details_version_note, category_name(m->category));

    for (int i = details_scroll; i < details_line_count && i < details_scroll + DETAILS_VISIBLE; i++)
        text_draw(34, DETAILS_TOP + 14 + (i - details_scroll) * DESC_LINE_HEIGHT, details_colors[i], DESC_SIZE, details_lines[i]);
    if (details_scroll + DETAILS_VISIBLE < details_line_count)
        text_draw(34, DETAILS_TOP + 14 + DETAILS_VISIBLE * DESC_LINE_HEIGHT, MUTED, DESC_SIZE, "...");

    if (m->screenshot_count)
    {
        int top = SHOT_Y + 18;
        if (!details_texture)
            gfx_rect(SHOT_X, top, SHOT_W, SHOT_H, PEACH);
        if (details_texture)
        {
            /* As big as fits, keeping its shape, in the middle of the card */
            float w = gfx_image_width(details_texture), h = gfx_image_height(details_texture);
            float scale = SHOT_W / w < SHOT_H / h ? SHOT_W / w : SHOT_H / h;
            gfx_image_draw(details_texture, SHOT_X + (SHOT_W - w * scale) / 2, top + (SHOT_H - h * scale) / 2, scale);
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

/* The list's rows: the mods folder's mods, then the server's that it does not have */
static int row_count(void) { return mod_count + extra_count; }

/* The server mod a row is, or -1 for one of the mods folder's */
static int row_online(int row) { return row >= mod_count && row - mod_count < extra_count ? extras[row - mod_count] : -1; }

/* The server's mod of a mods folder's mod, when the server has a newer version of it, or it can't be installed and the server has it */
static int row_update(int row)
{
    if (row >= mod_count || !mods[row].id[0])
        return -1;
    int k = server_find(online, online_count, mods[row].id);
    return k >= 0 && online_newer(&online[k], row) ? k : -1;
}

/* A server mod's author, version and description, in the panel under the list, as a local mod's are */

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

/* ---- The main screen: the categories, the mods of the chosen one, and the selected mod's card ---- */

typedef struct { const char *key, *name; } category;
/* The server's fixed list, with the two that are always there above it; a mod with any other goes in Other */
static const category CATEGORIES[] = {
    {0, "All mods"}, {0, "Turned on"}, {"qol", "Quality of life"}, {"online", "Online"}, {"cheat", "Cheats"},
    {"custom_content", "Custom content"}, {"unused_content", "Unused content"}, {"graphics", "Graphics"}, {"debug", "Debug"},
    {"other", "Other"}, {"library", "Libraries"}};
#define CATEGORY_COUNT ((int)(sizeof(CATEGORIES) / sizeof(CATEGORIES[0])))
#define CATEGORY_ON 1
#define CATEGORY_OTHER 9

#define CAT_X 16
#define CAT_W 210
#define HOME_TOP 68
#define CAT_H 38
#define LIST_X 240
#define LIST_W 380
#define ITEM_H 44
#define SIDE_X 640
#define SIDE_W 304
#define SIDE_H 424
#define SIDE_PAD 14
#ifndef REST_FRAMES
#define REST_FRAMES 12 /* how long a row is selected before its screenshot is loaded */
#endif

static int chosen_category, view_at, view_count, menu_open, menu_at, idle_frames;
static int *view, view_room;
static gfx_image *side_image;
static char side_for[600]; /* the picture side_image is of, or was tried for */

/* Text cut to fit, ending in "..." */
static void text_fit(int x, int baseline, unsigned c, int size, int max_w, const char *s)
{
    char cut[DESC_LINE_LEN + 4];
    if (text_width(size, s) > max_w)
    {
        snprintf(cut, sizeof(cut), "%.*s...", (int)fit_prefix(s, size, max_w - text_width(size, "...")), s);
        s = cut;
    }
    text_draw(x, baseline, c, size, s);
}

static int category_of(const char *key)
{
    for (int i = 2; i < CATEGORY_COUNT; i++)
        if (strcmp(CATEGORIES[i].key, key) == 0)
            return i;
    return CATEGORY_OTHER;
}

static const char *category_name(const char *key) { return CATEGORIES[category_of(key)].name; }

static int row_in(int row, int c)
{
    int o = row_online(row);
    if (c == 0)
        return 1;
    if (c == CATEGORY_ON)
        return o < 0 && mods[row].enabled;
    return category_of(o >= 0 ? online[o].category : mods[row].category) == c;
}

/* The rows shown, and the selected one among them: the same mod when it is there, else the one in its place */
static void sync_view(void)
{
    int found = -1, total = row_count();
    if (total > view_room)
    {
        int *more = realloc(view, sizeof(int) * (size_t)total);
        if (more)
            view = more, view_room = total;
    }
    view_count = 0;
    for (int i = 0; i < total && view_count < view_room; i++)
        if (row_in(i, chosen_category))
        {
            if (i == selected)
                found = view_count;
            view[view_count++] = i;
        }
    if (found >= 0)
        view_at = found;
    if (view_at >= view_count)
        view_at = view_count ? view_count - 1 : 0;
    if (view_count)
        selected = view[view_at];
}

static int change_count(void)
{
    int n = missing_installed;
    for (int i = 0; i < mod_count; i++)
        n += mods[i].enabled != mods[i].installed || (mods[i].enabled && mods[i].update);
    return n;
}

/* A category's picture, in 18 pixels at x, y: c on under */
static void draw_icon(int which, int x, int y, unsigned c, unsigned under)
{
    switch (which)
    {
    case 0:
        for (int i = 0; i < 4; i++)
            draw_round(x + 1 + i % 2 * 9, y + 1 + i / 2 * 9, 7, 7, 2, c);
        break;
    case 1:
        draw_round(x, y + 4, 18, 10, 5, c);
        gfx_circle(x + 13, y + 9, 3, under);
        break;
    case 2:
        gfx_line(x + 5, y + 6.5f, x + 9, y + 11, 8, c);
        gfx_line(x + 13, y + 6.5f, x + 9, y + 11, 8, c);
        break;
    case 3:
        gfx_circle(x + 9, y + 9, 8, c);
        gfx_circle(x + 9, y + 9, 6, under);
        gfx_rect(x + 2, y + 8, 14, 2, c);
        gfx_rect(x + 8, y + 2, 2, 14, c);
        break;
    case 4:
        gfx_circle(x + 5, y + 9, 5, c);
        gfx_circle(x + 5, y + 9, 2, under);
        gfx_rect(x + 9, y + 8, 9, 2, c);
        gfx_rect(x + 12, y + 9, 2, 5, c);
        gfx_rect(x + 16, y + 9, 2, 5, c);
        break;
    case 5:
        draw_round(x + 1, y + 1, 16, 16, 4, c);
        gfx_rect(x + 5, y + 8, 8, 2, under);
        gfx_rect(x + 8, y + 5, 2, 8, under);
        break;
    case 6:
        gfx_rect(x + 1, y + 2, 16, 4, c);
        gfx_rect(x + 2, y + 7, 14, 9, c);
        gfx_rect(x + 6, y + 9, 6, 2, under);
        break;
    case 7:
        gfx_circle(x + 9, y + 5, 4, c);
        gfx_circle(x + 4, y + 13, 4, c);
        gfx_circle(x + 14, y + 13, 4, c);
        break;
    case 8:
        draw_round(x, y + 2, 18, 14, 3, c);
        gfx_line(x + 4, y + 6, x + 7, y + 9, 1.6f, under);
        gfx_line(x + 7, y + 9, x + 4, y + 12, 1.6f, under);
        gfx_line(x + 9.5f, y + 12, x + 13.5f, y + 12, 1.6f, under);
        break;
    case 9:
        for (int i = 0; i < 3; i++)
            gfx_circle(x + 3 + i * 6, y + 9, 2, c);
        break;
    default:
        gfx_rect(x + 2, y + 2, 4, 14, c);
        gfx_rect(x + 7, y + 2, 4, 14, c);
        gfx_rect(x + 12, y + 5, 4, 11, c);
    }
}

/* A cloud with an arrow down: on the server, not here */
static void draw_cloud(int x, int y, unsigned c, unsigned under)
{
    gfx_circle(x + 6, y + 9, 5, c);
    gfx_circle(x + 12, y + 7, 6, c);
    gfx_circle(x + 19, y + 9, 5, c);
    gfx_rect(x + 6, y + 9, 13, 5, c);
    gfx_line(x + 12, y + 4.5f, x + 12, y + 11, 1.6f, under);
    gfx_line(x + 9.5f, y + 8.5f, x + 12, y + 11, 1.6f, under);
    gfx_line(x + 14.5f, y + 8.5f, x + 12, y + 11, 1.6f, under);
}

static void draw_switch(int x, int y, int on)
{
    draw_round(x, y, 38, 22, 11, on ? CORAL : TRACK);
    gfx_circle(x + (on ? 27 : 11), y + 11, 8, WHITE);
}

/* What something to choose is on: a white card with a coral edge when it is the selected one, else nothing */
static void draw_choice(int x, int y, int w, int h, int is_selected)
{
    if (!is_selected)
        return;
    draw_round(x, y, w, h, 10, CORAL);
    draw_round(x + 2, y + 2, w - 4, h - 4, 8, WHITE);
}

/* A few words on peach, ending at right; how wide that is */
static int draw_pill(int right, int middle, const char *s)
{
    int w = text_width(14, s) + 18;
    draw_round(right - w, middle - 11, w, 22, 11, PEACH);
    text_draw(right - w + 9, text_centred_baseline(middle, 14), PEACH_TEXT, 14, s);
    return w;
}

/* The strip at the bottom: the newest notes, until a button is pressed, or that the server is being asked */
#define STRIP_LINES 3
static int strip_lines(void)
{
    int n = note_count() + online_loading;
    return n > STRIP_LINES ? STRIP_LINES : n;
}

/* How high it is, with the room above it: 0 without one */
static int strip_height(void) { return strip_lines() ? strip_lines() * 20 + 14 + 8 : 0; }

static void draw_strip(void)
{
    int n = strip_lines(), h = strip_height() - 8, y = HOME_TOP + SIDE_H + 7 - h;
    if (!n)
        return;
    draw_round(LIST_X, y, SIDE_X + SIDE_W - LIST_X, h, 10, PEACH);
    for (int i = 0; i < n; i++)
    {
        int asking = online_loading && i == n - 1;
        const char *s = asking ? "Getting the mods on the server..." : log_lines[LOG_LINES - (n - online_loading) + i];
        text_fit(LIST_X + 14, y + 22 + i * 20, PEACH_TEXT, 15, SIDE_X + SIDE_W - LIST_X - 28, s);
    }
}

static int list_rows(void) { return (BAR_Y - 12 - HOME_TOP - strip_height()) / ITEM_H; }

static void draw_item(int row, int y, int is_selected)
{
    int middle = y + (ITEM_H - 4) / 2, right = LIST_X + LIST_W - 14, o = row_online(row);
    draw_choice(LIST_X, y, LIST_W, ITEM_H - 4, is_selected);
    int base = text_centred_baseline(middle, 18), left = LIST_X + 14;
    if (o >= 0)
    {
        draw_cloud(right - 31, middle - 8, is_selected ? TEXT : MUTED, is_selected ? WHITE : BACKGROUND);
        text_fit(left, base, is_selected ? TEXT : MUTED, 18, right - 46 - left, online[o].name);
        return;
    }
    const mod_info *m = &mods[row];
    if (!m->valid)
    {
        text_draw(right - 19 - text_width(20, "!") / 2, text_centred_baseline(middle, 20), BAD, 20, "!");
        text_fit(left, base, MUTED, 18, right - 46 - left, m->title);
        return;
    }
    draw_switch(right - 38, middle - 11, m->enabled);
    int edge = right - 50;
    if ((m->enabled && m->update) || row_update(row) >= 0)
        edge -= draw_pill(edge, middle, "Update") + 8;
    text_fit(left, base, TEXT, 18, edge - left, m->title);
}

/* The selected mod's first screenshot, once it has been selected for a moment; the server's are only in the details */
static void load_side(void)
{
    char want[600] = "";
    if (view_count && row_online(selected) < 0 && mods[selected].valid && mods[selected].screenshot_count)
        snprintf(want, sizeof(want), "%s/%s/%s", MODS_ROOT, mods[selected].folder, mods[selected].screenshots[0]);
    if (strcmp(want, side_for) == 0)
        return;
    snprintf(side_for, sizeof(side_for), "%s", want);
    if (side_image)
        gfx_image_free(side_image);
    side_image = 0;
    buf data = {0};
    if (want[0] && read_file(want, &data) == 0)
    {
        details_decode((const unsigned char *)data.data, data.len, want);
        side_image = details_texture;
        details_texture = 0;
    }
    buf_free(&data);
}

static void draw_side(void)
{
    int side_h = strip_height() ? SIDE_H + 7 - strip_height() : SIDE_H;
    draw_round(SIDE_X, HOME_TOP, SIDE_W, side_h, 14, WHITE);
    if (!view_count)
        return;
    int o = row_online(selected), x = SIDE_X + SIDE_PAD, w = SIDE_W - 2 * SIDE_PAD, y = HOME_TOP + SIDE_PAD, bottom = HOME_TOP + side_h - SIDE_PAD;
    const mod_info *m = o < 0 ? &mods[selected] : 0;
    const server_mod *s = o >= 0 ? &online[o] : 0;
    char path[600] = "";
    if (m && m->valid && m->screenshot_count)
        snprintf(path, sizeof(path), "%s/%s/%s", MODS_ROOT, m->folder, m->screenshots[0]);
    if (path[0])
    {
        int h = w * 9 / 16;
        if (!side_image || strcmp(path, side_for) != 0)
            gfx_rect(x, y, w, h, PEACH);
        else
        {
            float iw = gfx_image_width(side_image), ih = gfx_image_height(side_image), k = w / iw < h / ih ? w / iw : h / ih;
            gfx_image_draw(side_image, x + (w - iw * k) / 2, y + (h - ih * k) / 2, k);
        }
        y += h + 8;
    }
    char lines[16][DESC_LINE_LEN];
    int n = wrap_text(m ? m->title : s->name, 21, w, lines, 2);
    for (int i = 0; i < n; i++, y += 25)
        text_draw(x, y + 22, TEXT, 21, lines[i]);
    char by[300];
    if (m && m->valid && m->update)
        snprintf(by, sizeof(by), "By %s, version %s (%s installed)", m->author, m->version, m->installed_version);
    else
        snprintf(by, sizeof(by), "By %s, version %s", m ? m->author : s->author, m ? m->version : s->version);
    if (!m || m->valid)
        text_fit(x, y + 20, MUTED, 15, w, by);
    y += 34;
    if (!m || m->valid)
    {
        const char *name = CATEGORIES[category_of(m ? m->category : s->category)].name;
        draw_pill(x + text_width(14, name) + 18, y + 11, name);
        y += 34;
    }

    /* At the bottom: where the mod stands */
    char status[300], size[32];
    unsigned tone = MUTED;
    int newer = m ? row_update(selected) : -1, by_mod = m && m->enabled ? mods_needed_by(mods, mod_count, selected) : -1;
    if (s)
    {
        format_size(s->file_size, size, sizeof(size));
        snprintf(status, sizeof(status), "On the server, %s%s", size, s->screenshot_count ? ". Screenshots in the details." : "");
    }
    else if (!m->valid)
        snprintf(status, sizeof(status), "This mod cannot be installed."), tone = BAD;
    else if (newer >= 0)
        snprintf(status, sizeof(status), "Version %s is on the server.", online[newer].version), tone = CHANGED;
    else if (m->enabled && m->update)
        snprintf(status, sizeof(status), "The update is not installed yet."), tone = CHANGED;
    else if (m->enabled != m->installed)
        snprintf(status, sizeof(status), m->enabled ? "Turned on, not installed yet." : "Turned off, still in the game."), tone = CHANGED;
    else if (by_mod >= 0)
        snprintf(status, sizeof(status), "Needed by %s.", mods[by_mod].title);
    else
        snprintf(status, sizeof(status), m->enabled ? "In the game." : "Turned off."), tone = m->enabled ? GOOD : MUTED;
    int sn = wrap_text(status, 15, w, lines, 2);
    for (int i = 0; i < sn; i++)
        text_draw(x, bottom - 3 - (sn - 1 - i) * 19, tone, 15, lines[i]);

    const char *text = m && !m->valid ? m->error : m ? m->description : s->description;
    int room = (bottom - sn * 19 - 12 - y) / 21;
    if (room > 16)
        room = 16;
    n = room > 0 ? wrap_text(text[0] ? text : "No description.", 16, w, lines, room) : 0;
    for (int i = 0; i < n; i++)
        text_draw(x, y + 16 + i * 21, TEXT, 16, lines[i]);
}

static void draw_home_bar(void)
{
    hint hints[8];
    int n = 0, o = view_count ? row_online(selected) : -1, local = view_count && o < 0 && mods[selected].valid;
    hints[n++] = (hint){GLYPH_L, GLYPH_R, "Category"};
    if (o >= 0)
        hints[n++] = (hint){GLYPH_CROSS, GLYPH_NONE, "Download"};
    else if (local)
        hints[n++] = (hint){GLYPH_CROSS, GLYPH_NONE, mods[selected].enabled ? "Turn off" : "Turn on"};
    if (o >= 0 || local)
        hints[n++] = (hint){GLYPH_TRIANGLE, GLYPH_NONE, "Details"};
    if (view_count && row_update(selected) >= 0)
        hints[n++] = (hint){GLYPH_SQUARE, GLYPH_NONE, mods[selected].valid ? "Update" : "Download again"};
    hints[n++] = (hint){GLYPH_SELECT, GLYPH_NONE, "Menu"};
    int changes = change_count(), room = 944, w = 0;
    char label[48];
    if (changes)
    {
        snprintf(label, sizeof(label), "Install %d change%s", changes, changes == 1 ? "" : "s");
        w = glyph_width(GLYPH_START) + text_width(17, label) + 26;
        room = 944 - w - 8;
    }
    int from = bar_width(hints, n) > room ? 1 : 0;
    draw_bar(hints + from, n - from);
    if (changes)
    {
        draw_round(944 - w, BAR_MIDDLE - 14, w, 28, 14, CORAL);
        draw_glyph(944 - w + 13, BAR_MIDDLE - 8, GLYPH_START, CORAL_TEXT, CORAL);
        text_draw(944 - w + 13 + glyph_width(GLYPH_START), text_centred_baseline(BAR_MIDDLE, 17), CORAL_TEXT, 17, label);
    }
}

static int menu_items(const char **items)
{
    int n = 0;
    items[n++] = "Refresh the mods";
    if (title_count > 1)
        items[n++] = "Change game version";
    return n;
}

static void draw_home(void)
{
    sync_view();
    for (int c = 0; c < CATEGORY_COUNT; c++)
    {
        int y = HOME_TOP + c * CAT_H, count = 0, on = c == chosen_category, middle = y + (CAT_H - 4) / 2;
        for (int i = 0, total = row_count(); i < total; i++)
            count += row_in(i, c);
        unsigned ink = on ? BACKGROUND : count ? TEXT : TRACK, under = on ? BAR : BACKGROUND;
        if (on)
            draw_round(CAT_X, y, CAT_W, CAT_H - 4, 10, BAR);
        draw_icon(c, CAT_X + 12, middle - 9, ink, under);
        text_fit(CAT_X + 40, text_centred_baseline(middle, 17), ink, 17, CAT_W - 82, CATEGORIES[c].name);
        char number[12];
        snprintf(number, sizeof(number), "%d", count);
        text_draw(CAT_X + CAT_W - 12 - text_width(15, number), text_centred_baseline(middle, 15), on ? PEACH : count ? MUTED : TRACK, 15, number);
    }

    int rows = list_rows();
    if (view_at < scroll)
        scroll = view_at;
    if (view_at >= scroll + rows)
        scroll = view_at - rows + 1;
    if (scroll > view_count - rows)
        scroll = view_count > rows ? view_count - rows : 0;
    for (int i = scroll; i < view_count && i < scroll + rows; i++)
        draw_item(view[i], HOME_TOP + (i - scroll) * ITEM_H, i == view_at);
    if (view_count > rows)
    {
        int track = rows * ITEM_H - 4, thumb = track * rows / view_count;
        gfx_rect(LIST_X + LIST_W + 7, HOME_TOP, 4, track, SAND);
        gfx_rect(LIST_X + LIST_W + 7, HOME_TOP + (track - thumb) * scroll / (view_count - rows), 4, thumb, MUTED);
    }
    if (!view_count)
    {
        char lines[4][DESC_LINE_LEN], text[300];
        if (online_loading)
            text[0] = 0;
        else if (chosen_category == CATEGORY_ON)
            snprintf(text, sizeof(text), "Nothing is turned on yet.");
        else if (chosen_category)
            snprintf(text, sizeof(text), "No mods here yet.");
        else
            snprintf(text, sizeof(text), "No mods yet: put each in a folder of its own in %s/", MODS_ROOT);
        int n = wrap_text(text, 18, LIST_W - 28, lines, 4);
        for (int i = 0; i < n; i++)
            text_draw(LIST_X + 14, HOME_TOP + 26 + i * 24, MUTED, 18, lines[i]);
    }
    draw_side();

    draw_strip();
    draw_home_bar();

    if (menu_open)
    {
        const char *items[4];
        int n = menu_items(items), w = 300, h = n * 44 + 16, x = (960 - w) / 2, y = (BAR_Y - h) / 2;
        draw_round(x - 3, y - 3, w + 6, h + 6, 17, BAR);
        draw_round(x, y, w, h, 14, WHITE);
        for (int i = 0; i < n; i++)
        {
            int top = y + 8 + i * 44;
            if (i == menu_at)
                draw_round(x + 8, top, w - 16, 42, 10, CORAL);
            text_draw(x + 24, text_centred_baseline(top + 21, 18), i == menu_at ? CORAL_TEXT : TEXT, 18, items[i]);
        }
        static const hint bar[] = {{GLYPH_CROSS, GLYPH_NONE, "Choose"}, {GLYPH_CIRCLE, GLYPH_NONE, "Back"}};
        draw_bar(bar, 2);
    }
}

static void draw(void)
{
    gfx_begin(BACKGROUND);
    draw_header();

    if (task_open)
    {
        draw_task();
    }
    else if (title_count == 0)
    {
        text_draw(30, 90, BAD, 20, platform.no_game ? platform.no_game : "Sound Shapes is not installed.");
        char looked[200] = "Looked for ";
        for (int i = 0; i < TITLE_COUNT; i++)
        {
            size_t used = strlen(looked);
            snprintf(looked + used, sizeof(looked) - used, "%s%s", i == 0 ? "" : i + 1 == TITLE_COUNT ? " and " : ", ", TITLES[i].id);
        }
        size_t used = strlen(looked);
        snprintf(looked + used, sizeof(looked) - used, " in %s.", platform.games_place);
        text_draw(30, 116, MUTED, 17, platform.no_game_hint ? platform.no_game_hint : looked);
        draw_bar(0, 0);
    }
    else if (choosing)
    {
        text_draw(18, 86, TEXT, 20, "Which copy of Sound Shapes?");
        for (int i = 0; i < title_count; i++)
        {
            const char *id = TITLES[installed_titles[i]].id;
            char path[128];
            installed_list_path(id, path, sizeof(path));
            int top = 100 + i * 50, base = text_centred_baseline(top + 22, 18);
            draw_choice(16, top, 928, 44, i == chooser_selected);
            text_drawf(34, base, TEXT, 18, "%s, %s", TITLES[installed_titles[i]].region, id);
            if (exists(path))
                draw_pill(926, top + 22, "Mods installed");
        }
        static const hint chooser[] = {{GLYPH_DPAD, GLYPH_STICK, "Choose"}, {GLYPH_CROSS, GLYPH_NONE, "Open"}};
        draw_bar(chooser, 2);
    }
    else if (details_open)
    {
        draw_details();
    }
    else
    {
        draw_home();
    }

    gfx_end();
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

/* Every mod the server has for this console, by name, a page at a time, listed under the mods folder's; what went wrong, said in the notes */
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
        snprintf(path, sizeof(path), SERVER_API "/mods?platform=" MODS_PLATFORM "&orderBy=name&descending=false&count=%d&from=%d",
                 SERVER_PAGE_SIZE, from);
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
    const char *host = strstr(server_url, "://") ? strstr(server_url, "://") + 3 : server_url;
    if (why[0])
    {
        free(got);
        free(online);
        online = 0;
        online_count = 0;
        find_extras();
        char message[400];
        snprintf(message, sizeof(message), "No mods from %s: %s %s tries again.", host, why, select_name());
        say_in(MUTED, message);
    }
    else
    {
        free(online);
        online = got;
        online_count = got_count;
        find_extras();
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
                snprintf(message, sizeof(message), "%s has a newer version on %s: select it and press Square to get it.", mods[first].title, host);
            else
                snprintf(message, sizeof(message), "%d of your mods have newer versions on %s, such as %s: Square on one gets it.", updates, host,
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

    /* Without knowing what is there, it would be put there again each time, and never be in the list */
    if (mods_unreadable)
    {
        finish(TASK_FAILED, "The console does not let SoundShaper list the mods folder, so nothing was downloaded.");
        return;
    }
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
            snprintf(message, sizeof(message), "Downloaded %s%s, and chose it in your mods: %s installs it.", online[index].name,
                     got > 1 ? " and what it needs" : "", start_name());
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

/* What the console says as it opens the game's data */
static void say_platform(int bad, const char *message)
{
    say_in(bad ? BAD : TEXT, message);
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
    snprintf(path, sizeof(path), "%s/%s/" LEGACY_INSTALLED_NAME, platform.repatch_root, id);
    if (exists(path))
        remove(path);
}

/* Everything SoundShaper installed for the game: its archives and mods.json, each said as it is deleted */
static void remove_installed(const char *id)
{
    char folder[128], list[128];
    snprintf(folder, sizeof(folder), "%s/%s", platform.repatch_root, id);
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

/* The start screen's archive, next to the mods' one at mods_path. The mods are fine without it, so an error is only said */
static void install_start_screen(const psarc *game, const psarc *update, const char *mods_path)
{
    char path[512], tmp[520], err[512];
    const char *slash = strrchr(mods_path, '/');
    snprintf(path, sizeof(path), "%.*s/" START_SCREEN_NAME, (int)(slash - mods_path), mods_path);
    if (exists(path) && !is_ours(path))
    {
        say_in(TEXT, "No start screen: there is a " START_SCREEN_NAME " that SoundShaper did not make");
        return;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (mods_write_start_screen(game, update, mods_path, tmp, start_screen_png, sizeof(start_screen_png), err, sizeof(err)) < 0)
    {
        char message[600];
        snprintf(message, sizeof(message), "No start screen: %s", err);
        say_in(TEXT, message);
        remove(tmp);
        remove(path); /* one from before has another Main.gm than these mods' */
        return;
    }
    remove(path);
    if (rename(tmp, path) != 0)
    {
        say_in(BAD, "The start screen could not be put in place.");
        remove(tmp);
        return;
    }
    say_in(TEXT, "Added the start screen");
}

static void install(void)
{
    const char *id = game_id();
    char repatch_folder[128];
    int stashed = 0, replaced = 0;
    snprintf(repatch_folder, sizeof(repatch_folder), "%s/%s", platform.repatch_root, id);
    game_data data;
    int opened = 0;
    char base_rel[256] = "", patch_rel[256] = "", base_file[512], patch_file[512], out[512], tmp[520], list[128], err[512];
    psarc base, patch_archive;
    int have_base = 0, have_patch = 0;
    memset(&base, 0, sizeof(base));
    memset(&patch_archive, 0, sizeof(patch_archive));
    memset(&data, 0, sizeof(data));
    installed_list_path(id, list, sizeof(list));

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

    /* The game's data, as the console has it: its own folder, and its update's */
    if (platform_game_open(id, &data, say_platform, err, sizeof(err)) < 0)
    {
        finish(TASK_FAILED, err);
        goto done;
    }
    opened = 1;
    const char *base_point = data.base[0] ? data.base : 0, *patch_point_used = data.patch[0] ? data.patch : 0;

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
     * A patched game reads up to four patch archives, patch_data001 to 004, each over the ones before, and comes with only the first:
     * the mods always go in patch_data002, with just the files they change, and SoundShaper's start screen in
     * patch_data003; the game's archives stay as they are. Else, they go into
     * the game's own archive, written whole.
     */
    const char *slash = strrchr(target_rel, '/');
    int dir_len = slash ? (int)(slash - target_rel) : 0;
    int only_changes = have_patch;
    if (!only_changes && platform.mods_archive_only)
    {
        finish(TASK_FAILED, "The game's " PATCH_NAME " could not be read.");
        goto done;
    }
    if (only_changes)
        snprintf(out, sizeof(out), "%s/%.*s%s" MODS_NAME, repatch_folder, dir_len, target_rel, dir_len ? "/" : "");
    else
        snprintf(out, sizeof(out), "%s/%s", repatch_folder, target_rel);
    if (only_changes && exists(out) && !is_ours(out))
        say_in(TEXT, "Replacing a " MODS_NAME " that SoundShaper did not make");
    snprintf(tmp, sizeof(tmp), "%s.tmp", out);
    if (make_parents(out) < 0)
    {
        char message[160];
        snprintf(message, sizeof(message), "%s could not be made.", platform.repatch_root);
        finish(TASK_FAILED, message);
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
    if (only_changes)
        install_start_screen(have_base ? &base : 0, target, out);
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
    if (opened)
        platform_game_close(&data);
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

/* How many frames up or down is held before it repeats, and between two repeats */
#define HOLD_FRAMES 24
#define REPEAT_FRAMES 5

/* The main screen's buttons */
static void home_input(unsigned pressed)
{
    idle_frames = pressed ? 0 : idle_frames + 1;
    if (pressed)
        for (int i = 0; i < LOG_LINES; i++)
            log_lines[i][0] = 0;
    if (menu_open)
    {
        const char *items[4];
        int n = menu_items(items);
        if ((pressed & BUTTON_DOWN) && menu_at + 1 < n)
            menu_at++;
        if ((pressed & BUTTON_UP) && menu_at > 0)
            menu_at--;
        if (pressed & (BUTTON_CIRCLE | BUTTON_SELECT))
            menu_open = 0;
        else if (pressed & BUTTON_CROSS)
        {
            menu_open = 0;
            if (menu_at == 0)
            {
                load_mods(1);
                load_online();
            }
            else
            {
                chooser_selected = current;
                choosing = 1;
            }
        }
        return;
    }
    sync_view();
    int step = !!(pressed & (BUTTON_R | BUTTON_RIGHT)) - !!(pressed & (BUTTON_L | BUTTON_LEFT));
    if (step)
    {
        /* The next with something in it: the first two are always there */
        for (int any = 0; !any;)
        {
            chosen_category = (chosen_category + step + CATEGORY_COUNT) % CATEGORY_COUNT;
            any = chosen_category < 2;
            for (int i = 0; i < row_count() && !any; i++)
                any = row_in(i, chosen_category);
        }
        selected = -1;
        view_at = scroll = 0;
        sync_view();
        if (selected < 0)
            selected = 0;
        return;
    }
    if ((pressed & BUTTON_DOWN) && view_at + 1 < view_count)
        selected = view[++view_at];
    if ((pressed & BUTTON_UP) && view_at > 0)
        selected = view[--view_at];
    int o = view_count ? row_online(selected) : -1, local = view_count && o < 0 && mods[selected].valid;
    int update = view_count ? row_update(selected) : -1;
    if ((pressed & BUTTON_CROSS) && o >= 0)
        download_online(o);
    else if ((pressed & BUTTON_CROSS) && local)
        toggle(selected);
    else if ((pressed & BUTTON_TRIANGLE) && o >= 0)
        open_online_details(o);
    else if ((pressed & BUTTON_TRIANGLE) && local)
        open_details(selected);
    else if ((pressed & BUTTON_SQUARE) && update >= 0)
        download_online(update);
    else if (pressed & BUTTON_SELECT)
        menu_open = 1, menu_at = 0;
    else if ((pressed & BUTTON_START) && changed())
        install();
    if (idle_frames >= REST_FRAMES)
        load_side();
}

int main(void)
{
    if (platform_init() < 0)
        return 1;
    header_logo = gfx_image_load(header_logo_png, sizeof(header_logo_png));
    char config[256];
    snprintf(config, sizeof(config), "%s/" CONFIG_NAME, MODS_ROOT);
    server_load_config(config);
    find_games();
    if (title_count == 1)
        choose_game(0);
    else if (title_count > 1)
        choosing = 1;
    if (title_count)
        load_online();
    if (title_count && mods_unreadable)
        say_in(BAD, "The console does not let SoundShaper list its mods folder, so your mods are not shown.");

    unsigned last = 0;
    int held = 0;
    while (!platform_exit_requested())
    {
        unsigned buttons = platform_buttons();
        unsigned pressed = buttons & ~last;
        /* Up and down held for a moment go on by themselves, as the list can be long */
        held = buttons == last && (buttons == BUTTON_UP || buttons == BUTTON_DOWN) ? held + 1 : 0;
        if (held >= HOLD_FRAMES && (held - HOLD_FRAMES) % REPEAT_FRAMES == 0)
            pressed = buttons;
        last = buttons;

        /* The app is left with the PS button, as there is nothing to save */
        if (task_open)
        {
            /* O goes back to the mods, once the install has ended */
            if (task_state != TASK_RUNNING && (pressed & BUTTON_CIRCLE))
                task_open = 0;
        }
        else if (title_count == 0)
        {
            /* Nothing to do */
        }
        else if (choosing)
        {
            if ((pressed & BUTTON_DOWN) && chooser_selected + 1 < title_count)
                chooser_selected++;
            if ((pressed & BUTTON_UP) && chooser_selected > 0)
                chooser_selected--;
            if (pressed & BUTTON_CROSS)
                choose_game(chooser_selected);
        }
        else if (details_open)
        {
            if (pressed & BUTTON_CIRCLE)
                close_details();
            if ((pressed & BUTTON_DOWN) && details_scroll + DETAILS_VISIBLE < details_line_count)
                details_scroll++;
            if ((pressed & BUTTON_UP) && details_scroll > 0)
                details_scroll--;
            int shots = details_info.screenshot_count;
            if (shots > 1 && (pressed & (BUTTON_R | BUTTON_RIGHT)))
            {
                details_shot = (details_shot + 1) % shots;
                details_load_shot();
            }
            if (shots > 1 && (pressed & (BUTTON_L | BUTTON_LEFT)))
            {
                details_shot = (details_shot + shots - 1) % shots;
                details_load_shot();
            }
        }
        else
        {
            home_input(pressed);
        }
        draw();
    }
    return 0;
}