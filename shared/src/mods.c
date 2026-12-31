#include "mods.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "edits.h"
#include "json.h"

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int ends_with(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcmp(s + n - m, suffix) == 0;
}

/* ---- Listing ---- */

static int compare_mods(const void *a, const void *b)
{
    return strcmp(((const mod_info *)a)->folder, ((const mod_info *)b)->folder);
}

/* What mod.json said: which of the fields it has to have it has */
enum
{
    HAS_NAME = 1, HAS_VERSION = 2, HAS_AUTHOR = 4, HAS_DESCRIPTION = 8, HAS_CATEGORY = 16, HAS_ID = 32, HAS_PLATFORMS = 64,
    HAS_ENTITIES = 128
};

static const struct
{
    const char *key, *name;
    unsigned bit;
} PLATFORMS[] = {
    {"ps3", "PS3", MOD_PLATFORM_PS3},
    {"psvita", "PS Vita", MOD_PLATFORM_PSVITA},
    {"ps4", "PS4", MOD_PLATFORM_PS4},
    {"rpcs3", "RPCS3", MOD_PLATFORM_RPCS3},
    {"openegg", "OpenEgg", MOD_PLATFORM_OPENEGG},
};
#define PLATFORM_COUNT (int)(sizeof(PLATFORMS) / sizeof(PLATFORMS[0]))

void mods_platform_names(unsigned platforms, char *out, size_t len)
{
    size_t used = 0;
    if (len) out[0] = 0;
    for (int i = 0; i < PLATFORM_COUNT && used < len; i++) {
        if (!(platforms & PLATFORMS[i].bit)) continue;
        int n = snprintf(out + used, len - used, "%s%s", used ? ", " : "", PLATFORMS[i].name);
        if (n < 0) break;
        used += (size_t)n;
    }
}

unsigned mods_platform_bit(const char *key)
{
    for (int i = 0; i < PLATFORM_COUNT; i++)
        if (strcmp(PLATFORMS[i].key, key) == 0) return PLATFORMS[i].bit;
    return 0;
}

/* Whether a path from a mod's mod.json stays in its folder: no backslashes, not from the root or a drive, and no ".." */
static int inside_folder(const char *path)
{
    if (!path[0] || strchr(path, '\\') || path[0] == '/' || strchr(path, ':')) return 0;
    for (const char *p = path; *p;) {
        size_t n = strcspn(p, "/");
        if (n == 2 && p[0] == '.' && p[1] == '.') return 0;
        p += n;
        if (*p) p++;
    }
    return 1;
}

/* A string field's value, when the value is a string; any other kind of value is skipped, and not counted as there */
static int string_field(json_cursor *c, char *out, size_t cap)
{
    if (json_peek(c) != '"') return json_skip_value(c) < 0 ? -1 : 0;
    return json_string(c, out, cap) < 0 ? -1 : 1;
}

/*
 * A list of strings, each into out (size bytes apart), at most max of them: 1 when the value is a list, 0 when it is not (skipped), -1
 * when it is not well-formed JSON. When an entry is not text, is empty or is too long, or there are too many, why says so.
 */
static int string_list(json_cursor *c, char *out, size_t size, int max, int *n, const char **why)
{
    *n = 0;
    *why = 0;
    if (json_peek(c) != '[') return json_skip_value(c) < 0 ? -1 : 0;
    c->p++;
    if (json_peek(c) == ']') { c->p++; return 1; }
    for (;;) {
        if (json_peek(c) != '"') {
            if (json_skip_value(c) < 0) return -1;
            if (!*why) *why = "has an entry that is not text";
        } else {
            char s[256];
            if (json_string(c, s, sizeof(s)) < 0) return -1;
            if (!s[0]) { if (!*why) *why = "has an empty entry"; }
            else if (strlen(s) >= size) { if (!*why) *why = "has an entry that is too long"; }
            else if (*n >= max) { if (!*why) *why = "has too many entries"; }
            else snprintf(out + (size_t)(*n)++ * size, size, "%s", s);
        }
        char next = json_peek(c);
        if (!next) return -1;
        c->p++;
        if (next == ']') return 1;
        if (next != ',') return -1;
    }
}

/*
 * A mod's object at the cursor, read into m (its name into title). Which fields it has, or -1 when it is not well-formed JSON. A field
 * that is there but wrong (a list with a bad entry, say) is said in m->error.
 */
