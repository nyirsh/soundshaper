/*
 * The PS5's system functions the app uses, declared here as the SDK has them in its libraries but not in its headers.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef SOUNDSHAPER_PS5_H
#define SOUNDSHAPER_PS5_H

#include <stddef.h>
#include <stdint.h>

/* ---- The kernel ---- */
int sceKernelDebugOutText(int channel, const char *text);
int sceKernelSendNotificationRequest(uint32_t device, void *request, size_t size, int blocking);
size_t sceKernelGetDirectMemorySize(void);
int sceKernelAllocateDirectMemory(int64_t start, int64_t end, size_t length, size_t alignment, int type, int64_t *physical);
int sceKernelMapDirectMemory(void **address, size_t length, int protection, int flags, int64_t physical, size_t alignment);

/* ---- A pool of memory of the app's own ---- */
void *sceLibcMspaceCreate(const char *name, void *base, size_t capacity, unsigned flags);
void *sceLibcMspaceMalloc(void *space, size_t size);
void *sceLibcMspaceCalloc(void *space, size_t count, size_t size);
void *sceLibcMspaceRealloc(void *space, void *address, size_t size);
int sceLibcMspaceFree(void *space, void *address);

/* ---- The user and the pad ---- */
int sceSystemServiceHideSplashScreen(void);
int sceUserServiceInitialize(void *param);
int sceUserServiceGetInitialUser(int *user);
int scePadInit(void);
int scePadOpen(int user, int type, int index, const void *param);
int scePadRead(int pad, void *records, int count);

/* ---- The screen ---- */
int sceVideoOutOpen(int user, int bus, int index, const void *param);
int sceVideoOutSetFlipRate(int video, int rate);
int sceVideoOutSubmitFlip(int video, int buffer, unsigned mode, int64_t argument);
int sceVideoOutIsFlipPending(int video);
int sceVideoOutWaitVblank(int video);
void sceVideoOutSetBufferAttribute2(void *attribute, uint64_t format, uint32_t tiling, uint32_t width, uint32_t height, uint64_t option,
                                    uint32_t dcc, uint64_t dcc_clear);
int sceVideoOutRegisterBuffers2(int video, int set, int first, void *buffers, int count, void *attribute, int category, void *option);

/* ---- HTTP ---- */
int sceNetPoolCreate(const char *name, int size, int flags);
int sceSslInit(size_t pool);
int sceHttpInit(int net_pool, int ssl, size_t pool);
int sceHttpCreateTemplate(int http, const char *agent, int version, int proxy);
int sceHttpDeleteTemplate(int id);
int sceHttpsSetSslCallback(int id, int (*callback)(int ssl, unsigned error, void *const certificates[], int count, void *ctx), void *ctx);
int sceHttpSetResolveTimeOut(int id, unsigned microseconds);
int sceHttpSetConnectTimeOut(int id, unsigned microseconds);
int sceHttpSetSendTimeOut(int id, unsigned microseconds);
int sceHttpSetRecvTimeOut(int id, unsigned microseconds);
int sceHttpCreateConnectionWithURL(int id, const char *url, int keep_alive);
int sceHttpDeleteConnection(int id);
int sceHttpCreateRequestWithURL(int id, int method, const char *url, uint64_t length);
int sceHttpDeleteRequest(int id);
int sceHttpSendRequest(int id, const void *data, size_t size);
int sceHttpGetStatusCode(int id, int *status);
int sceHttpGetResponseContentLength(int id, int *known, uint64_t *length);
int sceHttpReadData(int id, void *data, size_t size);

/* A line in the console's log (klog), after "[SoundShaper] " */
void ps5_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

#endif
