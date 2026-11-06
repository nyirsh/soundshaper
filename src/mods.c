#include "mods.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "edits.h"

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

int mods_list(const char *root, mod_info **mods, int *count)
{
    *mods = 0;
    *count = 0;
    dir_entry *entries;
    int entry_count;
    if (list_dir(root, &entries, &entry_count) < 0) return 0;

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

        buf about = { 0 };
        snprintf(path, sizeof(path), "%s/%s/mod.txt", root, name);
        if (read_file(path, &about) == 0 && about.len) {
            size_t n = strcspn(about.data, "\r\n");
            if (n) snprintf(m->title, sizeof(m->title), "%.*s", (int)n, about.data);
        }
        buf_free(&about);
    }
    free(entries);
    qsort(*mods, *count, sizeof(mod_info), compare_mods);
    return 0;
}

int mods_read_installed(const char *path, mod_info *mods, int count, char *missing, size_t missing_len)
{
    for (int i = 0; i < count; i++) mods[i].installed = mods[i].enabled = 0;
    if (missing_len) missing[0] = 0;
    buf list = { 0 };
    if (read_file(path, &list) < 0) return 0;

    int not_found = 0;
    const char *line = list.data;
    while (line && *line) {
        size_t n = strcspn(line, "\r\n");
        if (n) {
            int found = 0;
            for (int i = 0; i < count; i++) {
                if (n != strlen(mods[i].folder) || strncmp(line, mods[i].folder, n) != 0) continue;
                mods[i].installed = mods[i].enabled = found = 1;
            }
            if (!found) {
                size_t used = strlen(missing);
                if (used + n + 2 < missing_len) snprintf(missing + used, missing_len - used, "%s%.*s", used ? "\n" : "", (int)n, line);
                not_found++;
            }
        }
        line += n;
        while (*line == '\r' || *line == '\n') line++;
    }
    buf_free(&list);
    return not_found;
}

int mods_write_installed(const char *path, const mod_info *mods, int count)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    for (int i = 0; i < count; i++)
        if (mods[i].applied) fprintf(f, "%s\n", mods[i].folder);
    return fclose(f) == 0 ? 0 : -1;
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
static int apply_mod(const char *folder, overlay *o, const psarc *base, const psarc *patch, int *files, char *err, size_t err_len)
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
            if (is_edit != pass || strcmp(relative, "mod.txt") == 0) continue;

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
        snprintf(err, err_len, "it has no game files, only %s", l.count ? "mod.txt" : "an empty folder");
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
    int status = -1;
    memset(result, 0, sizeof(*result));
    for (int m = 0; m < count; m++) mods[m].applied = 0;

    if (psarc_find(patch, MODS_MARKER) >= 0) {
        snprintf(err, err_len, "the game's own archive could not be read: rePatch still shows SoundShaper's in its place");
        return -1;
    }
    buf_set(&marker, "Made by SoundShaper, from these mods:\n", 38);

    for (int m = 0; m < count; m++) {
        if (!mods[m].enabled) continue;
        char folder[1024], why[512];
        snprintf(folder, sizeof(folder), "%s/%s", root, mods[m].folder);
        if (overlay_copy(&saved, &o) < 0) { snprintf(err, err_len, "out of memory"); goto done; }
        int files;
        if (apply_mod(folder, &o, base, patch, &files, why, sizeof(why)) < 0) {
            overlay_free(&o);
            o = saved;
            saved = (overlay){ 0 };
            result->failed++;
            logf_(log, log_ctx, "Skipped %s: %s", mods[m].title, why);
            continue;
        }
        overlay_free(&saved);
        mods[m].applied = 1;
        result->applied++;
        logf_(log, log_ctx, "Applied %s (%d file%s)", mods[m].title, files, files == 1 ? "" : "s");
        buf_append(&marker, mods[m].folder, strlen(mods[m].folder));
        buf_append(&marker, "\n", 1);
    }

    if (o.count == 0) {
        status = 0;
        goto done;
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
    buf_free(&marker);
    return status;
}