static int parse_info(json_cursor *c, mod_info *m)
{
    int seen = 0;
    if (json_expect(c, '{') < 0) return -1;
    if (json_peek(c) == '}') { c->p++; return 0; }
    for (;;) {
        char key[32];
        int r;
        const char *why = 0;
        if (json_string(c, key, sizeof(key)) < 0 || json_expect(c, ':') < 0) return -1;
        if (strcmp(key, "name") == 0) {
            if ((r = string_field(c, m->title, sizeof(m->title))) < 0) return -1;
            if (r && m->title[0]) seen |= HAS_NAME;
        } else if (strcmp(key, "id") == 0) {
            char id[256];
            if ((r = string_field(c, id, sizeof(id))) < 0) return -1;
            if (r && strlen(id) >= sizeof(m->id)) why = "is too long";
            else if (r && id[0]) { memcpy(m->id, id, strlen(id) + 1); seen |= HAS_ID; }
        } else if (strcmp(key, "author") == 0) {
            if ((r = string_field(c, m->author, sizeof(m->author))) < 0) return -1;
            if (r) seen |= HAS_AUTHOR;
        } else if (strcmp(key, "description") == 0) {
            if ((r = string_field(c, m->description, sizeof(m->description))) < 0) return -1;
            if (r) seen |= HAS_DESCRIPTION;
        } else if (strcmp(key, "category") == 0) {
            /* Any text, but there has to be some */
            if ((r = string_field(c, m->category, sizeof(m->category))) < 0) return -1;
            if (r && m->category[0]) seen |= HAS_CATEGORY;
        } else if (strcmp(key, "version") == 0) {
            if (json_peek(c) == '-' || (json_peek(c) >= '0' && json_peek(c) <= '9')) {
                if (json_number(c, m->version, sizeof(m->version)) < 0) return -1;
                seen |= HAS_VERSION;
            } else if (json_skip_value(c) < 0) {
                return -1;
            }
        } else if (strcmp(key, "platforms") == 0) {
            /* Keys of PLATFORMS, at least one */
            char names[8][16];
            int n;
            if ((r = string_list(c, &names[0][0], sizeof(names[0]), 8, &n, &why)) < 0) return -1;
            m->platforms = 0;
            for (int i = 0; r && !why && i < n; i++) {
                int k = 0;
                while (k < PLATFORM_COUNT && strcmp(names[i], PLATFORMS[k].key) != 0) k++;
                if (k == PLATFORM_COUNT) why = "has a platform it does not know";
                else m->platforms |= PLATFORMS[k].bit;
            }
            if (r && !why && !m->platforms) why = "is empty";
            if (r && !why) seen |= HAS_PLATFORMS;
        } else if (strcmp(key, "entities") == 0) {
            if ((r = string_list(c, &m->entities[0][0], sizeof(m->entities[0]), MOD_MAX_ENTITIES, &m->entity_count, &why)) < 0) return -1;
            if (r && !why) seen |= HAS_ENTITIES;
        } else if (strcmp(key, "changelog") == 0) {
            /* Not needed: text, or null */
            if (json_peek(c) == 'n') {
                if (json_skip_value(c) < 0) return -1;
            } else {
                if ((r = string_field(c, m->changelog, sizeof(m->changelog))) < 0) return -1;
                if (!r) why = "is not text";
            }
        } else if (strcmp(key, "repositoryUrl") == 0) {
            /* Not needed: an http or https URL, or null, as the server takes it (trimmed; empty is none) */
            if (json_peek(c) == 'n') {
                if (json_skip_value(c) < 0) return -1;
            } else {
                char url[MOD_URL_LEN * 2];
                if ((r = string_field(c, url, sizeof(url))) < 0) return -1;
                if (!r) why = "is not text";
                else {
                    const char *start = url;
                    size_t n = strlen(url);
                    while (*start == ' ' || *start == '\t' || *start == '\n' || *start == '\r') { start++; n--; }
                    while (n && (start[n - 1] == ' ' || start[n - 1] == '\t' || start[n - 1] == '\n' || start[n - 1] == '\r')) n--;
                    size_t scheme = strncasecmp(start, "https://", 8) == 0 ? 8 : strncasecmp(start, "http://", 7) == 0 ? 7 : 0;
                    if (n >= sizeof(m->repository_url)) why = "is longer than 511 bytes";
                    else if (n && (!scheme || n <= scheme)) why = "has to be an http or https URL";
                    else snprintf(m->repository_url, sizeof(m->repository_url), "%.*s", (int)n, start);
                }
            }
        } else if (strcmp(key, "screenshots") == 0) {
            /* Not needed: a list of paths in the mod's folder, or null */
            if (json_peek(c) == 'n') {
                if (json_skip_value(c) < 0) return -1;
            } else {
                if ((r = string_list(c, &m->screenshots[0][0], sizeof(m->screenshots[0]), MOD_MAX_SCREENSHOTS, &m->screenshot_count,
                                     &why)) < 0)
                    return -1;
                if (!r) why = "is not a list";
                for (int i = 0; !why && i < m->screenshot_count; i++) {
                    char *p = m->screenshots[i];
                    if (strncmp(p, "./", 2) == 0) memmove(p, p + 2, strlen(p + 2) + 1);
                    if (!inside_folder(p)) why = "has a path that is not in the mod's folder";
                }
            }
        } else if (strcmp(key, "exclude") == 0) {
            /* Not needed: a list of files and folders in the mod's folder that are not installed, or null */
            if (json_peek(c) == 'n') {
                if (json_skip_value(c) < 0) return -1;
            } else {
                if ((r = string_list(c, &m->excludes[0][0], sizeof(m->excludes[0]), MOD_MAX_EXCLUDES, &m->exclude_count, &why)) < 0)
                    return -1;
                if (!r) why = "is not a list";
                for (int i = 0; !why && i < m->exclude_count; i++) {
                    char *p = m->excludes[i];
                    while (strncmp(p, "./", 2) == 0) memmove(p, p + 2, strlen(p + 2) + 1);
                    size_t n = strlen(p);
                    while (n && p[n - 1] == '/') p[--n] = 0;
                    if (!inside_folder(p)) why = "has a path that is not in the mod's folder";
                }
            }
        } else if (strcmp(key, "dependencies") == 0) {
            /* Not needed; when it is there, it has to be a list */
            if ((r = string_list(c, &m->dependencies[0][0], sizeof(m->dependencies[0]), MOD_MAX_DEPENDENCIES, &m->dependency_count,
                                 &why)) < 0)
                return -1;
            if (!r) why = "is not a list";
        } else if (json_skip_value(c) < 0) {
            return -1;
        }
        if (why && !m->error[0]) snprintf(m->error, sizeof(m->error), MODS_INFO_NAME ": \"%s\" %s", key, why);
        char next = json_peek(c);
        if (!next) return -1;
        c->p++;
        if (next == '}') return seen;
        if (next != ',') return -1;
    }
}

