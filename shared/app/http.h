#ifndef SOUNDSHAPER_HTTP_H
#define SOUNDSHAPER_HTTP_H

#include <stddef.h>

#include "common.h"

/*
 * GETs from the server (server.h's server_url, from config.json), with the console's own HTTP library: psv/src/http_vita.c and
 * ps3/src/http_ps3.c.
 *
 * The consoles' certificates are years old and do not know the ones servers use now, so HTTPS is used without checking the server's
 * certificate; and when HTTPS cannot be made to work at all, plain HTTP, which the server answers too. A download is still checked
 * against the size and SHA-256 the server's list gives it (see server_install_zip), which catches a download that broke on the way.
 */

/* Loads the network's modules, once, and says whether the console is online: 0, or -1 with err saying why not */
int http_init(char *err, size_t err_len);

/* How much of a download has come, of how much (-1 when the server does not say) */
typedef void (*http_progress)(void *ctx, long long got, long long total);

/*
 * GET path (from the server's root, "/api/v1/mods") into out. *status is the HTTP status (an answer that is not 2xx is still read, as
 * the API says what went wrong in it). 0, or -1 with err saying why nothing could be read. progress may be null.
 */
int http_get(const char *path, buf *out, int *status, http_progress progress, void *ctx, char *err, size_t err_len);

#endif
