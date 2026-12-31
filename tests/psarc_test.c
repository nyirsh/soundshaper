/*
 * psarc_create makes an archive like the one given. The PS4 game's archives keep their files uncompressed and hash paths in capitals,
 * the other consoles' compress them and hash paths as written: a file written the wrong way is one the game does not find.
 *   psarc_test <folder to write in>
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "md5.h"
#include "mods.h"
#include "psarc.h"

static int failures;
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static void hash(const char *name, int capitals, uint8_t out[16])
{
    char copy[256];
    size_t n = strlen(name);
    for (size_t i = 0; i <= n; i++) copy[i] = capitals ? (char)toupper((unsigned char)name[i]) : name[i];
    md5(copy, n, out);
}

static void check(const char *path, int ps4)
{
    /* An archive of one file, as opened: 100 bytes, kept in 100 or in 40 */
    static char *names[] = {0, "Platformer/Main.gm"};
    psarc_entry entries[2] = {{.first_block = 0, .size = 18}, {.first_block = 1, .size = 100}};
    uint32_t sizes[2] = {18, ps4 ? 100 : 40};
    psarc like = {.block_size = 65536, .count = 2, .block_count = 2, .width = 2, .entries = entries, .block_sizes = sizes, .names = names};
    const uint8_t header[32] = {'P', 'S', 'A', 'R', 0, 1, 0, 4, 'z', 'l', 'i', 'b', 0, 0, 0, 0, 0, 0, 0, 30, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1};
    memcpy(like.header, header, 32);
    hash(names[1], ps4, entries[1].md5);

    /* One block and a bit, one file that is empty, and one of a whole block */
    char *big = malloc(70000);
    memset(big, 'a', 70000);
    psarc_change files[] = {{-1, "Platformer/New.gm", big, 70000}, {-1, "SoundShaper/empty.txt", "", 0}, {-1, "whole.gm", big, 65536}};
    char err[256] = "";
    psarc a;
    CHECK(psarc_create(&like, path, files, 3, 0, 0, err, sizeof(err)) == 0);
    if (psarc_open(&a, path, err, sizeof(err)) < 0) {
        printf("%s\n", err);
        failures++;
        free(big);
        return;
    }
    CHECK(a.count == 4);
    for (int i = 0; i < 3; i++) {
        uint8_t want[16];
        buf data = {0};
        int at = psarc_find(&a, files[i].name);
        CHECK(at == i + 1);
        hash(files[i].name, ps4, want);
        CHECK(memcmp(a.entries[i + 1].md5, want, 16) == 0);
        CHECK(psarc_read(&a, (uint32_t)(i + 1), &data, err, sizeof(err)) == 0);
        CHECK(data.len == files[i].len && memcmp(data.data, files[i].data, data.len) == 0);
        buf_free(&data);
    }
    /* 70000 bytes: plain, a whole block (0) and the rest; else both smaller */
    uint32_t first = a.block_sizes[a.entries[1].first_block], second = a.block_sizes[a.entries[1].first_block + 1];
    if (ps4) CHECK(first == 0 && second == 70000 - 65536);
    else CHECK(first > 0 && first < 1000 && second < 1000);
    psarc_close(&a);
    free(big);

    /*
     * The start screen's: the picture and what marks it as SoundShaper's, and no list of mods; and the game's Main.gm as the
     * mods left it, changed to show it. The archive at path stands for the mods' one.
     */
    static const char script[] = "// a mod's\r\n    this.stateIndex = 7;\r\n    this.states = {};\r\n\tif (this.stateIndex == 0) {\r\n\t    drawList.pushMatrix();\r\n\t}\r\n";
    char mods_path[1100];
    snprintf(mods_path, sizeof(mods_path), "%s.mods", path);
    psarc_change main_gm = {-1, "Main.gm", script, sizeof(script) - 1}, other = {-1, "Main.gm", "nothing to change", 17};
    CHECK(psarc_create(&like, mods_path, &main_gm, 1, 0, 0, err, sizeof(err)) == 0);
    if (mods_write_start_screen(0, &like, mods_path, path, "a picture", 9, err, sizeof(err)) < 0 || psarc_open(&a, path, err, sizeof(err)) < 0) {
        printf("%s\n", err);
        failures++;
        return;
    }
    buf picture = {0};
    CHECK(psarc_find(&a, MODS_MARKER) > 0 && psarc_find(&a, MODS_LIST_NAME) < 0);
    CHECK(psarc_find(&a, MODS_START_SCREEN) == 1 && psarc_read(&a, 1, &picture, err, sizeof(err)) == 0);
    CHECK(picture.len == 9 && memcmp(picture.data, "a picture", 9) == 0);
    buf_free(&picture);
    int at = psarc_find(&a, "Main.gm");
    CHECK(a.count == 4 && at > 0 && psarc_read(&a, (uint32_t)at, &picture, err, sizeof(err)) == 0 && buf_append(&picture, "", 1) == 0);
    CHECK(picture.data && strstr(picture.data, "// a mod's\r\n    this.stateIndex = 1;\r\n") && strstr(picture.data, "\"Platformer/images/loadingScreens/" MODS_START_SCREEN_FILE "\"") &&
          strstr(picture.data, "\r\n\t} else if (this.stateIndex == 0) {\r\n") && !strstr(picture.data, "= 7;"));
    buf_free(&picture);
    /* A Main.gm that can't be changed: no start screen, rather than half of it */
    CHECK(psarc_create(&like, mods_path, &other, 1, 0, 0, err, sizeof(err)) == 0);
    CHECK(mods_write_start_screen(0, &like, mods_path, path, "a picture", 9, err, sizeof(err)) < 0 && strstr(err, "Main.gm"));
    psarc_close(&a);
    remove(mods_path);
}

int main(int argc, char **argv)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/psarc_test.psarc", argc > 1 ? argv[1] : ".");
    check(path, 0);
    check(path, 1);
    remove(path);
    puts(failures ? "psarc_test: failed" : "psarc_test: all right");
    return failures != 0;
}
