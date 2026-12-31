#ifndef SOUNDSHAPER_MODS_H
#define SOUNDSHAPER_MODS_H

#include "psarc.h"

/*
 * Mods are folders in the mods folder (ux0:data/soundshaper/ on the Vita, /dev_hdd0/soundshaper/ on the PS3,
 * /data/soundshaper/mods/ on the PS4), applied in the order of their names. Inside one, every file is at the path it has in the
 * game's archives: a plain file replaces the one there, or is added; a file ending in .edit changes part of the one there (see
 * edits.h). mod.json at its top is not a game file: it says what the mod is (name, id, version, author,
 * description, category, platforms, entities, and the mods it needs), and every mod has to have one, or it is listed but cannot be
 * installed. It can also have a changelog, screenshots, as the server allows (the screenshots are not game files either), and a
 * repositoryUrl, where its source is, and an exclude list of files and folders of its own that are not game files.
 *
 * A mod is applied whole or not at all: when one of its edits cannot be made, nothing of it is, and it is said why.
 */
/* The platforms a mod can say it is made for, as bits; mod.json names them by these keys */
enum
{
    MOD_PLATFORM_PS3 = 1,     /* "ps3" */
    MOD_PLATFORM_PSVITA = 2,  /* "psvita" */
    MOD_PLATFORM_PS4 = 4,     /* "ps4" */
    MOD_PLATFORM_RPCS3 = 8,   /* "rpcs3" */
    MOD_PLATFORM_OPENEGG = 16 /* "openegg" */
};

/* The platform this build installs mods for: a mod not made for it cannot be installed. The PS3's build defines SOUNDSHAPER_PS3, the
   PS4's (which are the PS5's too) SOUNDSHAPER_PS4; the Vita's, and the host tests, are the Vita's */
#ifdef SOUNDSHAPER_PS3
#define MODS_THIS_PLATFORM MOD_PLATFORM_PS3
#elif defined(SOUNDSHAPER_PS4)
#define MODS_THIS_PLATFORM MOD_PLATFORM_PS4
#else
#define MODS_THIS_PLATFORM MOD_PLATFORM_PSVITA
#endif

#define MOD_ID_LEN 64           /* the longest id, of a mod or an entity, with its NUL */
#define MOD_MAX_ENTITIES 32
#define MOD_MAX_DEPENDENCIES 16
#define MOD_MAX_SCREENSHOTS 6   /* as the server allows */
#define MOD_MAX_EXCLUDES 32
#define MOD_PATH_LEN 256        /* the longest path of a screenshot in a mod's folder, with its NUL */
#define MOD_CHANGELOG_LEN 4096  /* the server allows 4000 characters */
#define MOD_URL_LEN 512

typedef struct
{
    char folder[256];
    char id[MOD_ID_LEN];    /* from mod.json: not empty, and no other mod's */
    char title[128];        /* the mod's name, from its mod.json; its folder when it has no good one */
    char version[32];       /* as mod.json writes the number */
    char author[128];
    char description[1024];
    char category[64];      /* any text from mod.json, not empty */
    unsigned platforms;     /* MOD_PLATFORM_* bits, at least one */
    char entities[MOD_MAX_ENTITIES][MOD_ID_LEN]; /* the ids of the custom entities it adds; maybe none */
    int entity_count;
    char dependencies[MOD_MAX_DEPENDENCIES][MOD_ID_LEN]; /* the ids of the mods it needs; maybe none */
    int dependency_count;
    char changelog[MOD_CHANGELOG_LEN]; /* what this version changes; maybe empty */
    char repository_url[MOD_URL_LEN];  /* where its source is ("repositoryUrl"); maybe empty */
    char screenshots[MOD_MAX_SCREENSHOTS][MOD_PATH_LEN]; /* PNG, JPEG or WebP images in its folder, from its top; maybe none */
    int screenshot_count;
    char excludes[MOD_MAX_EXCLUDES][MOD_PATH_LEN]; /* files and folders in its folder that are not installed, from its top; maybe none */
    int exclude_count;
    int valid;              /* mod.json is there and complete; else the mod cannot be installed */
    char error[128];        /* what is wrong with it, when it is not valid */
    int enabled;   /* chosen to be applied */
    int installed; /* in the installed list read last */
    char installed_version[32]; /* the version that list gives it, as it writes the number; empty when it gives none */
    int update;    /* installed, and its mod.json now has a higher version than the one installed */
    int applied;   /* applied by the last build: its place in the order they were applied, from 1; 0 when it was not */
} mod_info;

/*
 * The mods in root, in the order of their folders; none enabled. Mods that share an id are not valid, and nor are mods that need a
 * mod that is not there or not valid, or that need themselves through the mods they need. 0, or -1 when root
 * cannot be listed.
 */
int mods_list(const char *root, mod_info **mods, int *count);

/* The valid mod with that id, or -1 */
int mods_find(const mod_info *mods, int count, const char *id);

/*
 * Chooses a mod, or not: choosing one chooses the mods it needs too (even when it was chosen already), and not choosing one also
 * un-chooses the mods that need it. A mod that is not valid is not chosen.
 */