/* Reads a mod's mod.json: m->valid and what it says, or m->error saying what is wrong */
static void read_info(const char *path, mod_info *m)
{
    buf text = { 0 };
    m->valid = 0;
    if (read_file(path, &text) < 0) {
        snprintf(m->error, sizeof(m->error), MODS_INFO_NAME " is missing");
        buf_free(&text);
        return;
    }
    mod_info info;
    memset(&info, 0, sizeof(info));
    json_cursor c;
    json_init(&c, text.data, text.len);
    int seen = parse_info(&c, &info);
    if (seen >= 0 && json_peek(&c) != 0) seen = -1; /* something after the object */
    buf_free(&text);

    static const struct
    {
        int bit;
        const char *what;
    } NEEDED[] = {
        {HAS_NAME, "\"name\""},
        {HAS_ID, "\"id\""},
        {HAS_VERSION, "\"version\" number"},
        {HAS_AUTHOR, "\"author\""},
        {HAS_DESCRIPTION, "\"description\""},
        {HAS_CATEGORY, "\"category\""},
        {HAS_PLATFORMS, "\"platforms\" list"},
        {HAS_ENTITIES, "\"entities\" list"},
    };
    if (seen < 0) {
        snprintf(m->error, sizeof(m->error), MODS_INFO_NAME " is not valid JSON");
        return;
    }
    /* Its name and id, even when it cannot be installed, so that mods that need it can say which they need */
    if (seen & HAS_NAME) snprintf(m->title, sizeof(m->title), "%s", info.title);
    if (seen & HAS_ID) snprintf(m->id, sizeof(m->id), "%s", info.id);
    if (info.error[0]) {
        snprintf(m->error, sizeof(m->error), "%s", info.error);
        return;
    }
    for (size_t i = 0; i < sizeof(NEEDED) / sizeof(NEEDED[0]); i++) {
        if (!(seen & NEEDED[i].bit)) {
            snprintf(m->error, sizeof(m->error), MODS_INFO_NAME " has no %s", NEEDED[i].what);
            return;
        }
    }
    for (int i = 0; i < info.dependency_count; i++) {
        if (strcmp(info.dependencies[i], info.id) == 0) {
            snprintf(m->error, sizeof(m->error), MODS_INFO_NAME ": it lists itself in \"dependencies\"");
            return;
        }
    }
    if (!(info.platforms & MODS_THIS_PLATFORM)) {
        char names[64], here[16];
        mods_platform_names(info.platforms, names, sizeof(names));
        mods_platform_names(MODS_THIS_PLATFORM, here, sizeof(here));
        snprintf(m->error, sizeof(m->error), "not made for %s, only %s", here, names);
        return;
    }
    /* All of it, but the folder, and the state, which are not mod.json's */
    snprintf(info.folder, sizeof(info.folder), "%s", m->folder);
    *m = info;
    m->valid = 1;
}

int mods_find(const mod_info *mods, int count, const char *id)
{
    for (int i = 0; i < count; i++)
        if (mods[i].valid && strcmp(mods[i].id, id) == 0) return i;
    return -1;
}

/* Depth: how far down the mods needed it is, so that it ends even if mods did need each other (mods_list makes sure they do not) */
static void set_enabled(mod_info *mods, int count, int index, int enabled, int depth)
{
    mod_info *m = &mods[index];
    if ((enabled && !m->valid) || depth > count) return;
    if (enabled) {
        /* The mods it needs, even when it was chosen already: a list of what was installed may have left them out */
        m->enabled = 1;
        for (int d = 0; d < m->dependency_count; d++) {
            int k = mods_find(mods, count, m->dependencies[d]);
            if (k >= 0) set_enabled(mods, count, k, 1, depth + 1);
        }
        return;
    }
    if (!m->enabled) return;
    m->enabled = 0;
    for (int i = 0; i < count; i++) {
        if (!mods[i].enabled) continue;
        for (int d = 0; d < mods[i].dependency_count; d++)
            if (strcmp(mods[i].dependencies[d], m->id) == 0) { set_enabled(mods, count, i, 0, depth + 1); break; }
    }
}

void mods_set_enabled(mod_info *mods, int count, int index, int enabled)
{
    set_enabled(mods, count, index, enabled, 0);
}

int mods_needed_by(const mod_info *mods, int count, int index)
{
    for (int i = 0; i < count; i++) {
        if (i == index || !mods[i].enabled) continue;
        for (int d = 0; d < mods[i].dependency_count; d++)
            if (strcmp(mods[i].dependencies[d], mods[index].id) == 0) return i;
    }
    return -1;
}

/* Whether the mods from needs, one way or another, include the one with that id; seen: the mods already looked at */
static int needs(const mod_info *mods, int count, int from, const char *id, char *seen)
{
    for (int d = 0; d < mods[from].dependency_count; d++) {
        if (strcmp(mods[from].dependencies[d], id) == 0) return 1;
        int k = mods_find(mods, count, mods[from].dependencies[d]);
        if (k < 0 || seen[k]) continue;
        seen[k] = 1;
        if (needs(mods, count, k, id, seen)) return 1;
    }
    return 0;
}

