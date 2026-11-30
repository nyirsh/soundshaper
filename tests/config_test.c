/*
 * The server's config file (server.h's server_load_config), on this machine: made with the default when it is missing, read back, a
 * bare host taken as HTTPS with its trailing '/' gone, and a file that can't be read left as it is with the default kept.
 *   config_test <scratch folder>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "server.h"

static int failures;

static void expect(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    failures += !ok;
}

static void write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f || fputs(text, f) < 0) {
        fprintf(stderr, "%s could not be written\n", path);
        exit(2);
    }
    fclose(f);
}

static char *read_text(const char *path)
{
    static char text[1024];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = 0;
    fclose(f);
    return text;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <scratch folder>\n", argv[0]);
        return 2;
    }
    char path[512];
    snprintf(path, sizeof(path), "%s/sub/config.json", argv[1]);
    remove(path);

    expect(server_load_config(path) == 0 && strcmp(server_url, SERVER_DEFAULT_URL) == 0, "missing: the default");
    char *made = read_text(path);
    expect(made && strstr(made, "\"server\": \"" SERVER_DEFAULT_URL "\""), "missing: made with the default");
    expect(server_load_config(path) == 0 && strcmp(server_url, SERVER_DEFAULT_URL) == 0, "made: read back");

    write_text(path, "{\"other\": [1, {\"server\": \"no\"}], \"server\": \" example.org/ \"}");
    expect(server_load_config(path) == 0 && strcmp(server_url, "https://example.org") == 0, "a bare host: HTTPS, trimmed");

    write_text(path, "{\"server\": \"http://localhost:8080/\"}");
    expect(server_load_config(path) == 0 && strcmp(server_url, "http://localhost:8080") == 0, "plain HTTP and a port kept");

    write_text(path, "not JSON");
    snprintf(server_url, sizeof(server_url), "%s", SERVER_DEFAULT_URL);
    expect(server_load_config(path) < 0 && strcmp(server_url, SERVER_DEFAULT_URL) == 0, "not JSON: the default");
    made = read_text(path);
    expect(made && strcmp(made, "not JSON") == 0, "not JSON: left as it is");

    write_text(path, "{\"server\": \"\"}");
    expect(server_load_config(path) < 0 && strcmp(server_url, SERVER_DEFAULT_URL) == 0, "empty: the default");

    printf("%s\n", failures ? "Some tests failed." : "All passed.");
    return failures ? 1 : 0;
}
