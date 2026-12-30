#ifndef SOUNDSHAPER_PSARC_H
#define SOUNDSHAPER_PSARC_H

#include <stdio.h>
#include "common.h"

typedef struct
{
    uint8_t md5[16];
    uint32_t first_block;
    uint64_t size, offset;
} psarc_entry;

typedef struct
{
    FILE *file;
    uint8_t header[32];
    uint32_t block_size, count, block_count;
    int width;             /* bytes per block size in the table */
    psarc_entry *entries;  /* count of them; 0 is the list of paths */
    uint32_t *block_sizes; /* 0: a whole block, not compressed */
    char **names;          /* names[i] is entry i's path; names[0] is null */
} psarc;

int psarc_open(psarc *a, const char *path, char *err, size_t err_len);
void psarc_close(psarc *a);

/* The entry with that path, whatever its case or slashes, or -1 */
int psarc_find(const psarc *a, const char *path);

/* An entry's contents into out */
int psarc_read(const psarc *a, uint32_t index, buf *out, char *err, size_t err_len);

/* A file to have in the archive written: the entry it replaces (index), or a new one (index -1, with its path in name) */
typedef struct
{
    int index;
    const char *name;
    const char *data;
    size_t len;
} psarc_change;

/*
 * The archive again, at out_path, with the changes made. Every other entry's compressed blocks are copied as they are, so that it stays
 * byte for byte what it was.
 */
int psarc_write(const psarc *a, const char *out_path, const psarc_change *changes, int change_count,
                log_fn log, void *log_ctx, char *err, size_t err_len);

/*
 * A new archive at out_path holding only the files given (each one's name and data; index is not used), made like the archive given:
 * the same header and block size, its files compressed or not as that one's are, and their paths hashed the same way.
 */
int psarc_create(const psarc *like, const char *out_path, const psarc_change *files, int count,
                 log_fn log, void *log_ctx, char *err, size_t err_len);

#endif
