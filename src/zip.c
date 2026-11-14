#include "zip.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "common.h"

/* As the server allows: a zip of more files than this, or that unpacks to more than this, is not a mod */
#define MAX_ENTRIES 10000
#define MAX_UNPACKED (64u * 1024 * 1024)

typedef struct
{
    char name[512];
    unsigned method, flags;
    uint32_t crc, packed, unpacked, offset;
} entry;

static unsigned u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* Whether a path in the zip stays inside the folder it is unpacked to: not from the top, no drive, no ".." */
static int safe_path(const char *path)
{
    if (!path[0] || path[0] == '/' || strchr(path, ':')) return 0;
    const char *part = path;
    for (;;) {
        const char *end = strchr(part, '/');
        size_t n = end ? (size_t)(end - part) : strlen(part);
        if (n == 2 && part[0] == '.' && part[1] == '.') return 0;
        if (!end) return 1;
        part = end + 1;
    }
}

static int read_entries(const uint8_t *z, size_t len, entry **out, int *count, char *err, size_t err_len)
{
    *out = 0;
    *count = 0;
    /* The end of central directory record: 22 bytes, then a comment of up to 64 KB */
    if (len < 22) {
        snprintf(err, err_len, "The download is not a zip.");
        return -1;
    }
    size_t eocd = (size_t)-1;
    for (size_t i = len - 22 + 1; i-- > 0 && len - i <= 22 + 0xFFFF;)
        if (u32(z + i) == 0x06054b50) {
            eocd = i;
            break;
        }
    if (eocd == (size_t)-1) {
        snprintf(err, err_len, "The download is not a zip.");
        return -1;
    }
    unsigned n = u16(z + eocd + 10);
    uint32_t cd_size = u32(z + eocd + 12), cd_offset = u32(z + eocd + 16);
    if (n == 0xFFFF || cd_offset == 0xFFFFFFFF) {
        snprintf(err, err_len, "The zip is a zip64, which is not supported.");
        return -1;
    }
    if (n == 0 || n > MAX_ENTRIES || (size_t)cd_offset + cd_size > eocd) {
        snprintf(err, err_len, n == 0 ? "The zip is empty." : "The zip is damaged.");
        return -1;
    }
    entry *list = calloc(n, sizeof(entry));
    if (!list) {
        snprintf(err, err_len, "Out of memory.");
        return -1;
    }
    size_t p = cd_offset;
    for (unsigned i = 0; i < n; i++) {
        if (p + 46 > eocd || u32(z + p) != 0x02014b50) {
            free(list);
            snprintf(err, err_len, "The zip is damaged.");
            return -1;
        }
        entry *e = &list[i];
        e->flags = u16(z + p + 8);
        e->method = u16(z + p + 10);
        e->crc = u32(z + p + 16);
        e->packed = u32(z + p + 20);
        e->unpacked = u32(z + p + 24);
        unsigned name_len = u16(z + p + 28), extra = u16(z + p + 30), comment = u16(z + p + 32);
        e->offset = u32(z + p + 42);
        if (p + 46 + name_len > eocd || name_len >= sizeof(e->name)) {
            free(list);
            snprintf(err, err_len, "The zip is damaged, or has a path too long.");
            return -1;
        }
        memcpy(e->name, z + p + 46, name_len);
        e->name[name_len] = 0;
        /* Some tools on Windows write '\' */
        for (char *c = e->name; *c; c++)
            if (*c == '\\') *c = '/';
        p += 46 + name_len + extra + comment;
    }
    *out = list;
    *count = (int)n;
    return 0;
}

/* Where in the zip the mod's folder is: "" when mod.json is at its top, "folder/" when every file is in that one folder with it */
static int find_mod_folder(const entry *list, int n, char *prefix, size_t prefix_len)
{
    for (int i = 0; i < n; i++)
        if (strcmp(list[i].name, "mod.json") == 0) {
            prefix[0] = 0;
            return 0;
        }
    const char *slash = strchr(list[0].name, '/');
    if (!slash) return -1;
    size_t top = (size_t)(slash - list[0].name) + 1;
    if (top + sizeof("mod.json") > prefix_len) return -1;
    int has_info = 0;
    for (int i = 0; i < n; i++) {
        if (strncmp(list[i].name, list[0].name, top) != 0) return -1;
        if (strcmp(list[i].name + top, "mod.json") == 0) has_info = 1;
    }
    if (!has_info) return -1;
    memcpy(prefix, list[0].name, top);
    prefix[top] = 0;
    return 0;
}

