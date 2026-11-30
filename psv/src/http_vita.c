#include "http.h"

#include <psp2/libssl.h>
#include <psp2/net/http.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>

#include <stdio.h>
#include <string.h>

#include "server.h"

#define USER_AGENT "SoundShaper"
#define NET_MEMORY (1024 * 1024)
#define TIMEOUT (15 * 1000 * 1000) /* microseconds: to find, reach, and hear from the server */

static int ready;
/* Once HTTPS failed to connect, plain HTTP for the rest of the session */
static int plain;
static char net_memory[NET_MEMORY];

int http_init(char *err, size_t err_len)
{
    if (!ready) {
        sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
        SceNetInitParam param = {net_memory, sizeof(net_memory), 0};
        int r = sceNetInit(&param);
        /* Already, by an earlier call that failed further on */
        if (r < 0 && (unsigned)r != 0x80410110u /* SCE_NET_ERROR_EBUSY */) {
            snprintf(err, err_len, "The network could not be started (0x%08X).", (unsigned)r);
            return -1;
        }
        sceNetCtlInit();
        sceSysmoduleLoadModule(SCE_SYSMODULE_HTTP);
        sceSysmoduleLoadModule(SCE_SYSMODULE_SSL);
        sceSysmoduleLoadModule(SCE_SYSMODULE_HTTPS);
        sceSslInit(300 * 1024);
        r = sceHttpInit(256 * 1024);
        if (r < 0 && (unsigned)r != SCE_HTTP_ERROR_ALREADY_INITED) {
            snprintf(err, err_len, "HTTP could not be started (0x%08X).", (unsigned)r);
            return -1;
        }
        /* The Vita does not know the certificates of servers now (see http.h) */
        sceHttpsDisableOption(SCE_HTTPS_FLAG_SERVER_VERIFY);
        ready = 1;
    }
    int state = 0;
    if (sceNetCtlInetGetState(&state) < 0 || state != SCE_NETCTL_STATE_CONNECTED) {
        snprintf(err, err_len, "Not connected to the internet: connect to Wi-Fi in Settings, then try again.");
        return -1;
    }
    return 0;
}

/* One GET of url: 0; -2 when it could not connect at all (so another scheme may work); -1 when it failed after that */
static int get(const char *url, buf *out, int *status, http_progress progress, void *ctx, char *err, size_t err_len)
{
    int result = -1, tpl = -1, conn = -1, req = -1;
    out->len = 0;
    tpl = sceHttpCreateTemplate(USER_AGENT, SCE_HTTP_VERSION_1_1, SCE_TRUE);
    if (tpl < 0) {
        snprintf(err, err_len, "HTTP failed (0x%08X).", (unsigned)tpl);
        goto done;
    }
    sceHttpSetResolveTimeOut(tpl, TIMEOUT);
    sceHttpSetConnectTimeOut(tpl, TIMEOUT);
    sceHttpSetRecvTimeOut(tpl, TIMEOUT);
    conn = sceHttpCreateConnectionWithURL(tpl, url, SCE_TRUE);
    if (conn < 0) {
        snprintf(err, err_len, "Could not connect to the server (0x%08X).", (unsigned)conn);
        goto done;
    }
    req = sceHttpCreateRequestWithURL(conn, SCE_HTTP_METHOD_GET, url, 0);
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
    if (sceHttpGetStatusCode(req, status) < 0) *status = 0;
    unsigned long long length = 0;
    long long total = sceHttpGetResponseContentLength(req, &length) >= 0 ? (long long)length : -1;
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
        snprintf(url, sizeof(url), "%s%s", SERVER_URL, path);
        int r = get(url, out, status, progress, ctx, err, err_len);
        /* Not even connected: the Vita's HTTPS may not manage the server's, so plain HTTP, from now on */
        if (r != -2 || strncmp(SERVER_URL, "https://", 8) != 0) return r == 0 ? 0 : -1;
        plain = 1;
    }
    const char *host = strncmp(SERVER_URL, "https://", 8) == 0 ? SERVER_URL + 8 : SERVER_URL;
    snprintf(url, sizeof(url), "%s%s%s", strncmp(host, "http://", 7) == 0 ? "" : "http://", host, path);
    return get(url, out, status, progress, ctx, err, err_len) == 0 ? 0 : -1;
}