/*
 * Mods that cannot be installed because of the mods they need: ones that need themselves, through other mods, and ones that need a
 * mod that is not there or cannot be installed (and so on, up)
 */
static void check_dependencies(mod_info *mods, int count)
{
    char *seen = calloc(count > 0 ? (size_t)count : 1, 1), *circle = calloc(count > 0 ? (size_t)count : 1, 1);
    for (int i = 0; seen && circle && i < count; i++) {
        if (!mods[i].valid) continue;
        memset(seen, 0, (size_t)count);
        circle[i] = (char)needs(mods, count, i, mods[i].id, seen);
    }
    for (int i = 0; circle && i < count; i++) {
        if (!circle[i]) continue;
        mods[i].valid = 0;
        snprintf(mods[i].error, sizeof(mods[i].error), "it needs itself, through the mods it needs");
    }
    free(seen);
    free(circle);

    for (int changed = 1; changed;) {
        changed = 0;
        for (int i = 0; i < count; i++) {
            if (!mods[i].valid) continue;
            for (int d = 0; d < mods[i].dependency_count; d++) {
                const char *id = mods[i].dependencies[d];
                if (mods_find(mods, count, id) >= 0) continue;
                int j = 0;
                while (j < count && strcmp(mods[j].id, id) != 0) j++;
                if (j < count) snprintf(mods[i].error, sizeof(mods[i].error), "needs %s, which cannot be installed", mods[j].title);
                else snprintf(mods[i].error, sizeof(mods[i].error), "needs \"%s\", which is not here", id);
                mods[i].valid = 0;
                changed = 1;
                break;
            }
        }
    }
}

int mods_list(const char *root, mod_info **mods, int *count)
{
    *mods = 0;
    *count = 0;
    dir_entry *entries;
    int entry_count;
    if (list_dir(root, &entries, &entry_count) < 0) return -1;

    char path[1024];
    for (int e = 0; e < entry_count; e++) {
        const char *name = entries[e].name;
        if (name[0] == '.' || !entries[e].is_dir) continue;
        mod_info *grown = realloc(*mods, (*count + 1) * sizeof(mod_info));
        if (!grown) break;
        *mods = grown;
        mod_info *m = &(*mods)[(*count)++];
        memset(m, 0, sizeof(*m));
        snprintf(m->folder, sizeof(m->folder), "%s", name);
        snprintf(m->title, sizeof(m->title), "%s", name);

        snprintf(path, sizeof(path), "%s/%s/" MODS_INFO_NAME, root, name);
        read_info(path, m);
    }
    free(entries);
    qsort(*mods, *count, sizeof(mod_info), compare_mods);

    /* An id is a mod's own: mods that share one cannot be told apart, so neither can be installed */
    int n = *count;
    mod_info *list = *mods;
    char *shared = calloc(n > 0 ? (size_t)n : 1, 1);
    for (int i = 0; shared && i < n; i++)
        for (int j = 0; j < n; j++)
            if (i != j && list[i].valid && list[j].valid && strcmp(list[i].id, list[j].id) == 0) {
                snprintf(list[i].error, sizeof(list[i].error), "its id \"%s\" is also %s's", list[i].id, list[j].folder);
                shared[i] = 1;
                break;
            }
    for (int i = 0; shared && i < n; i++)
        if (shared[i]) list[i].valid = 0;
    free(shared);
    check_dependencies(list, n);
    return 0;
}

/* Whether version a is higher than b, both numbers as mod.json writes them */
static int version_newer(const char *a, const char *b)
{
    if (!a[0] || !b[0]) return 0;
    return strtod(a, 0) > strtod(b, 0);
}

int mods_read_installed(const char *path, mod_info *mods, int count, char *missing, size_t missing_len)
{
    for (int i = 0; i < count; i++) {
        mods[i].installed = mods[i].enabled = mods[i].update = 0;
        mods[i].installed_version[0] = 0;
    }
    if (missing_len) missing[0] = 0;
    buf text = { 0 };
    if (read_file(path, &text) < 0) return 0;

    int not_found = 0;
    json_cursor c;
    json_init(&c, text.data, text.len);
    if (json_expect(&c, '{') == 0 && json_peek(&c) != '}') {
        for (;;) {
            char key[32];
            if (json_string(&c, key, sizeof(key)) < 0 || json_expect(&c, ':') < 0) break;
            if (strcmp(key, "mods") == 0 && json_peek(&c) == '[') {
                c.p++;
                while (json_peek(&c) == '{') {
                    mod_info info;
                    memset(&info, 0, sizeof(info));
                    int seen = parse_info(&c, &info);
                    if (seen < 0) break;
                    /* By id; a list from before mods had ids names them */
                    if (seen & (HAS_ID | HAS_NAME)) {
                        int found = 0;
                        for (int i = 0; i < count; i++) {
                            if (!mods[i].valid) continue;
                            if ((seen & HAS_ID) ? strcmp(mods[i].id, info.id) != 0 : strcmp(mods[i].title, info.title) != 0) continue;
                            mods[i].installed = mods[i].enabled = found = 1;
                            if (seen & HAS_VERSION) {
                                snprintf(mods[i].installed_version, sizeof(mods[i].installed_version), "%s", info.version);
                                mods[i].update = version_newer(mods[i].version, info.version);
                            }
                        }
                        if (!(seen & HAS_NAME)) snprintf(info.title, sizeof(info.title), "%s", info.id);
                        if (!found) {
                            size_t used = strlen(missing);
                            if (used + strlen(info.title) + 2 < missing_len)
                                snprintf(missing + used, missing_len - used, "%s%s", used ? "\n" : "", info.title);
                            not_found++;
                        }
                    }
                    if (json_peek(&c) != ',') break;
                    c.p++;
                }
                break;
            }
            if (json_skip_value(&c) < 0 || json_peek(&c) != ',') break;
            c.p++;
        }
    }
    buf_free(&text);
    return not_found;
}

