/*
 * GETs from the server on the PS3 (http.h), with Sony's libhttp and libssl, as the Vita's http_vita.c does with its own: HTTPS without
 * checking the server's certificate, and plain HTTP from then on when HTTPS cannot connect at all (the PS3's own TLS cannot reach most
 * servers now; with vitals installed, it can).
 */
#include "http.h"

#include <cell/http.h>
#include <cell/libnetctl.h>
#include <cell/ssl.h>
#include <cell/sysmodule.h>
#include <net/net.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "server.h"

#define USER_AGENT "SoundShaper"
#define SSL_POOL_SIZE (512 * 1024)
#define HTTP_POOL_SIZE (512 * 1024)
#define TIMEOUT (15 * 1000 * 1000) /* microseconds: to reach, and hear from the server */

static int network_ready, ready;
/* Once HTTPS failed to connect, plain HTTP for the rest of the session */
static int plain;
static void *ssl_pool, *http_pool;
static char *ca_list;

int http_init(char *err, size_t err_len)
{
    int r;
    if (!network_ready)
    {
        if ((r = cellSysmoduleLoadModule(CELL_SYSMODULE_NET)) < 0 || (r = netInitialize()) < 0 || (r = cellNetCtlInit()) < 0)
        {
            snprintf(err, err_len, "The network could not be started (0x%08X).", (unsigned)r);
            return -1;
        }
        network_ready = 1;
    }
    int state = 0;
    if (cellNetCtlGetState(&state) < 0 || state != CELL_NET_CTL_STATE_IPObtained)
    {
        snprintf(err, err_len, "Not connected to the internet.");
        return -1;
    }
    if (ready)
        return 0;
    if ((r = cellSysmoduleLoadModule(CELL_SYSMODULE_HTTP)) < 0 || (r = cellSysmoduleLoadModule(CELL_SYSMODULE_SSL)) < 0)
    {
        snprintf(err, err_len, "HTTP could not be started (0x%08X).", (unsigned)r);
        return -1;
    }
    if (!ssl_pool)
        ssl_pool = malloc(SSL_POOL_SIZE);
    if (!http_pool)
        http_pool = malloc(HTTP_POOL_SIZE);
    if (!ssl_pool || !http_pool)
    {
        snprintf(err, err_len, "Out of memory.");
        return -1;
    }
    if ((r = cellSslInit(ssl_pool, SSL_POOL_SIZE)) < 0)
    {
        snprintf(err, err_len, "SSL could not be started (0x%08X).", (unsigned)r);
        return -1;
    }
    if ((r = cellHttpInit(http_pool, HTTP_POOL_SIZE)) < 0)
    {
        cellSslEnd();
        snprintf(err, err_len, "HTTP could not be started (0x%08X).", (unsigned)r);
        return -1;
    }
    /* HTTPS needs a CA list to start, though the server's certificate is not checked (see certificate_check): the system's */
    uint64_t flags = (UINT64_C(1) << 59) - 1;
    size_t required = 0;
    if (cellSslCertificateLoader(flags, NULL, 0, &required) >= 0 && (ca_list = malloc(required + 1)) != NULL &&
        cellSslCertificateLoader(flags, ca_list, required + 1, &required) >= 0)
    {
        CellHttpsData list = {ca_list, required};
        if (cellHttpsInit(1, &list) < 0)
            plain = 1;
    }
    else
    {
        plain = 1;
    }
    ready = 1;
    return 0;
}

/* The server's certificate taken whatever it is: the PS3's certificates are years old (http.h) */
static int certificate_check(uint32_t verify_error, CellSslCert const certificates[], int count, const char *host, CellHttpSslId id,
                             void *argument)
{
    (void)verify_error, (void)certificates, (void)count, (void)host, (void)id, (void)argument;
    return 0;
}

/* "scheme://host[:port]" into its parts: 0, or -1 */
static int parse(const char *url, char *scheme, size_t scheme_size, char *host, size_t host_size, unsigned *port)
{
    const char *colon = strstr(url, "://");
    if (!colon || (size_t)(colon - url) >= scheme_size)
        return -1;
    memcpy(scheme, url, (size_t)(colon - url));
    scheme[colon - url] = 0;
    const char *start = colon + 3, *end = start;
    while (*end && *end != '/' && *end != ':')
        end++;
    if (end == start || (size_t)(end - start) >= host_size)
        return -1;
    memcpy(host, start, (size_t)(end - start));
    host[end - start] = 0;
    *port = strcmp(scheme, "https") == 0 ? 443 : 80;
    if (*end == ':')
    {
        *port = (unsigned)strtoul(end + 1, NULL, 10);
        if (*port == 0 || *port > 65535)
            return -1;
    }
    return 0;
}

