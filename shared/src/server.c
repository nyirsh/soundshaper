#include "server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "common.h"
#include "json.h"
#include "sha256.h"
#include "zip.h"

/* Where a download is unpacked before it takes its folder's place: a dot folder, which the mods' list leaves out */
#define UNPACK_FOLDER ".download"

char server_url[256] = SERVER_DEFAULT_URL;

int server_load_config(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0) {
        /* First launch: the file made, with the official server */
        if (make_parents(path) == 0) {
            FILE *f = fopen(path, "wb");
            if (f) {
                fprintf(f, "{\n    \"server\": \"%s\"\n}\n", SERVER_DEFAULT_URL);
                fclose(f);
            }
        }
        return 0;
    }
    buf text = {0};
    if (read_file(path, &text) < 0) {
        buf_free(&text);
        return -1;
    }
    char url[sizeof(server_url)] = "";
    json_cursor c;
    json_init(&c, text.data, text.len);
    if (json_expect(&c, '{') == 0 && json_peek(&c) != '}') {
        for (;;) {
            char key[64];
            if (json_string(&c, key, sizeof(key)) < 0 || json_expect(&c, ':') < 0) break;
            if (strcmp(key, "server") == 0 && json_peek(&c) == '"') {
                if (json_string(&c, url, sizeof(url)) < 0) url[0] = 0;
            } else if (json_skip_value(&c) < 0)
                break;
            if (json_peek(&c) != ',') break;
            c.p++;
        }
    }
    buf_free(&text);
    /* Trimmed of white space and of any '/' at the end, as paths are put after it */
    char *start = url;
    while (*start == ' ' || *start == '\t') start++;
    size_t len = strlen(start);
    while (len && (start[len - 1] == '/' || start[len - 1] == ' ' || start[len - 1] == '\t')) start[--len] = 0;
    if (!len) return -1;
    /* A bare host is taken as HTTPS */
    if (strncmp(start, "http://", 7) == 0 || strncmp(start, "https://", 8) == 0)
        snprintf(server_url, sizeof(server_url), "%s", start);
    else
        snprintf(server_url, sizeof(server_url), "https://%s", start);
    return 0;
}

/*
 * Each field of the object at the cursor: on calls field(c, key, ctx) with the cursor at its value, which it reads or skips. 0, or -1
 * when it is not well-formed (or on says so).
 */
typedef int (*field_fn)(json_cursor *c, const char *key, void *ctx);

static int each_field(json_cursor *c, field_fn on, void *ctx)
{
    if (json_expect(c, '{') < 0) return -1;
    if (json_peek(c) == '}') {
        c->p++;
        return 0;
    }
    for (;;) {
        char key[64];
        if (json_string(c, key, sizeof(key)) < 0 || json_expect(c, ':') < 0 || on(c, key, ctx) < 0) return -1;
        char next = json_peek(c);
        if (!next) return -1;
        c->p++;
        if (next == '}') return 0;
        if (next != ',') return -1;
    }
}

/* Text, when the value is text; anything else (null, mostly) is skipped and leaves out empty */
static int text(json_cursor *c, char *out, size_t cap)
{
    out[0] = 0;
    if (json_peek(c) != '"') return json_skip_value(c);
    return json_string(c, out, cap);
}

static int number(json_cursor *c, char *out, size_t cap)
{
    out[0] = 0;
    char p = json_peek(c);
    if (p != '-' && (p < '0' || p > '9')) return json_skip_value(c);
    return json_number(c, out, cap);
}

static int integer(json_cursor *c, long long *out)
{
    char s[32];
    if (number(c, s, sizeof(s)) < 0) return -1;
    *out = strtoll(s, 0, 10);
    return 0;
}

/* Each text of a list, given to on; anything else in it skipped */
static int each_text(json_cursor *c, void (*on)(const char *s, void *ctx), void *ctx)
{
    if (json_peek(c) != '[') return json_skip_value(c);
    c->p++;
    if (json_peek(c) == ']') {
        c->p++;
        return 0;
    }
    for (;;) {
        if (json_peek(c) == '"') {
            char s[MOD_URL_LEN];
            if (json_string(c, s, sizeof(s)) < 0) return -1;
            on(s, ctx);
        } else if (json_skip_value(c) < 0) {
            return -1;
        }
        char next = json_peek(c);
        if (!next) return -1;
        c->p++;
        if (next == ']') return 0;
        if (next != ',') return -1;
    }
}

static void add_platform(const char *s, void *ctx) { ((server_mod *)ctx)->platforms |= mods_platform_bit(s); }

static void add_dependency(const char *s, void *ctx)
{
    server_mod *m = ctx;
    if (m->dependency_count < MOD_MAX_DEPENDENCIES && s[0] && strlen(s) < MOD_ID_LEN)
        snprintf(m->dependencies[m->dependency_count++], MOD_ID_LEN, "%s", s);
}

