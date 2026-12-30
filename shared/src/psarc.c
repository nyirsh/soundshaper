#include "psarc.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "md5.h"

#define FAIL(...) do { snprintf(err, err_len, __VA_ARGS__); goto fail; } while (0)

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint64_t be40(const uint8_t *p) { return (uint64_t)p[0] << 32 | be32(p + 1); }
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void put40(uint8_t *p, uint64_t v) { p[0] = (uint8_t)(v >> 32); put32(p + 1, (uint32_t)v); }

static int read_at(FILE *f, uint64_t offset, void *to, size_t len)
{
    if (fseek(f, (long)offset, SEEK_SET) != 0) return -1;
    return fread(to, 1, len, f) == len ? 0 : -1;
}

static uint32_t blocks_of(const psarc *a, uint64_t size)
{
    return (uint32_t)((size + a->block_size - 1) / a->block_size);
}

int psarc_read(const psarc *a, uint32_t index, buf *out, char *err, size_t err_len)
{
    uint8_t *stored = 0;
    if (index >= a->count) FAIL("there is no entry %u", index);
    const psarc_entry *e = &a->entries[index];
    out->len = 0;
    if (buf_reserve(out, (size_t)e->size) < 0) FAIL("out of memory");
    stored = malloc(a->block_size);
    if (!stored) FAIL("out of memory");

    uint64_t offset = e->offset, written = 0;
    for (uint32_t b = e->first_block; written < e->size; b++) {
        if (b >= a->block_count) FAIL("entry %u runs past the block table", index);
        uint32_t expected = (uint32_t)(e->size - written < a->block_size ? e->size - written : a->block_size);
        uint32_t length = a->block_sizes[b] ? a->block_sizes[b] : expected;
        if (length > a->block_size) FAIL("entry %u has a block larger than a block", index);
        if (read_at(a->file, offset, stored, length) < 0) FAIL("could not read entry %u", index);
        offset += length;

        /* A block that would not get smaller is kept as it was */
        if (length == expected) {
            memcpy(out->data + written, stored, length);
        } else {
            uLongf inflated = expected;
            if (uncompress((Bytef *)out->data + written, &inflated, stored, length) != Z_OK || inflated != expected)
                FAIL("a block of entry %u could not be decompressed", index);
        }
        written += expected;
    }
    out->len = (size_t)e->size;
    out->data[out->len] = 0;
    free(stored);
    return 0;
fail:
    free(stored);
    return -1;
}

int psarc_open(psarc *a, const char *path, char *err, size_t err_len)
{
    uint8_t *toc = 0;
    buf list = { 0 };
    memset(a, 0, sizeof(*a));
    a->file = fopen(path, "rb");
    if (!a->file) FAIL("could not open %s", path);
    if (fread(a->header, 1, 32, a->file) != 32) FAIL("%s is too short to be a PSARC", path);
    if (memcmp(a->header, "PSAR", 4) != 0) FAIL("%s is not a PSARC (or is still encrypted)", path);
    if (memcmp(a->header + 8, "zlib", 4) != 0) FAIL("%s is not compressed with zlib", path);

    uint32_t toc_len = be32(a->header + 12), entry_size = be32(a->header + 16);
    a->count = be32(a->header + 20);
    a->block_size = be32(a->header + 24);
    if (entry_size != 30 || a->count == 0 || a->block_size == 0 || toc_len < 32 + (uint64_t)a->count * 30)
        FAIL("%s has a table of contents that cannot be read", path);

    toc = malloc(toc_len - 32);
    a->entries = calloc(a->count, sizeof(psarc_entry));
    if (!toc || !a->entries) FAIL("out of memory");
    if (fread(toc, 1, toc_len - 32, a->file) != toc_len - 32) FAIL("%s is cut short", path);
    for (uint32_t i = 0; i < a->count; i++) {
        const uint8_t *e = toc + i * 30;
        memcpy(a->entries[i].md5, e, 16);
        a->entries[i].first_block = be32(e + 16);
        a->entries[i].size = be40(e + 20);
        a->entries[i].offset = be40(e + 25);
    }

    /* Each block's stored size takes as many bytes as the largest block needs, two at least */
    a->width = 2;
    for (uint64_t representable = 65536; representable < a->block_size && a->width < 4; representable *= 256) a->width++;
    uint32_t table = toc_len - 32 - a->count * 30;
    a->block_count = table / a->width;
    a->block_sizes = malloc((a->block_count ? a->block_count : 1) * sizeof(uint32_t));
    if (!a->block_sizes) FAIL("out of memory");
    for (uint32_t i = 0; i < a->block_count; i++) {
        uint32_t v = 0;
        for (int k = 0; k < a->width; k++) v = v << 8 | toc[a->count * 30 + i * a->width + k];
        a->block_sizes[i] = v;
    }
    free(toc);
    toc = 0;

    /* The paths, one per line, of entries 1 on */
    if (psarc_read(a, 0, &list, err, err_len) < 0) goto fail;
    a->names = calloc(a->count, sizeof(char *));
    if (!a->names) FAIL("out of memory");
    char *line = list.data;
    for (uint32_t i = 1; i < a->count && line; i++) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        size_t n = strlen(line);
        if (n && line[n - 1] == '\r') line[--n] = 0;
        a->names[i] = malloc(n + 1);
        if (!a->names[i]) FAIL("out of memory");
        memcpy(a->names[i], line, n + 1);
        line = next;
    }
    buf_free(&list);
    return 0;