static int unpack(const uint8_t *z, size_t len, const entry *e, uint8_t *out, char *err, size_t err_len)
{
    size_t p = e->offset;
    if (p + 30 > len || u32(z + p) != 0x04034b50) {
        snprintf(err, err_len, "The zip is damaged at %s.", e->name);
        return -1;
    }
    size_t start = p + 30 + u16(z + p + 26) + u16(z + p + 28);
    if (start > len || e->packed > len - start) {
        snprintf(err, err_len, "The zip is cut short at %s.", e->name);
        return -1;
    }
    const uint8_t *in = z + start;
    if (e->method == 0) {
        if (e->packed != e->unpacked) {
            snprintf(err, err_len, "The zip is damaged at %s.", e->name);
            return -1;
        }
        memcpy(out, in, e->unpacked);
    } else {
        z_stream s;
        memset(&s, 0, sizeof(s));
        /* Raw deflate: a zip's files have no zlib header */
        if (inflateInit2(&s, -MAX_WBITS) != Z_OK) {
            snprintf(err, err_len, "Out of memory.");
            return -1;
        }
        s.next_in = (Bytef *)in;
        s.avail_in = e->packed;
        s.next_out = out;
        s.avail_out = e->unpacked;
        int r = inflate(&s, Z_FINISH);
        uLong got = s.total_out;
        inflateEnd(&s);
        if (r != Z_STREAM_END || got != e->unpacked) {
            snprintf(err, err_len, "%s in the zip could not be unpacked.", e->name);
            return -1;
        }
    }
    if (crc32(crc32(0, Z_NULL, 0), out, e->unpacked) != e->crc) {
        snprintf(err, err_len, "%s in the zip is damaged (its CRC is wrong).", e->name);
        return -1;
    }
    return 0;
}

int zip_extract_mod(const void *data, size_t len, const char *dest, char *err, size_t err_len)
{
    const uint8_t *z = data;
    entry *list;
    int n;
    if (read_entries(z, len, &list, &n, err, err_len) < 0) return -1;

    char prefix[512];
    if (find_mod_folder(list, n, prefix, sizeof(prefix)) < 0) {
        free(list);
        snprintf(err, err_len, "The zip has no mod.json, at its top or in its only folder.");
        return -1;
    }
    size_t prefix_len = strlen(prefix);

    /* Everything checked before anything is written */
    uint64_t total = 0;
    int bad = 0;
    for (int i = 0; i < n && !bad; i++) {
        const entry *e = &list[i];
        const char *rel = e->name + prefix_len;
        if (!rel[0]) continue;
        bad = 1;
        if (!safe_path(rel)) snprintf(err, err_len, "The zip has a path that leaves its folder: %s", e->name);
        else if (e->flags & 1) snprintf(err, err_len, "%s in the zip is encrypted.", e->name);
        else if (e->method != 0 && e->method != 8)
            snprintf(err, err_len, "%s in the zip is compressed in a way not supported (%u).", e->name, e->method);
        else bad = 0;
        total += e->unpacked;
    }
    if (!bad && total > MAX_UNPACKED) {
        snprintf(err, err_len, "The zip unpacks to more than %u MB.", MAX_UNPACKED / (1024 * 1024));
        bad = 1;
    }
    if (bad) {
        free(list);
        return -1;
    }

    int result = 0;
    for (int i = 0; i < n && result == 0; i++) {
        const entry *e = &list[i];
        const char *rel = e->name + prefix_len;
        if (!rel[0]) continue;
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", dest, rel);
        size_t pl = strlen(path);
        int is_dir = path[pl - 1] == '/';
        if (is_dir) {
            /* make_parents makes every folder up to the last '/', which here is the folder itself */
            if (make_parents(path) < 0) {
                snprintf(err, err_len, "Could not make %s", path);
                result = -1;
            }
            continue;
        }
        uint8_t *out = malloc(e->unpacked ? e->unpacked : 1);
        if (!out) {
            snprintf(err, err_len, "Out of memory.");
            result = -1;
            break;
        }
        if (unpack(z, len, e, out, err, err_len) < 0) {
            result = -1;
        } else {
            FILE *f = make_parents(path) == 0 ? fopen(path, "wb") : 0;
            if (!f || fwrite(out, 1, e->unpacked, f) != e->unpacked) {
                snprintf(err, err_len, "Could not write %s", path);
                result = -1;
            }
            if (f && fclose(f) != 0 && result == 0) {
                snprintf(err, err_len, "Could not write %s", path);
                result = -1;
            }
        }
        free(out);
    }
    free(list);
    return result;
}