/* One GET of path on the server at base: 0; -2 when it could not connect at all (so another scheme may work); -1 when it failed after */
static int get(const char *base, const char *path, buf *out, int *status, http_progress progress, void *ctx, char *err, size_t err_len)
{
    char scheme[8], host[256];
    unsigned port;
    out->len = 0;
    if (parse(base, scheme, sizeof(scheme), host, sizeof(host), &port) < 0)
    {
        snprintf(err, err_len, "The server's address is not one the app can use: %s", base);
        return -1;
    }
    int result = -1, r;
    CellHttpClientId client = 0;
    CellHttpTransId transaction = 0;
    if ((r = cellHttpCreateClient(&client)) < 0)
    {
        snprintf(err, err_len, "HTTP failed (0x%08X).", (unsigned)r);
        return -1;
    }
    cellHttpClientSetUserAgent(client, USER_AGENT);
    cellHttpClientSetKeepAlive(client, false);
    cellHttpClientSetAutoRedirect(client, true);
    cellHttpClientSetConnTimeout(client, TIMEOUT);
    cellHttpClientSetSendTimeout(client, TIMEOUT);
    cellHttpClientSetRecvTimeout(client, TIMEOUT);
    cellHttpClientSetSslCallback(client, certificate_check, NULL);
    CellHttpUri uri = {scheme, host, "", "", path, port, {0}};
    if ((r = cellHttpCreateTransaction(&transaction, client, CELL_HTTP_METHOD_GET, &uri)) < 0)
    {
        snprintf(err, err_len, "HTTP failed (0x%08X).", (unsigned)r);
        transaction = 0;
        goto done;
    }
    size_t sent = 0;
    if ((r = cellHttpSendRequest(transaction, NULL, 0, &sent)) < 0)
    {
        snprintf(err, err_len, "Could not reach the server (0x%08X).", (unsigned)r);
        result = -2;
        goto done;
    }
    int32_t code = 0;
    *status = cellHttpResponseGetStatusCode(transaction, &code) >= 0 ? code : 0;
    uint64_t length = 0;
    long long total = cellHttpResponseGetContentLength(transaction, &length) >= 0 ? (long long)length : -1;
    if (total > 64LL * 1024 * 1024)
    {
        snprintf(err, err_len, "The server's answer is too big.");
        goto done;
    }
    if (total > 0 && buf_reserve(out, (size_t)total) < 0)
    {
        snprintf(err, err_len, "Out of memory.");
        goto done;
    }
    static char chunk[16 * 1024];
    for (;;)
    {
        size_t received = 0;
        if ((r = cellHttpRecvResponse(transaction, chunk, sizeof(chunk), &received)) < 0)
        {
            snprintf(err, err_len, "The download broke off (0x%08X).", (unsigned)r);
            goto done;
        }
        if (received == 0)
            break;
        if (buf_append(out, chunk, received) < 0)
        {
            snprintf(err, err_len, "Out of memory.");
            goto done;
        }
        if (progress)
            progress(ctx, (long long)out->len, total);
    }
    /* Kept a string, for JSON */
    if (buf_append(out, "", 0) < 0)
    {
        snprintf(err, err_len, "Out of memory.");
        goto done;
    }
    result = 0;
done:
    if (transaction)
        cellHttpDestroyTransaction(transaction);
    cellHttpDestroyClient(client);
    return result;
}

int http_get(const char *path, buf *out, int *status, http_progress progress, void *ctx, char *err, size_t err_len)
{
    *status = 0;
    int https = strncmp(server_url, "https://", 8) == 0;
    if (!plain || !https)
    {
        int r = get(server_url, path, out, status, progress, ctx, err, err_len);
        /* Not even connected: the PS3's HTTPS may not manage the server's, so plain HTTP, from now on */
        if (r != -2 || !https)
            return r == 0 ? 0 : -1;
        plain = 1;
    }
    char base[sizeof(server_url) + 8];
    snprintf(base, sizeof(base), "http://%s", server_url + 8);
    return get(base, path, out, status, progress, ctx, err, err_len) == 0 ? 0 : -1;
}
