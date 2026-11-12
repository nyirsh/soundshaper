/*
 * The patcher's core on a computer, for testing:
 *   soundshaper-host <game_data.psarc> <patch_data001.psarc> <mods folder> <out.psarc> [mods.json]
 * Applies the mods as the Vita app would, and writes the archive rePatch would be given. With mods.json, the mods it lists are the ones
 * applied (as the app shows them chosen), and it is written again with the ones that were; without it, every mod is.
 */
#include <stdio.h>
#include <stdlib.h>

#include "../src/mods.h"

static void print(void *ctx, const char *message)
{
    (void)ctx;
    printf("%s\n", message);
}

int main(int argc, char **argv)
{
    if (argc != 5 && argc != 6) {
        fprintf(stderr, "usage: %s <game_data.psarc> <patch_data001.psarc> <mods folder> <out.psarc> [mods.json]\n", argv[0]);
        return 2;
    }
    char err[512];
    psarc base, patch;
    if (psarc_open(&base, argv[1], err, sizeof(err)) < 0 || psarc_open(&patch, argv[2], err, sizeof(err)) < 0) {
        fprintf(stderr, "%s\n", err);
        return 1;
    }
    printf("base: %u files, patch: %u files\n", base.count - 1, patch.count - 1);

    mod_info *mods;
    int count;
    mods_list(argv[3], &mods, &count);
    if (argc == 6) {
        char missing[512];
        int gone = mods_read_installed(argv[5], mods, count, missing, sizeof(missing));
        if (gone) printf("installed, but no longer there: %s\n", missing);
    } else {
        for (int i = 0; i < count; i++) mods_set_enabled(mods, count, i, 1);
    }
    for (int i = 0; i < count; i++) {
        printf("mod %s (%s)%s%s", mods[i].folder, mods[i].title, mods[i].enabled ? " - chosen" : "", mods[i].installed ? ", installed" : "");
        if (mods[i].installed && mods[i].installed_version[0]) printf(" (version %s)", mods[i].installed_version);
        if (mods[i].update) printf(", update to version %s", mods[i].version);
        printf("\n");
        if (mods[i].valid) {
            char platforms[64];
            mods_platform_names(mods[i].platforms, platforms, sizeof(platforms));
            printf("    %s [%s] by %s, version %s, for %s: %s\n", mods[i].id, mods[i].category, mods[i].author, mods[i].version, platforms,
                   mods[i].description);
            for (int d = 0; d < mods[i].dependency_count; d++) printf("    needs %s\n", mods[i].dependencies[d]);
            if (mods[i].repository_url[0]) printf("    source at %s\n", mods[i].repository_url);
            for (int e = 0; e < mods[i].entity_count; e++) printf("    adds entity %s\n", mods[i].entities[e]);
        }
        else printf("    cannot be installed: %s\n", mods[i].error);
    }

    mods_result result;
    /* SOUNDSHAPER_ONLY_CHANGES=1: an archive of only the changed files, as the app writes for a patched game */
    const char *only = getenv("SOUNDSHAPER_ONLY_CHANGES");
    if (mods_build(argv[3], mods, count, &base, &patch, argv[4], only && *only == '1', &result, print, 0, err, sizeof(err)) < 0) {
        fprintf(stderr, "failed: %s\n", err);
        return 1;
    }
    printf("applied %d, skipped %d, files %d%s\n", result.applied, result.failed, result.files, result.files ? "" : " (nothing written)");
    if (argc == 6 && mods_write_installed(argv[5], mods, count) < 0) fprintf(stderr, "could not write %s\n", argv[5]);
    free(mods);
    psarc_close(&base);
    psarc_close(&patch);
    return 0;
}
