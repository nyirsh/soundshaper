#ifndef SOUNDSHAPER_MODS_H
#define SOUNDSHAPER_MODS_H

#include "psarc.h"

/*
 * Mods are folders in the mods folder (ux0:data/soundshaper/ on the Vita), applied in the order of their names. Inside one, every file
 * is at the path it has in the game's archives: a plain file replaces the one there, or is added; a file ending in .edit changes part
 * of the one there (see edits.h). mod.txt at its top is not a game file: its first line is the mod's name.
 *
 * A mod is applied whole or not at all: when one of its edits cannot be made, nothing of it is, and it is said why.
 */
typedef struct
{
    char folder[256];
    char title[128];
    int enabled;   /* chosen to be applied */
    int installed; /* in the installed list read last */
    int applied;   /* applied by the last build */
} mod_info;

/* The mods in root, in the order they are applied; none enabled */
int mods_list(const char *root, mod_info **mods, int *count);

/*
 * An installed list (one mod folder a line): marks the mods it names installed, and enabled, and the others neither. Returns how
 * many of its mods are not among mods any more, and their folders, a line each, in missing.
 */
int mods_read_installed(const char *path, mod_info *mods, int count, char *missing, size_t missing_len);

/* The mods the last build applied, as an installed list: 0, or -1 when it cannot be written */
int mods_write_installed(const char *path, const mod_info *mods, int count);

/* What a build made: mods applied, and those that were not, as they could not be */
typedef struct
{
    int applied, failed, files;
} mods_result;

/*
 * The enabled mods applied to the game's archives, written to out_path, and each mod's applied set. With only_changes, an archive of
 * just the files the mods change, for the game to read after its own (named as the game's archives name them); without, the patch
 * archive whole, with them in it. Files only the base archive has are taken from it (base may be null). When nothing is to change,
 * nothing is written and result->files is 0: the game is to have its own archives.
 */
int mods_build(const char *root, mod_info *mods, int count, const psarc *base, const psarc *patch, const char *out_path, int only_changes,
               mods_result *result, log_fn log, void *log_ctx, char *err, size_t err_len);

/* What a build adds to the archive it writes, so that it is never taken for the game's own */
#define MODS_MARKER "soundshaper.txt"

#endif
