#ifndef SOUNDSHAPER_COMMON_H
#define SOUNDSHAPER_COMMON_H

#include <stddef.h>
#include <stdint.h>

/* A growable byte buffer, kept NUL-terminated so that text can be used as a string */
typedef struct {
    char *data;
    size_t len, cap;
} buf;

int buf_reserve(buf *b, size_t extra);
int buf_append(buf *b, const void *data, size_t len);
int buf_set(buf *b, const void *data, size_t len);
int buf_copy(buf *to, const buf *from);
void buf_free(buf *b);

/* The whole file into b: 0, or -1 when it cannot be read */
int read_file(const char *path, buf *b);

/* Makes every folder of path that is missing, but not its last part */
int make_parents(const char *path);

/* An entry of a folder */
typedef struct {
    char name[256];
    int is_dir;
} dir_entry;

/*
 * The entries of a folder ("." and ".." left out), read whole and the folder closed before anything is done with them: on the Vita
 * with the system's own calls, which say for each whether it is a folder. 0, or -1 when it cannot be read; *entries is to be freed.
 */
int list_dir(const char *path, dir_entry **entries, int *count);

/* A folder and everything in it, or a file: 0, or -1 when something could not be removed */
int remove_tree(const char *path);

/* An archive path as it is compared: lower case, '/' only, no leading '/' */
void normalize_path(char *path);

/* Logging, for the app's screen or a terminal */
typedef void (*log_fn)(void *ctx, const char *message);
void logf_(log_fn log, void *ctx, const char *format, ...);

#endif