/* A string as JSON writes it, in quotes */
static int append_json_string(buf *b, const char *s)
{
    if (buf_append(b, "\"", 1) < 0) return -1;
    for (; *s; s++) {
        char piece[8];
        switch (*s) {
        case '"': snprintf(piece, sizeof(piece), "\\\""); break;
        case '\\': snprintf(piece, sizeof(piece), "\\\\"); break;
        case '\n': snprintf(piece, sizeof(piece), "\\n"); break;
        case '\r': snprintf(piece, sizeof(piece), "\\r"); break;
        case '\t': snprintf(piece, sizeof(piece), "\\t"); break;
        default:
            if ((unsigned char)*s < 0x20) snprintf(piece, sizeof(piece), "\\u%04x", (unsigned)(unsigned char)*s);
            else { piece[0] = *s; piece[1] = 0; }
        }
        if (buf_append(b, piece, strlen(piece)) < 0) return -1;
    }
    return buf_append(b, "\"", 1);
}

static int append_text(buf *b, const char *s)
{
    return buf_append(b, s, strlen(s));
}

/* A list of strings, as JSON writes it */
static int append_json_list(buf *b, const char *items, size_t size, int n)
{
    if (buf_append(b, "[", 1) < 0) return -1;
    for (int i = 0; i < n; i++)
        if ((i && buf_append(b, ", ", 2) < 0) || append_json_string(b, items + (size_t)i * size) < 0) return -1;
    return buf_append(b, "]", 1);
}

int mods_make_json(const mod_info *mods, int count, buf *out)
{
    int first = 1;
    if (buf_set(out, "", 0) < 0 || append_text(out, "{\n  \"generated_by\": ") < 0 || append_json_string(out, MODS_GENERATOR) < 0 ||
        append_text(out, ",\n  \"platform\": ") < 0 || append_json_string(out, MODS_PLATFORM) < 0 ||
        append_text(out, ",\n  \"mods\": [") < 0)
        return -1;
    /* In the order they were applied */
    for (int place = 1; place <= count; place++) {
        int i = 0;
        while (i < count && mods[i].applied != place) i++;
        if (i == count) break;
        const mod_info *m = &mods[i];
        int n = 0;
        if (append_text(out, first ? "\n    { \"name\": " : ",\n    { \"name\": ") < 0 || append_json_string(out, m->title) < 0 ||
            append_text(out, ", \"id\": ") < 0 || append_json_string(out, m->id) < 0 ||
            append_text(out, ", \"version\": ") < 0 || append_text(out, m->version) < 0 ||
            append_text(out, ", \"author\": ") < 0 || append_json_string(out, m->author) < 0 ||
            append_text(out, ", \"description\": ") < 0 || append_json_string(out, m->description) < 0 ||
            append_text(out, ", \"category\": ") < 0 || append_json_string(out, m->category) < 0 ||
            append_text(out, ", \"platforms\": [") < 0)
            return -1;
        for (int k = 0; k < PLATFORM_COUNT; k++) {
            if (!(m->platforms & PLATFORMS[k].bit)) continue;
            if ((n++ && append_text(out, ", ") < 0) || append_json_string(out, PLATFORMS[k].key) < 0) return -1;
        }
        if (append_text(out, "], \"entities\": ") < 0 || append_json_list(out, &m->entities[0][0], sizeof(m->entities[0]), m->entity_count) < 0 ||
            append_text(out, ", \"dependencies\": ") < 0 ||
            append_json_list(out, &m->dependencies[0][0], sizeof(m->dependencies[0]), m->dependency_count) < 0)
            return -1;
        if (m->repository_url[0] &&
            (append_text(out, ", \"repositoryUrl\": ") < 0 || append_json_string(out, m->repository_url) < 0))
            return -1;
        if (append_text(out, " }") < 0)
            return -1;
        first = 0;
    }
    return append_text(out, first ? "]\n}\n" : "\n  ]\n}\n");
}

int mods_write_installed(const char *path, const mod_info *mods, int count)
{
    buf json = { 0 };
    if (mods_make_json(mods, count, &json) < 0) { buf_free(&json); return -1; }
    FILE *f = fopen(path, "wb");
    if (!f) { buf_free(&json); return -1; }
    int ok = fwrite(json.data, 1, json.len, f) == json.len;
    buf_free(&json);
    return fclose(f) == 0 && ok ? 0 : -1;
}

/* ---- The files a mod has ---- */

typedef struct {
    char **paths; /* relative to the mod's folder, with '/' */
    int count;
} file_list;

static void files_free(file_list *l)
{
    for (int i = 0; i < l->count; i++) free(l->paths[i]);
    free(l->paths);
    l->paths = 0;
    l->count = 0;
}