void mods_set_enabled(mod_info *mods, int count, int index, int enabled);

/* An enabled mod that needs that one, or -1 */
int mods_needed_by(const mod_info *mods, int count, int index);

/* The bit of a platform, by its key in mod.json ("psvita"): 0 for one that is not known */
unsigned mods_platform_bit(const char *key);

/* The platforms in those bits, by name, with ", " between them */
void mods_platform_names(unsigned platforms, char *out, size_t len);

/*
 * An installed list (a mods.json, as mods_write_installed writes it): marks the mods it names installed, and enabled, and the others
 * neither. Mods are matched by id (by name, for a list written before mods had ids). Each installed mod gets the version the list
 * gives it, and is marked as having an update when its own version is now higher. Returns how many of its mods are not among mods any
 * more, and their names, a line each, in missing.
 */
int mods_read_installed(const char *path, mod_info *mods, int count, char *missing, size_t missing_len);

/*
 * The mods the last build applied, in the order it applied them, as the JSON the game's mod list reads, saying what made it:
 *   { "generated_by": MODS_GENERATOR, "platform": MODS_PLATFORM, "mods": [ { "name": ..., "id": ..., "version": ..., "author": ..., "description": ..., "category": ...,
 *                 "platforms": [...], "entities": [...], "dependencies": [...], "repositoryUrl": ... (when it has one) }, ... ] }
 */
int mods_make_json(const mod_info *mods, int count, buf *out);

/* The same JSON as the installed list, at path: 0, or -1 when it cannot be written */
int mods_write_installed(const char *path, const mod_info *mods, int count);

/* The platform the mods are installed for, as mods.json says in "platform" (one of mod.json's "platforms"), so the game's
 * scripts know it where they can't tell themselves (RPCS3 and OpenEgg run the PS3's scripts). Also what the server's list is asked for. */
#ifdef SOUNDSHAPER_PS3
#define MODS_PLATFORM "ps3"
#elif defined(SOUNDSHAPER_PS4)
#define MODS_PLATFORM "ps4"
#else
#define MODS_PLATFORM "psvita"
#endif

/* What made the mods.json, as it says in "generated_by": the app and its version (CMake gives it; a build without, just the app) */
#ifdef SOUNDSHAPER_VERSION
#define MODS_GENERATOR "SoundShaper " SOUNDSHAPER_VERSION
#else
#define MODS_GENERATOR "SoundShaper"
#endif

/* What a mod has at its top to say what it is, and the file the build adds to the archive for the game to read */
#define MODS_INFO_NAME "mod.json"
/* A mod's notes for people, at its top, in any case: not put in the archive */
#define MODS_README_NAME "README.md"
#define MODS_LIST_NAME "mods.json"

/* What a build made: mods applied, and those that were not, as they could not be */
typedef struct
{
    int applied, failed, files;
} mods_result;

/*
 * The enabled mods applied to the game's archives, written to out_path, and each mod's applied set. They are applied in the order of
 * their folders, except that a mod comes after the mods it needs, and is not applied when one of those is not. With only_changes, an
 * archive of just the files the mods change, for the game to read after its own (named as the game's archives name them); without, the patch
 * archive whole, with them in it. Files only the base archive has are taken from it (base may be null). The archive also holds
 * mods.json, listing the mods applied. When nothing is to change, nothing is written and result->files is 0: the game is to have its
 * own archives.
 */
int mods_build(const char *root, mod_info *mods, int count, const psarc *base, const psarc *patch, const char *out_path, int only_changes,
               mods_result *result, log_fn log, void *log_ctx, char *err, size_t err_len);

/* What a build adds to the archive it writes, so that it is never taken for the game's own */
#define MODS_MARKER "soundshaper.txt"

/*
 * SoundShaper's start screen (a PNG), in an archive of its own that goes over the mods' one, made like patch. The game shows it itself:
 * the archive also has its Main.gm, as the mods at mods_path left it, changed to show it after its own ones; when that can't be
 * changed, nothing is written. It has no mods.json: it is no mod, and over the mods' archive its list would hide theirs from the game.
 * base may be null.
 */
#ifdef SOUNDSHAPER_PS4
/* Not soundshaper.png: the plugin 1.1.0 and the payload 1.1 show that one themselves, before the game's own, and it would be there twice */
#define MODS_START_SCREEN_FILE "soundshaper_start.png"
#else
#define MODS_START_SCREEN_FILE "soundshaper.png"
#endif
#if defined(SOUNDSHAPER_PS3) || defined(SOUNDSHAPER_PS4)
#define MODS_START_SCREEN "PS3_Platformer/images/loadingScreens/" MODS_START_SCREEN_FILE
#else
#define MODS_START_SCREEN "Platformer/images/loadingScreens/" MODS_START_SCREEN_FILE
#endif
int mods_write_start_screen(const psarc *base, const psarc *patch, const char *mods_path, const char *out_path, const void *png, size_t len,
                            char *err, size_t err_len);

#endif