static int uploader_field(json_cursor *c, const char *key, void *ctx)
{
    server_mod *m = ctx;
    if (strcmp(key, "username") == 0) return text(c, m->uploader, sizeof(m->uploader));
    return json_skip_value(c);
}

static int mod_field(json_cursor *c, const char *key, void *ctx)
{
    server_mod *m = ctx;
    if (strcmp(key, "id") == 0) return text(c, m->id, sizeof(m->id));
    if (strcmp(key, "modId") == 0) return text(c, m->mod_id, sizeof(m->mod_id));
    if (strcmp(key, "name") == 0) return text(c, m->name, sizeof(m->name));
    if (strcmp(key, "version") == 0) return number(c, m->version, sizeof(m->version));
    if (strcmp(key, "author") == 0) return text(c, m->author, sizeof(m->author));
    if (strcmp(key, "description") == 0) return text(c, m->description, sizeof(m->description));
    if (strcmp(key, "category") == 0) return text(c, m->category, sizeof(m->category));
    if (strcmp(key, "repositoryUrl") == 0) return text(c, m->repository_url, sizeof(m->repository_url));
    if (strcmp(key, "sha256") == 0) return text(c, m->sha256, sizeof(m->sha256));
    if (strcmp(key, "platforms") == 0) return each_text(c, add_platform, m);
    if (strcmp(key, "dependencies") == 0) return each_text(c, add_dependency, m);
    if (strcmp(key, "fileSize") == 0) return integer(c, &m->file_size);
    if (strcmp(key, "downloads") == 0 || strcmp(key, "screenshotCount") == 0) {
        long long n;
        if (integer(c, &n) < 0) return -1;
        *(key[0] == 'd' ? &m->downloads : &m->screenshot_count) = (int)n;
        return 0;
    }
    if (strcmp(key, "uploader") == 0) return json_peek(c) == '{' ? each_field(c, uploader_field, m) : json_skip_value(c);
    return json_skip_value(c);
}

typedef struct
{
    server_mod **mods;
    int *count;
    int next, success;
    char message[256];
} list_state;

static int error_field(json_cursor *c, const char *key, void *ctx)
{
    list_state *s = ctx;
    if (strcmp(key, "message") == 0) return text(c, s->message, sizeof(s->message));
    return json_skip_value(c);
}

static int list_info_field(json_cursor *c, const char *key, void *ctx)
{
    list_state *s = ctx;
    if (strcmp(key, "nextPageIndex") == 0) {
        if (json_peek(c) == 'n') return json_skip_value(c);
        long long n;
        if (integer(c, &n) < 0) return -1;
        s->next = (int)n;
        return 0;
    }
    return json_skip_value(c);
}

static int list_field(json_cursor *c, const char *key, void *ctx)
{
    list_state *s = ctx;
    if (strcmp(key, "success") == 0) {
        s->success = json_peek(c) == 't';
        return json_skip_value(c);
    }
    if (strcmp(key, "error") == 0) return json_peek(c) == '{' ? each_field(c, error_field, s) : json_skip_value(c);
    if (strcmp(key, "listInformation") == 0) return json_peek(c) == '{' ? each_field(c, list_info_field, s) : json_skip_value(c);
    if (strcmp(key, "data") == 0 && json_peek(c) == '[') {
        c->p++;
        if (json_peek(c) == ']') {
            c->p++;
            return 0;
        }
        for (;;) {
            server_mod m;
            memset(&m, 0, sizeof(m));
            if (each_field(c, mod_field, &m) < 0) return -1;
            /* One that cannot be downloaded or told apart is left out */
            if (m.id[0] && m.mod_id[0]) {
                server_mod *grown = realloc(*s->mods, (size_t)(*s->count + 1) * sizeof(server_mod));
                if (!grown) return -1;
                *s->mods = grown;
                grown[(*s->count)++] = m;
            }
            char next = json_peek(c);
            if (!next) return -1;
            c->p++;
            if (next == ']') return 0;
            if (next != ',') return -1;
        }
    }
    return json_skip_value(c);
}

int server_parse_mods(const char *json, size_t len, server_mod **mods, int *count, int *next, char *err, size_t err_len)
{
    list_state s = {mods, count, -1, 0, ""};
    json_cursor c;
    json_init(&c, json, len);
    if (each_field(&c, list_field, &s) < 0) {
        snprintf(err, err_len, "The server's answer could not be read.");
        return -1;
    }
    if (!s.success) {
        snprintf(err, err_len, "The server says: %s", s.message[0] ? s.message : "something went wrong.");
        return -1;
    }
    *next = s.next;
    return 0;
}