static int walk(const char *folder, const char *relative, file_list *l)
{
    char path[1024];
    snprintf(path, sizeof(path), relative[0] ? "%s/%s" : "%s%s", folder, relative);
    dir_entry *entries;
    int entry_count;
    if (list_dir(path, &entries, &entry_count) < 0) return -1;
    int result = 0;
    for (int e = 0; e < entry_count && result == 0; e++) {
        char child[1024];
        snprintf(child, sizeof(child), relative[0] ? "%s/%s" : "%s%s", relative, entries[e].name);
        if (entries[e].is_dir) {
            result = walk(folder, child, l);
            continue;
        }
        char **grown = realloc(l->paths, (l->count + 1) * sizeof(char *));
        char *copy = malloc(strlen(child) + 1);
        if (!grown || !copy) { free(copy); if (grown) l->paths = grown; result = -1; break; }
        strcpy(copy, child);
        l->paths = grown;
        l->paths[l->count++] = copy;
    }
    free(entries);
    return result;
}

/* ---- What the archive is to have instead ---- */

typedef struct {
    char *key;        /* normalized */
    char *name;       /* as the mod writes it, for a file the archives do not have */
    buf data;
    char *from_file;  /* a whole file of a mod, read only when it is needed */
} item;

typedef struct {
    item *items;
    int count;
} overlay;

static void item_free(item *it)
{
    free(it->key);
    free(it->name);
    free(it->from_file);
    buf_free(&it->data);
}

static void overlay_free(overlay *o)
{
    for (int i = 0; i < o->count; i++) item_free(&o->items[i]);
    free(o->items);
    o->items = 0;
    o->count = 0;
}

static char *copy_string(const char *s)
{
    if (!s) return 0;
    char *d = malloc(strlen(s) + 1);
    if (d) strcpy(d, s);
    return d;
}

static int overlay_copy(overlay *to, const overlay *from)
{
    to->items = calloc(from->count ? from->count : 1, sizeof(item));
    to->count = 0;
    if (!to->items) return -1;
    for (int i = 0; i < from->count; i++) {
        item *t = &to->items[to->count++];
        const item *f = &from->items[i];
        t->key = copy_string(f->key);
        t->name = copy_string(f->name);
        t->from_file = copy_string(f->from_file);
        if (!t->key || !t->name || (f->from_file && !t->from_file)) return -1;
        if (f->data.data && buf_copy(&t->data, &f->data) < 0) return -1;
    }
    return 0;
}

static item *overlay_get(overlay *o, const char *key)
{
    for (int i = 0; i < o->count; i++)
        if (strcmp(o->items[i].key, key) == 0) return &o->items[i];
    return 0;
}

static item *overlay_put(overlay *o, const char *key, const char *name)
{
    item *it = overlay_get(o, key);
    if (it) {
        free(it->from_file);
        it->from_file = 0;
        buf_free(&it->data);
        return it;
    }
    item *grown = realloc(o->items, (o->count + 1) * sizeof(item));
    if (!grown) return 0;
    o->items = grown;
    it = &o->items[o->count];
    memset(it, 0, sizeof(*it));
    it->key = copy_string(key);
    it->name = copy_string(name);
    if (!it->key || !it->name) { item_free(it); return 0; }
    o->count++;
    return it;
}

/* What the file at that path is now: as the mods so far left it, or as the patch has it, or as the base has it */
static int current(overlay *o, const char *key, const char *relative, const psarc *base, const psarc *patch, buf *out,
                   char *err, size_t err_len)
{
    item *it = overlay_get(o, key);
    if (it) {
        if (it->from_file) {
            if (read_file(it->from_file, out) < 0) { snprintf(err, err_len, "could not read %s", it->from_file); return -1; }
            return 0;
        }
        return buf_copy(out, &it->data);
    }
    int index = psarc_find(patch, key);
    if (index >= 0) return psarc_read(patch, (uint32_t)index, out, err, err_len);
    if (base && (index = psarc_find(base, key)) >= 0) return psarc_read(base, (uint32_t)index, out, err, err_len);
    snprintf(err, err_len, "the game has no %s to edit", relative);
    return -1;
}

/* One mod into the overlay: 0, or -1 with why not, when the overlay is to be as it was */
/* Whether a file in a mod's folder is one of its screenshots: about the mod, not a game file */
static int is_screenshot(const mod_info *m, const char *relative)
{
    for (int i = 0; i < m->screenshot_count; i++)
        if (strcmp(m->screenshots[i], relative) == 0) return 1;
    return 0;
}

/* Whether a file in a mod's folder is one the mod's "exclude" names, itself or by a folder it is in */
static int is_excluded(const mod_info *m, const char *relative)
{
    for (int i = 0; i < m->exclude_count; i++) {
        size_t n = strlen(m->excludes[i]);
        if (strncmp(relative, m->excludes[i], n) == 0 && (relative[n] == 0 || relative[n] == '/')) return 1;
    }
    return 0;
}