fail:
    free(toc);
    buf_free(&list);
    psarc_close(a);
    return -1;
}

void psarc_close(psarc *a)
{
    if (a->file) fclose(a->file);
    if (a->names)
        for (uint32_t i = 0; i < a->count; i++) free(a->names[i]);
    free(a->names);
    free(a->entries);
    free(a->block_sizes);
    memset(a, 0, sizeof(*a));
}

int psarc_find(const psarc *a, const char *path)
{
    char want[1024], have[1024];
    snprintf(want, sizeof(want), "%s", path);
    normalize_path(want);
    for (uint32_t i = 1; i < a->count; i++) {
        if (!a->names[i]) continue;
        snprintf(have, sizeof(have), "%s", a->names[i]);
        normalize_path(have);
        if (strcmp(want, have) == 0) return (int)i;
    }
    return -1;
}

/* ---- Writing ---- */

/* An entry's contents, compressed into blocks as the archive keeps them */
typedef struct {
    uint32_t *sizes;
    uint32_t count;
    buf data;
} packed;

/* Whether the archive keeps every file as it is, with only its list of paths compressed, as the PS4 game's do */
static int stores_plain(const psarc *a)
{
    for (uint32_t i = 1; i < a->count; i++) {
        const psarc_entry *e = &a->entries[i];
        uint64_t left = e->size;
        for (uint32_t b = e->first_block; left && b < a->block_count; b++) {
            uint32_t expected = (uint32_t)(left < a->block_size ? left : a->block_size);
            if (a->block_sizes[b] && a->block_sizes[b] < expected) return 0;
            left -= expected;
        }
    }
    return 1;
}

/* Whether the archive's paths are hashed in capitals, as the PS4 game's are, and not as they are written: the game finds files by it */
static int hashes_capitals(const psarc *a)
{
    for (uint32_t i = 1; i < a->count; i++) {
        uint8_t as_is[16];
        if (!a->names[i]) continue;
        md5(a->names[i], strlen(a->names[i]), as_is);
        /* A path with no small letters says nothing */
        const char *c = a->names[i];
        while (*c && !(*c >= 'a' && *c <= 'z')) c++;
        if (*c) return memcmp(as_is, a->entries[i].md5, 16) != 0;
    }
    return 0;
}

