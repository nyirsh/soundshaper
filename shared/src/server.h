#ifndef SOUNDSHAPER_SERVER_H
#define SOUNDSHAPER_SERVER_H

#include <stddef.h>

#include "mods.h"

/*
 * The mod repository of a Sound Shapes server (soundshapesserver: gitlab.com/soundshaper/soundshapesserver), as its API describes it
 * at /api/v1/openapi.json. Anybody can list and download the mods a moderator approved, so nothing here logs in. This is the part that
 * does not need the Vita: what the API's answers say, and putting a downloaded mod in the mods folder. http.h gets them.
 */

/* The official server */
#define SERVER_URL "https://sound.ture.fish"
#define SERVER_API "/api/v1"
/* The most mods the server gives in one page */
#define SERVER_PAGE_SIZE 100

/* A mod on the server, at its latest version: ApiModBriefResponse */
typedef struct
{
    char id[64];          /* the server's own id for it, a UUID: what it is downloaded by ("id") */
    char mod_id[MOD_ID_LEN]; /* the id in its mod.json ("modId"), which mods are told apart and depended on by */
    char name[128];
    char version[32];     /* as the server writes the number */
    char author[128];
    char description[1024];
    char category[64];
    unsigned platforms;   /* MOD_PLATFORM_* bits */
    char dependencies[MOD_MAX_DEPENDENCIES][MOD_ID_LEN]; /* the modIds of the mods it needs */
    int dependency_count;
    char repository_url[MOD_URL_LEN];
    char uploader[64];    /* the username of who uploaded it */
    long long file_size;  /* of its zip, in bytes */
    char sha256[65];      /* of its zip, in lower-case hex */
    int downloads;
    int screenshot_count; /* at mods/id/{id}/screenshots/0 and on */
} server_mod;

/*
 * A page of GET /api/v1/mods (an ApiModBriefResponseApiListResponse), its mods added to the end of *mods (*count of them, realloc'ed).
 * *next is the from of the next page, or -1 when this was the last. 0, or -1 with err saying why: what the server said was wrong, when
 * it answered with an error.
 */
int server_parse_mods(const char *json, size_t len, server_mod **mods, int *count, int *next, char *err, size_t err_len);

/* The changelog of the first version in GET mods/id/{id}/versions (newest first): 0, or -1 when it has none */
int server_parse_changelog(const char *json, size_t len, char *out, size_t cap);

/* What an error answer from the API says (its error's message), when it is one: 0, or -1 when it is not one */
int server_parse_error(const char *json, size_t len, char *out, size_t cap);

/* The server mod with that modId, or -1 */
int server_find(const server_mod *mods, int count, const char *mod_id);

/*
 * The folder in root that a downloaded mod goes into: the folder of the local mod that has its id already (valid or not), which it
 * replaces, as two mods with one id cannot be installed; else its modId, made safe for a folder name, with a number after it if a
 * folder has that name already.
 */
void server_folder_for(const char *root, const mod_info *local, int local_count, const char *mod_id, char *out, size_t out_len);

/*
 * A downloaded zip put in root/folder: checked against the size and SHA-256 the server gave it, unpacked to a folder of its own beside
 * it, and only then put in place of what folder had. 0, or -1 with err saying why, and folder as it was.
 */
int server_install_zip(const char *root, const char *folder, const void *zip, size_t len, long long size, const char *sha256,
                       char *err, size_t err_len);

#endif
