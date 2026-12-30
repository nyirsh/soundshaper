#include "common.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <direct.h>
#define make_dir(path) _mkdir(path)
#else
#define make_dir(path) mkdir(path, 0777)
#endif

#ifdef __vita__
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#else
#include <dirent.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#endif

#ifdef SOUNDSHAPER_PS5
/* ps5/src/folders_ps5.c: each name in a folder given to on; 0, or -1 when it cannot be listed */
int ps5_each_name(const char *path, int (*on)(const char *name, void *ctx), void *ctx);
#endif

static int add_entry(dir_entry **entries, int *count, const char *name, int is_dir)
{
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
    dir_entry *grown = realloc(*entries, (*count + 1) * sizeof(dir_entry));
    if (!grown) return -1;
    *entries = grown;
    snprintf(grown[*count].name, sizeof(grown[*count].name), "%s", name);
    grown[*count].is_dir = is_dir;
    (*count)++;
    return 0;
}

#ifdef SOUNDSHAPER_PS5
typedef struct
{
    const char *path;
    dir_entry **entries;
    int *count;
} listing;

static int add_name(const char *name, void *ctx)
{
    listing *l = ctx;
    char full[1024];
    struct stat st;
    snprintf(full, sizeof(full), "%s/%s", l->path, name);
    return add_entry(l->entries, l->count, name, stat(full, &st) == 0 && S_ISDIR(st.st_mode));
}
#endif

int list_dir(const char *path, dir_entry **entries, int *count)
{
    *entries = 0;
    *count = 0;
#ifdef __vita__
    SceUID dir = sceIoDopen(path);
    if (dir < 0) return -1;
    for (;;) {
        SceIoDirent e;
        memset(&e, 0, sizeof(e));
        if (sceIoDread(dir, &e) <= 0) break;
        if (add_entry(entries, count, e.d_name, SCE_S_ISDIR(e.d_stat.st_mode)) < 0) break;
    }
    sceIoDclose(dir);
#elif defined(SOUNDSHAPER_PS5)
    listing l = {path, entries, count};
    return ps5_each_name(path, add_name, &l);
#else
    DIR *dir = opendir(path);
    if (!dir) return -1;
    struct dirent *d;
    while ((d = readdir(dir))) {
        char full[1024];
        struct stat st;
        snprintf(full, sizeof(full), "%s/%s", path, d->d_name);
        if (add_entry(entries, count, d->d_name, stat(full, &st) == 0 && S_ISDIR(st.st_mode)) < 0) break;
    }
    closedir(dir);
#endif
    return 0;
}

int buf_reserve(buf *b, size_t extra)
{
    size_t need = b->len + extra + 1;
    if (need <= b->cap) return 0;
    size_t cap = b->cap ? b->cap : 256;
    while (cap < need) cap *= 2;
    char *data = realloc(b->data, cap);
    if (!data) return -1;
    b->data = data;
    b->cap = cap;
    return 0;
}

int buf_append(buf *b, const void *data, size_t len)
{
    if (buf_reserve(b, len) < 0) return -1;
    if (len) memcpy(b->data + b->len, data, len);
    b->len += len;
    b->data[b->len] = 0;
    return 0;
}

int buf_set(buf *b, const void *data, size_t len)
{
    b->len = 0;
    return buf_append(b, data, len);
}

int buf_copy(buf *to, const buf *from)
{
    return buf_set(to, from->data, from->len);
}

void buf_free(buf *b)
{
    free(b->data);
    b->data = 0;
    b->len = b->cap = 0;
}

int read_file(const char *path, buf *b)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    b->len = 0;
    char chunk[64 * 1024];
    size_t n;
    int result = 0;
    while ((n = fread(chunk, 1, sizeof(chunk), f)) > 0)
        if (buf_append(b, chunk, n) < 0) { result = -1; break; }
    if (ferror(f)) result = -1;
    if (result == 0 && !b->data) result = buf_set(b, "", 0);
    fclose(f);
    return result;
}

int make_parents(const char *path)
{
    char dir[1024];
    size_t len = strlen(path);
    if (len >= sizeof(dir)) return -1;
    memcpy(dir, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (dir[i] != '/') continue;
        /* "ux0:" and the like are not folders to make */
        if (dir[i - 1] == ':') continue;
        dir[i] = 0;
        struct stat st;
        if (stat(dir, &st) != 0 && make_dir(dir) != 0) return -1;
        dir[i] = '/';
    }
    return 0;
}

int remove_tree(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    if (!S_ISDIR(st.st_mode)) return remove(path) == 0 ? 0 : -1;
    dir_entry *entries;
    int count, result = 0;
    if (list_dir(path, &entries, &count) < 0) return -1;
    for (int i = 0; i < count; i++) {
        char child[1024];
        snprintf(child, sizeof(child), "%s/%s", path, entries[i].name);
        if (remove_tree(child) < 0) result = -1;
    }
    free(entries);
#ifdef __vita__
    if (sceIoRmdir(path) < 0) result = -1;
#elif defined(_WIN32)
    if (_rmdir(path) != 0) result = -1;
#else
    if (rmdir(path) != 0) result = -1;
#endif
    return result;
}

void normalize_path(char *path)
{
    char *out = path;
    const char *in = path;
    while (*in == '/' || *in == '\\') in++;
    for (; *in; in++) {
        char c = *in == '\\' ? '/' : *in;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        *out++ = c;
    }
    *out = 0;
}

void logf_(log_fn log, void *ctx, const char *format, ...)
{
    char message[512];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (log) log(ctx, message);
}