/* A path's hash as the archive has them: 0, or -1 when out of memory */
static int hash_path(int capitals, const char *name, uint8_t out[16])
{
    size_t len = strlen(name);
    char *copy = malloc(len + 1);
    if (!copy) return -1;
    for (size_t i = 0; i <= len; i++) copy[i] = capitals && name[i] >= 'a' && name[i] <= 'z' ? (char)(name[i] - 'a' + 'A') : name[i];
    md5(copy, len, out);
    free(copy);
    return 0;
}

static int pack(const psarc *a, const char *data, size_t len, int plain, packed *p)
{
    memset(p, 0, sizeof(*p));
    uint32_t n = blocks_of(a, len);
    p->sizes = malloc((n ? n : 1) * sizeof(uint32_t));
    uLongf bound = compressBound(a->block_size);
    Bytef *z = malloc(bound);
    if (!p->sizes || !z) { free(z); return -1; }
    for (uint32_t i = 0; i < n; i++) {
        size_t at = (size_t)i * a->block_size;
        uLong chunk = (uLong)(len - at < a->block_size ? len - at : a->block_size);
        uLongf zlen = bound;
        if (!plain && compress2(z, &zlen, (const Bytef *)data + at, chunk, 9) == Z_OK && zlen < chunk) {
            if (buf_append(&p->data, z, zlen) < 0) { free(z); return -1; }
            p->sizes[i] = (uint32_t)zlen;
        } else {
            if (buf_append(&p->data, data + at, chunk) < 0) { free(z); return -1; }
            /* A whole block kept as it was is written as 0, as its size may not fit */
            p->sizes[i] = chunk == a->block_size ? 0 : (uint32_t)chunk;
        }
    }
    p->count = n;
    free(z);
    return 0;
}

static void unpack(packed *p)
{
    free(p->sizes);
    buf_free(&p->data);
}

/* How many bytes an entry's blocks take in the archive */
static uint64_t stored_length(const psarc *a, const psarc_entry *e)
{
    uint64_t total = 0, left = e->size;
    for (uint32_t b = e->first_block; left; b++) {
        uint32_t expected = (uint32_t)(left < a->block_size ? left : a->block_size);
        total += a->block_sizes[b] ? a->block_sizes[b] : expected;
        left -= expected;
    }
    return total;
}

static int copy_bytes(FILE *from, uint64_t offset, uint64_t len, FILE *to, char *chunk, size_t chunk_len)
{
    if (fseek(from, (long)offset, SEEK_SET) != 0) return -1;
    while (len) {
        size_t n = len < chunk_len ? (size_t)len : chunk_len;
        if (fread(chunk, 1, n, from) != n || fwrite(chunk, 1, n, to) != n) return -1;
        len -= n;
    }
    return 0;
}