static int apply_mod(const mod_info *m, const char *folder, overlay *o, const psarc *base, const psarc *patch, int *files, char *err,
                     size_t err_len)
{
    file_list l = { 0 };
    buf file = { 0 }, source = { 0 };
    edit_list edits = { 0 };
    int result = -1;
    *files = 0;
    if (walk(folder, "", &l) < 0) { snprintf(err, err_len, "could not read its folder"); goto done; }
    qsort(l.paths, l.count, sizeof(char *), compare_names);

    /* Whole files first, then edits, so that a mod can edit what it adds */
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < l.count; i++) {
            const char *relative = l.paths[i];
            int is_edit = ends_with(relative, ".edit");
            /* mod.json, a README at the top, its screenshots, and what it excludes are about the mod: not game files */
            if (is_edit != pass || strcmp(relative, MODS_INFO_NAME) == 0 || strcasecmp(relative, MODS_README_NAME) == 0 ||
                is_screenshot(m, relative) || is_excluded(m, relative))
                continue;

            char target[1024], key[1024], full[1024];
            snprintf(target, sizeof(target), "%.*s", (int)(strlen(relative) - (is_edit ? 5 : 0)), relative);
            snprintf(key, sizeof(key), "%s", target);
            normalize_path(key);
            snprintf(full, sizeof(full), "%s/%s", folder, relative);

            if (!is_edit) {
                item *it = overlay_put(o, key, target);
                if (!it || !(it->from_file = copy_string(full))) { snprintf(err, err_len, "out of memory"); goto done; }
            } else {
                char why[256];
                if (current(o, key, target, base, patch, &file, why, sizeof(why)) < 0) {
                    snprintf(err, err_len, "%s: %s", relative, why);
                    goto done;
                }
                if (read_file(full, &source) < 0) { snprintf(err, err_len, "%s: could not be read", relative); goto done; }
                if (edits_parse(source.data, source.len, &edits, why, sizeof(why)) < 0 || edits_apply(&file, &edits, why, sizeof(why)) < 0) {
                    snprintf(err, err_len, "%s: %s", relative, why);
                    goto done;
                }
                edits_free(&edits);
                item *it = overlay_put(o, key, target);
                if (!it || buf_copy(&it->data, &file) < 0) { snprintf(err, err_len, "out of memory"); goto done; }
            }
            (*files)++;
        }
    }
    if (*files == 0) {
        snprintf(err, err_len, "it has no game files, only %s", l.count ? MODS_INFO_NAME " (and maybe " MODS_README_NAME ")" : "an empty folder");
        goto done;
    }
    result = 0;
done:
    files_free(&l);
    buf_free(&file);
    buf_free(&source);
    edits_free(&edits);
    return result;
}

int mods_build(const char *root, mod_info *mods, int count, const psarc *base, const psarc *patch, const char *out_path,
               int only_changes, mods_result *result, log_fn log, void *log_ctx, char *err, size_t err_len)
{
    overlay o = { 0 }, saved = { 0 };
    psarc_change *changes = 0;
    buf marker = { 0 };
    char *tried = 0;
    int status = -1;
    memset(result, 0, sizeof(*result));
    for (int m = 0; m < count; m++) mods[m].applied = 0;

    if (psarc_find(patch, MODS_MARKER) >= 0) {
        snprintf(err, err_len, "the game's own archive could not be read: rePatch still shows SoundShaper's in its place");
        return -1;
    }
    buf_set(&marker, "Made by SoundShaper, from these mods:\n", 38);

    /* Tried: applied, or skipped. Each pass applies the mods whose needed mods are applied, in the order of their folders. */
    tried = calloc(count > 0 ? (size_t)count : 1, 1);
    if (!tried) { snprintf(err, err_len, "out of memory"); goto done; }
    for (int m = 0; m < count; m++) {
        if (!mods[m].enabled || mods[m].valid) continue;
        tried[m] = 1;
        result->failed++;
        logf_(log, log_ctx, "Skipped %s: %s", mods[m].title, mods[m].error);
    }
    for (int progress = 1; progress;) {
        progress = 0;
        for (int m = 0; m < count; m++) {
            if (!mods[m].enabled || tried[m]) continue;
            char why[512];
            int waiting = 0;
            why[0] = 0;
            for (int d = 0; d < mods[m].dependency_count && !why[0]; d++) {
                const char *id = mods[m].dependencies[d];
                int k = mods_find(mods, count, id);
                if (k < 0) snprintf(why, sizeof(why), "it needs \"%s\", which is not in the mods folder", id);
                else if (!mods[k].enabled) snprintf(why, sizeof(why), "it needs %s, which is not chosen", mods[k].title);
                else if (tried[k] && !mods[k].applied) snprintf(why, sizeof(why), "it needs %s, which could not be applied", mods[k].title);
                else if (!tried[k]) waiting = 1;
            }
            if (!why[0] && waiting) continue;
            tried[m] = 1;
            progress = 1;
            char folder[1024];
            int files;
            snprintf(folder, sizeof(folder), "%s/%s", root, mods[m].folder);
            if (!why[0]) {
                if (overlay_copy(&saved, &o) < 0) { snprintf(err, err_len, "out of memory"); goto done; }
                if (apply_mod(&mods[m], folder, &o, base, patch, &files, why, sizeof(why)) < 0) {
                    overlay_free(&o);
                    o = saved;
                    saved = (overlay){ 0 };
                }
                overlay_free(&saved);
            }
            if (why[0]) {
                result->failed++;
                logf_(log, log_ctx, "Skipped %s: %s", mods[m].title, why);
                continue;
            }
            mods[m].applied = ++result->applied;
            logf_(log, log_ctx, "Applied %s (%d file%s)", mods[m].title, files, files == 1 ? "" : "s");
            buf_append(&marker, mods[m].folder, strlen(mods[m].folder));
            buf_append(&marker, "\n", 1);
        }
    }
    /* What is left needs itself, through the mods it needs */
    for (int m = 0; m < count; m++) {
        if (!mods[m].enabled || tried[m]) continue;
        result->failed++;
        logf_(log, log_ctx, "Skipped %s: the mods it needs need it in turn", mods[m].title);
    }

    if (o.count == 0) {
        status = 0;
        goto done;
    }

    /* The list of what was applied, for the game's own mod list to read */
    {
        buf list = { 0 };
        item *it = 0;
        if (mods_make_json(mods, count, &list) < 0 || !(it = overlay_put(&o, MODS_LIST_NAME, MODS_LIST_NAME)) ||
            buf_copy(&it->data, &list) < 0) {
            buf_free(&list);
            snprintf(err, err_len, "out of memory");
            goto done;
        }
        buf_free(&list);
    }

    changes = calloc(o.count + 1, sizeof(psarc_change));
    if (!changes) { snprintf(err, err_len, "out of memory"); goto done; }
    for (int i = 0; i < o.count; i++) {
        item *it = &o.items[i];
        if (it->from_file) {
            if (read_file(it->from_file, &it->data) < 0) { snprintf(err, err_len, "could not read %s", it->from_file); goto done; }
        }
        if (!it->data.data) buf_set(&it->data, "", 0);
        /* Named exactly as the game's archives name it, as the game looks files up by name */
        int index = psarc_find(patch, it->key);
        const char *name = it->name;
        int in_base = base ? psarc_find(base, it->key) : -1;
        if (index >= 0) name = patch->names[index];
        else if (in_base >= 0) name = base->names[in_base];
        changes[i] = (psarc_change){ index, name, it->data.data, it->data.len };
    }
    changes[o.count] = (psarc_change){ -1, MODS_MARKER, marker.data, marker.len };
    result->files = o.count;

    logf_(log, log_ctx, "Writing the archive (%d file%s changed)...", o.count, o.count == 1 ? "" : "s");
    if (only_changes ? psarc_create(patch, out_path, changes, o.count + 1, log, log_ctx, err, err_len) < 0
                     : psarc_write(patch, out_path, changes, o.count + 1, log, log_ctx, err, err_len) < 0) goto done;
    status = 0;
done:
    overlay_free(&o);
    overlay_free(&saved);
    free(changes);
    free(tried);
    buf_free(&marker);
    return status;
}

