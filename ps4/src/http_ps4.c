#include "http.h"

#include <stdbool.h>

#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>

#include <stdio.h>
#include <string.h>

#include "server.h"

/* In libSceNetCtl, but not in OpenOrbis' header */
int32_t sceNetCtlInit(void);
int32_t sceNetCtlGetState(int32_t *state);
#define NETCTL_STATE_IP_OBTAINED 3

#define USER_AGENT "SoundShaper"
#define TIMEOUT (15 * 1000 * 1000) /* microseconds: to find, reach, and hear from the server */

static int ready, http;
/* Once HTTPS failed to connect, plain HTTP for the rest of the session */
static int plain;

static int32_t accept_certificate(int32_t ssl, uint32_t error, void *const certificates[], int32_t count, void *ctx)
{
    (void)ssl, (void)error, (void)certificates, (void)count, (void)ctx;
    return 1;
}

int http_init(char *err, size_t err_len)
{
    /* What is started stays so, for a call after one that failed further on */
    static int pool = -1, ssl = -1;
    if (!ready) {
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NETCTL);
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
        sceNetInit();
        sceNetCtlInit();
        if (pool < 0) pool = sceNetPoolCreate("soundshaper", 64 * 1024, 0);
        if (pool < 0) {
            snprintf(err, err_len, "The network could not be started (0x%08X).", (unsigned)pool);
            return -1;
        }
        if (ssl < 0) ssl = sceSslInit(304 * 1024);
        http = ssl < 0 ? ssl : sceHttpInit(pool, ssl, 256 * 1024);
        if (http < 0) {
            snprintf(err, err_len, "HTTP could not be started (0x%08X).", (unsigned)http);
            return -1;
        }
        ready = 1;
    }
    int32_t state = 0;
    if (sceNetCtlGetState(&state) < 0 || state != NETCTL_STATE_IP_OBTAINED) {
        snprintf(err, err_len, "Not connected to a network: connect in Settings, then try again.");
        return -1;
    }
    return 0;
}

/* One GET of url: 0; -2 when it could not connect at all (so another scheme may work); -1 when it failed after that */
static int get(const char *url, buf *out, int *status, http_progress progress, void *ctx, char *err, size_t err_len)
{
    int result = -1, tpl = -1, conn = -1, req = -1;
    out->len = 0;
    tpl = sceHttpCreateTemplate(http, USER_AGENT, ORBIS_HTTP_VERSION_1_1, 1);
    if (tpl < 0) {
        snprintf(err, err_len, "HTTP failed (0x%08X).", (unsigned)tpl);
        goto done;
    }
    /* Servers' certificates are not checked, as on the other consoles (see http.h) */
    sceHttpsSetSslCallback(tpl, accept_certificate, 0);
    sceHttpSetResolveTimeOut(tpl, TIMEOUT);
    sceHttpSetConnectTimeOut(tpl, TIMEOUT);
    sceHttpSetRecvTimeOut(tpl, TIMEOUT);
    conn = sceHttpCreateConnectionWithURL(tpl, url, 1);
    if (conn < 0) {
        snprintf(err, err_len, "Could not connect to the server (0x%08X).", (unsigned)conn);
        goto done;
    }
    req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, url, 0);
    if (req < 0) {
        snprintf(err, err_len, "HTTP failed (0x%08X).", (unsigned)req);
        goto done;
    }
    int r = sceHttpSendRequest(req, NULL, 0);
    if (r < 0) {
        snprintf(err, err_len, "Could not reach the server (0x%08X).", (unsigned)r);
        result = -2;
        goto done;
    }
    int32_t code = 0;
    *status = sceHttpGetStatusCode(req, &code) < 0 ? 0 : code;
    int32_t known = ORBIS_HTTP_CONTENTLEN_NOT_FOUND;
    size_t length = 0;
    long long total = sceHttpGetResponseContentLength(req, &known, &length) >= 0 && known == ORBIS_HTTP_CONTENTLEN_EXIST ? (long long)length : -1;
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