int psarc_write(const psarc *a, const char *out_path, const psarc_change *changes, int change_count,
                log_fn log, void *log_ctx, char *err, size_t err_len)
{
    const int plain = stores_plain(a), capitals = hashes_capitals(a);
    int added = 0;
    for (int c = 0; c < change_count; c++)
        if (changes[c].index < 0) added++;
    uint32_t total = a->count + added;

    packed *packs = calloc(total, sizeof(packed));       /* entries written anew; the rest are copied */
    char *repacked = calloc(total, 1);
    const char **names = calloc(total, sizeof(char *));
    uint8_t (*md5s)[16] = calloc(total, 16);
    uint32_t *firsts = calloc(total, sizeof(uint32_t));
    uint64_t *sizes = calloc(total, sizeof(uint64_t)), *offsets = calloc(total, sizeof(uint64_t)), *lengths = calloc(total, sizeof(uint64_t));
    uint8_t *toc = 0;
    char *chunk = 0;
    FILE *out = 0;
    buf list = { 0 };
    if (!packs || !repacked || !names || !md5s || !firsts || !sizes || !offsets || !lengths) FAIL("out of memory");

    for (uint32_t i = 1; i < a->count; i++) {
        names[i] = a->names[i] ? a->names[i] : "";
        memcpy(md5s[i], a->entries[i].md5, 16);
        sizes[i] = a->entries[i].size;
    }
    uint32_t next = a->count;
    for (int c = 0; c < change_count; c++) {
        const psarc_change *ch = &changes[c];
        uint32_t i;
        if (ch->index < 0) {
            i = next++;
            names[i] = ch->name;
            if (hash_path(capitals, ch->name, md5s[i]) < 0) FAIL("out of memory");
        } else {
            if (ch->index == 0 || (uint32_t)ch->index >= a->count) FAIL("there is no entry %d to replace", ch->index);
            i = (uint32_t)ch->index;
        }
        if (pack(a, ch->data, ch->len, plain, &packs[i]) < 0) FAIL("out of memory");
        repacked[i] = 1;
        sizes[i] = ch->len;
    }

    /* The list of paths, made again when there are new ones (as it is otherwise) */
    if (added) {
        for (uint32_t i = 1; i < total; i++) {
            if (i > 1 && buf_append(&list, "\n", 1) < 0) FAIL("out of memory");
            if (buf_append(&list, names[i], strlen(names[i])) < 0) FAIL("out of memory");
        }
        if (pack(a, list.data, list.len, 0, &packs[0]) < 0) FAIL("out of memory");
        repacked[0] = 1;
        sizes[0] = list.len;
    } else {
        sizes[0] = a->entries[0].size;
    }

    /* Where each entry's blocks go, and how long its data is */
    uint32_t blocks = 0;
    for (uint32_t i = 0; i < total; i++) {
        firsts[i] = blocks;
        if (repacked[i]) {
            blocks += packs[i].count;
            lengths[i] = packs[i].data.len;
        } else {
            blocks += blocks_of(a, a->entries[i].size);
            lengths[i] = stored_length(a, &a->entries[i]);
        }
    }
    uint64_t toc_len = 32 + (uint64_t)total * 30 + (uint64_t)blocks * a->width;
    uint64_t at = toc_len;
    for (uint32_t i = 0; i < total; i++) {
        offsets[i] = at;
        at += lengths[i];
    }
    if (at > 0x7fffffff) FAIL("the archive would be too large");

    toc = calloc(1, (size_t)toc_len);
    if (!toc) FAIL("out of memory");
    memcpy(toc, a->header, 32);
    put32(toc + 12, (uint32_t)toc_len);
    put32(toc + 20, total);
    for (uint32_t i = 0; i < total; i++) {
        uint8_t *e = toc + 32 + i * 30;
        if (i) memcpy(e, md5s[i], 16);
        put32(e + 16, firsts[i]);
        put40(e + 20, sizes[i]);
        put40(e + 25, offsets[i]);
    }
    uint8_t *table = toc + 32 + total * 30;
    for (uint32_t i = 0; i < total; i++) {
        uint32_t n = repacked[i] ? packs[i].count : blocks_of(a, a->entries[i].size);
        for (uint32_t k = 0; k < n; k++) {
            uint32_t v = repacked[i] ? packs[i].sizes[k] : a->block_sizes[a->entries[i].first_block + k];
            for (int w = a->width - 1; w >= 0; w--) *table++ = (uint8_t)(v >> (8 * w));
        }
    }

    out = fopen(out_path, "wb");
    if (!out) FAIL("could not write %s", out_path);
    if (fwrite(toc, 1, (size_t)toc_len, out) != toc_len) FAIL("could not write %s", out_path);
    const size_t chunk_len = 256 * 1024;
    chunk = malloc(chunk_len);
    if (!chunk) FAIL("out of memory");
    /* Progress by the bytes written, said whenever the whole percentage changes */
    uint64_t data_len = at - toc_len, written = 0;
    int said = -1;
    for (uint32_t i = 0; i < total; i++) {
        if (repacked[i]) {
            if (fwrite(packs[i].data.data, 1, packs[i].data.len, out) != packs[i].data.len) FAIL("could not write %s", out_path);
        } else if (copy_bytes(a->file, a->entries[i].offset, lengths[i], out, chunk, chunk_len) < 0) {
            FAIL("could not copy entry %u", i);
        }
        written += lengths[i];
        int percent = data_len ? (int)(written * 100 / data_len) : 100;
        if (log && percent != said && percent < 100) {
            logf_(log, log_ctx, "Progress: %d%%", percent);
            said = percent;
        }
    }
    if (fclose(out) != 0) { out = 0; FAIL("could not finish writing %s", out_path); }
    out = 0;
    /* 100% once the archive is complete, closed and all */
    if (log) logf_(log, log_ctx, "Progress: 100%%");

    int result = 0;
    goto done;
fail:
    result = -1;
    if (out) fclose(out);
    out = 0;
    remove(out_path);
done:
    if (packs)
        for (uint32_t i = 0; i < total; i++) unpack(&packs[i]);
    free(packs); free(repacked); free(names); free(md5s); free(firsts); free(sizes); free(offsets); free(lengths);
    free(toc); free(chunk);
    buf_free(&list);
    return result;
}