int server_parse_error(const char *json, size_t len, char *out, size_t cap)
{
    server_mod *none = 0;
    int count = 0;
    list_state s = {&none, &count, -1, 1, ""};
    json_cursor c;
    json_init(&c, json, len);
    int r = each_field(&c, list_field, &s);
    free(none);
    if (r < 0 || !s.message[0]) return -1;
    snprintf(out, cap, "%s", s.message);
    return 0;
}

typedef struct
{
    char *out;
    size_t cap;
    int found, first;
} changelog_state;

static int version_field(json_cursor *c, const char *key, void *ctx)
{
    changelog_state *s = ctx;
    if (strcmp(key, "changelog") == 0 && s->first) {
        if (text(c, s->out, s->cap) < 0) return -1;
        s->found = s->out[0] != 0;
        return 0;
    }
    return json_skip_value(c);
}

static int versions_field(json_cursor *c, const char *key, void *ctx)
{
    changelog_state *s = ctx;
    if (strcmp(key, "data") == 0 && json_peek(c) == '[') {
        c->p++;
        if (json_peek(c) == ']') {
            c->p++;
            return 0;
        }
        for (;;) {
            if (each_field(c, version_field, s) < 0) return -1;
            s->first = 0;
            char next = json_peek(c);
            if (!next) return -1;
            c->p++;
            if (next == ']') return 0;
            if (next != ',') return -1;
        }
    }
    return json_skip_value(c);
}

int server_parse_changelog(const char *json, size_t len, char *out, size_t cap)
{
    changelog_state s = {out, cap, 0, 1};
    out[0] = 0;
    json_cursor c;
    json_init(&c, json, len);
    if (each_field(&c, versions_field, &s) < 0 || !s.found) return -1;
    return 0;
}

int server_find(const server_mod *mods, int count, const char *mod_id)
{
    for (int i = 0; i < count; i++)
        if (strcmp(mods[i].mod_id, mod_id) == 0) return i;
    return -1;
}

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

void server_folder_for(const char *root, const mod_info *local, int local_count, const char *mod_id, char *out, size_t out_len)
{
    for (int i = 0; i < local_count; i++)
        if (local[i].id[0] && strcmp(local[i].id, mod_id) == 0) {
            snprintf(out, out_len, "%s", local[i].folder);
            return;
        }
    /* Letters, digits, '-', '_' and '.', not starting with a dot (dot folders are not listed) */
    char safe[MOD_ID_LEN];
    size_t n = 0;
    for (const char *p = mod_id; *p && n + 1 < sizeof(safe); p++) {
        char ch = *p;
        int ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' ||
                 (ch == '.' && n > 0);
        safe[n++] = ok ? ch : '-';
    }
    safe[n] = 0;
    if (!n) snprintf(safe, sizeof(safe), "mod");
    for (int k = 1;; k++) {
        char path[512];
        if (k == 1) snprintf(out, out_len, "%s", safe);
        else snprintf(out, out_len, "%s-%d", safe, k);
        snprintf(path, sizeof(path), "%s/%s", root, out);
        if (!exists(path)) return;
    }
}

int server_install_zip(const char *root, const char *folder, const void *zip, size_t len, long long size, const char *sha256,
                       char *err, size_t err_len)
{
    if (size >= 0 && (long long)len != size) {
        snprintf(err, err_len, "The download is %lld bytes, not the %lld the server said: it was cut short.", (long long)len, size);
        return -1;
    }
    if (sha256 && sha256[0]) {
        char got[65];
        sha256_hex(zip, len, got);
        if (strcmp(got, sha256) != 0) {
            snprintf(err, err_len, "The download is damaged: its SHA-256 is not the one the server gave.");
            return -1;
        }
    }

    char unpacked[512], target[512], info[600];
    snprintf(unpacked, sizeof(unpacked), "%s/" UNPACK_FOLDER, root);
    snprintf(target, sizeof(target), "%s/%s", root, folder);
    remove_tree(unpacked);
    if (zip_extract_mod(zip, len, unpacked, err, err_len) < 0) {
        remove_tree(unpacked);
        return -1;
    }
    snprintf(info, sizeof(info), "%s/" MODS_INFO_NAME, unpacked);
    if (!exists(info)) {
        remove_tree(unpacked);
        snprintf(err, err_len, "The zip has no mod.json.");
        return -1;
    }
    /* The old copy is set aside only now that the new one is whole, and put back if the new one cannot take its place */
    char old[512];
    snprintf(old, sizeof(old), "%s/" UNPACK_FOLDER "-old", root);
    remove_tree(old);
    int had_old = exists(target);
    if (had_old && rename(target, old) != 0) {
        remove_tree(unpacked);
        snprintf(err, err_len, "The mod's old folder, %s, could not be moved out of the way.", folder);
        return -1;
    }
    if (rename(unpacked, target) != 0) {
        remove_tree(unpacked);
        if (had_old) rename(old, target);
        snprintf(err, err_len, "The mod could not be put in %s.", folder);
        return -1;
    }
    remove_tree(old);
    return 0;
}
