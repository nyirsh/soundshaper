/*
 * GETs on the PS5 (http.h), with SceHttp as on the PS4. Its modules are loaded with the app, and it is given the memory PS5 apps give it.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "http.h"

#include <stdio.h>
#include <string.h>

#include "ps5.h"
#include "server.h"

#define USER_AGENT "SoundShaper"
#define TIMEOUT (15 * 1000 * 1000) /* microseconds: to find, reach, and hear from the server */
#define NET_POOL (1024 * 1024)
#define SSL_POOL (2 * 1024 * 1024)
#define HTTP_POOL (4 * 1024 * 1024)
#define HTTP_VERSION_1_1 2
#define METHOD_GET 0
#define LENGTH_KNOWN 0

static int http = -1;
/* Once HTTPS failed to connect, plain HTTP for the rest of the session */
static int plain;

static int accept_certificate(int ssl, unsigned error, void *const certificates[], int count, void *ctx)
{
    (void)ssl, (void)error, (void)certificates, (void)count, (void)ctx;
    return 1;
}

int http_init(char *err, size_t err_len)
{
    /* What is started stays so, for a call after one that failed further on */
    static int pool = -1, ssl = -1;
    if (http >= 0) return 0;
    if (pool < 0) pool = sceNetPoolCreate("soundshaper", NET_POOL, 0);
    if (pool < 0) {
        snprintf(err, err_len, "The network could not be started (0x%08X).", (unsigned)pool);
        return -1;
    }
    if (ssl < 0) ssl = sceSslInit(SSL_POOL);
    http = ssl < 0 ? ssl : sceHttpInit(pool, ssl, HTTP_POOL);
    if (http < 0) {
        snprintf(err, err_len, "HTTP could not be started (0x%08X).", (unsigned)http);
        return -1;
    }
    return 0;
}

/* One GET of url: 0; -2 when it could not connect at all (so another scheme may work); -1 when it failed after that */
static int get(const char *url, buf *out, int *status, http_progress progress, void *ctx, char *err, size_t err_len)
{
    int result = -1, tpl = -1, conn = -1, req = -1;
    out->len = 0;
    tpl = sceHttpCreateTemplate(http, USER_AGENT, HTTP_VERSION_1_1, 1);
    if (tpl < 0) {
        snprintf(err, err_len, "HTTP failed (0x%08X).", (unsigned)tpl);
        goto done;
    }
    /* Servers' certificates are not checked, as on the other consoles (see http.h) */
    sceHttpsSetSslCallback(tpl, accept_certificate, 0);
    sceHttpSetResolveTimeOut(tpl, TIMEOUT);
    sceHttpSetConnectTimeOut(tpl, TIMEOUT);
    sceHttpSetSendTimeOut(tpl, TIMEOUT);
    sceHttpSetRecvTimeOut(tpl, TIMEOUT);
    conn = sceHttpCreateConnectionWithURL(tpl, url, 1);
    if (conn < 0) {
        snprintf(err, err_len, "Could not connect to the server (0x%08X).", (unsigned)conn);
        goto done;
    }
    req = sceHttpCreateRequestWithURL(conn, METHOD_GET, url, 0);
    if (req < 0) {
        snprintf(err, err_len, "HTTP failed (0x%08X).", (unsigned)req);
        goto done;
    }
    int r = sceHttpSendRequest(req, NULL, 0);
    if (r < 0) {
        snprintf(err, err_len, "Could not reach the server: is the PS5 online? (0x%08X)", (unsigned)r);
        ps5_log("%s: 0x%08X", url, (unsigned)r);
        result = -2;
        goto done;
    }
    int code = 0;
    *status = sceHttpGetStatusCode(req, &code) < 0 ? 0 : code;
    int known = -1;
    uint64_t length = 0;
    long long total = sceHttpGetResponseContentLength(req, &known, &length) >= 0 && known == LENGTH_KNOWN ? (long long)length : -1;
    if (total > 64LL * 1024 * 1024) {
        snprintf(err, err_len, "The server's answer is too big.");
        goto done;
    }
    if (total > 0 && buf_reserve(out, (size_t)total) < 0) {
        snprintf(err, err_len, "Out of memory.");
        goto done;
    }
    char chunk[16 * 1024];
    for (;;) {
        int n = sceHttpReadData(req, chunk, sizeof(chunk));
        if (n < 0) {
            snprintf(err, err_len, "The download broke off (0x%08X).", (unsigned)n);
            goto done;
        }
        if (n == 0) break;
        if (buf_append(out, chunk, (size_t)n) < 0) {
            snprintf(err, err_len, "Out of memory.");
            goto done;
        }
        if (progress) progress(ctx, (long long)out->len, total);
    }
    /* Kept a string, for JSON */
    if (buf_append(out, "", 0) < 0) {
        snprintf(err, err_len, "Out of memory.");
        goto done;
    }
    result = 0;
done:
    if (req >= 0) sceHttpDeleteRequest(req);
    if (conn >= 0) sceHttpDeleteConnection(conn);
    if (tpl >= 0) sceHttpDeleteTemplate(tpl);
    return result;
}

int http_get(const char *path, buf *out, int *status, http_progress progress, void *ctx, char *err, size_t err_len)
{
    char url[1024];
    *status = 0;
    if (!plain) {
        snprintf(url, sizeof(url), "%s%s", server_url, path);
        int r = get(url, out, status, progress, ctx, err, err_len);
        /* Not even connected: the console's HTTPS may not manage the server's, so plain HTTP, from now on */
        if (r != -2 || strncmp(server_url, "https://", 8) != 0) return r == 0 ? 0 : -1;
        plain = 1;
    }
    const char *host = strncmp(server_url, "https://", 8) == 0 ? server_url + 8 : server_url;
    snprintf(url, sizeof(url), "%s%s%s", strncmp(host, "http://", 7) == 0 ? "" : "http://", host, path);
    return get(url, out, status, progress, ctx, err, err_len) == 0 ? 0 : -1;
}