int psarc_create(const psarc *like, const char *out_path, const psarc_change *files, int count,
                 log_fn log, void *log_ctx, char *err, size_t err_len)
{
    const int plain = stores_plain(like), capitals = hashes_capitals(like);
    uint32_t total = (uint32_t)count + 1;
    packed *packs = calloc(total, sizeof(packed));
    buf list = { 0 };
    uint8_t *toc = 0;
    FILE *out = 0;
    int result = -1;
    if (!packs) FAIL("out of memory");

    /* Entry 0, the list of the paths, then the files */
    for (int i = 0; i < count; i++) {
        if (i && buf_append(&list, "\n", 1) < 0) FAIL("out of memory");
        if (buf_append(&list, files[i].name, strlen(files[i].name)) < 0) FAIL("out of memory");
    }
    if (pack(like, list.data ? list.data : "", list.len, 0, &packs[0]) < 0) FAIL("out of memory");
    for (int i = 0; i < count; i++)
        if (pack(like, files[i].data, files[i].len, plain, &packs[i + 1]) < 0) FAIL("out of memory");

    uint32_t blocks = 0;
    for (uint32_t i = 0; i < total; i++) blocks += packs[i].count;
    uint64_t toc_len = 32 + (uint64_t)total * 30 + (uint64_t)blocks * like->width;
    toc = calloc(1, (size_t)toc_len);
    if (!toc) FAIL("out of memory");
    memcpy(toc, like->header, 32);
    put32(toc + 12, (uint32_t)toc_len);
    put32(toc + 20, total);

    uint32_t first = 0;
    uint64_t at = toc_len;
    uint8_t *table = toc + 32 + total * 30;
    for (uint32_t i = 0; i < total; i++) {
        uint8_t *e = toc + 32 + i * 30;
        if (i && hash_path(capitals, files[i - 1].name, e) < 0) FAIL("out of memory");
        put32(e + 16, first);
        put40(e + 20, i ? files[i - 1].len : list.len);
        put40(e + 25, at);
        first += packs[i].count;
        at += packs[i].data.len;
        for (uint32_t k = 0; k < packs[i].count; k++)
            for (int w = like->width - 1; w >= 0; w--) *table++ = (uint8_t)(packs[i].sizes[k] >> (8 * w));
    }

    out = fopen(out_path, "wb");
    if (!out) FAIL("could not write %s", out_path);
    if (fwrite(toc, 1, (size_t)toc_len, out) != toc_len) FAIL("could not write %s", out_path);
    for (uint32_t i = 0; i < total; i++)
        if (packs[i].data.len && fwrite(packs[i].data.data, 1, packs[i].data.len, out) != packs[i].data.len) FAIL("could not write %s", out_path);
    if (fclose(out) != 0) { out = 0; FAIL("could not finish writing %s", out_path); }
    out = 0;
    if (log) logf_(log, log_ctx, "Progress: 100%%");
    result = 0;
fail:
    if (out) { fclose(out); remove(out_path); }
    if (packs)
        for (uint32_t i = 0; i < total; i++) unpack(&packs[i]);
    free(packs);
    free(toc);
    buf_free(&list);
    return result;
}