/*
 * The game's program draws its first screens, then starts Main.gm, which has a list of such screens too, but leaves it empty and goes to
 * the menu. This puts ours in that list. It is third, as the list draws the first one with a warning's texts, and says "No Process" until
 * then. The game draws the others at the size of their picture: ours fills the screen, whatever the resolution.
 */
static const char START_SCREEN_EDIT[] =
    "@@ find any-indent\n"
    "this.stateIndex = 7;\n"
    "this.states = {};\n"
    "@@ replace\n"
    "this.stateIndex = 1;\n"
    "this.states = {\n"
    "    {},\n"
    "    {},\n"
    "    {\n"
    "        texture = \"Platformer/images/loadingScreens/" MODS_START_SCREEN_FILE "\",\n"
    "        countDown = 3000.0f,\n"
    "        colour = COLOUR(0.859, 0.816, 0.8),\n"
    "        fillsScreen = true\n"
    "    }\n"
    "};\n"
    "@@ end\n"
    "@@ find any-indent\n"
    "if (this.stateIndex == 0) {\n"
    "    drawList.pushMatrix();\n"
    "@@ replace\n"
    "if (?this.states[this.stateIndex].fillsScreen) {\n"
    "    drawList.drawTextureByHandle(-ar/2,-0.5, ar/2,-0.5, ar/2,0.5, -ar/2,0.5, this.texture);\n"
    "} else if (this.stateIndex == 0) {\n"
    "    drawList.pushMatrix();\n"
    "@@ end\n";

/* Main.gm as the mods at mods_path left it, or else as the game has it, with the start screen */
static int start_screen_script(const psarc *base, const psarc *patch, const char *mods_path, buf *out, char *err, size_t err_len)
{
    psarc mods;
    edit_list edits = { 0 };
    char why[256];
    int index, result;
    if (psarc_open(&mods, mods_path, err, err_len) < 0) return -1;
    if ((index = psarc_find(&mods, "Main.gm")) >= 0) result = psarc_read(&mods, (uint32_t)index, out, err, err_len);
    else if ((index = psarc_find(patch, "Main.gm")) >= 0) result = psarc_read(patch, (uint32_t)index, out, err, err_len);
    else if (base && (index = psarc_find(base, "Main.gm")) >= 0) result = psarc_read(base, (uint32_t)index, out, err, err_len);
    else { snprintf(err, err_len, "the game has no Main.gm"); result = -1; }
    psarc_close(&mods);
    if (result < 0) return -1;
    if (edits_parse(START_SCREEN_EDIT, sizeof(START_SCREEN_EDIT) - 1, &edits, why, sizeof(why)) < 0 ||
        edits_apply(out, &edits, why, sizeof(why)) < 0) {
        snprintf(err, err_len, "Main.gm: %s", why);
        result = -1;
    }
    edits_free(&edits);
    return result;
}

int mods_write_start_screen(const psarc *base, const psarc *patch, const char *mods_path, const char *out_path, const void *png, size_t len,
                            char *err, size_t err_len)
{
    static const char MARKER[] = "Made by SoundShaper: its screen when the game starts\n";
    buf script = { 0 };
    int count = 2, result = -1;
    psarc_change files[3] = {{-1, MODS_START_SCREEN, png, len}, {-1, MODS_MARKER, MARKER, sizeof(MARKER) - 1}};
    if (start_screen_script(base, patch, mods_path, &script, err, err_len) < 0) goto done;
    files[count++] = (psarc_change){-1, "Main.gm", script.data, script.len};
    result = psarc_create(patch, out_path, files, count, 0, 0, err, err_len);
done:
    buf_free(&script);
    return result;
}
