/*
 * The app's memory on the PS5: a pool of its own, as the system's own malloc is not made for more than small things in an app started
 * this way. What the system's functions allocate for themselves still comes from theirs, so nothing they return may be freed here:
 * strdup is the only one of those the app uses, and it is here too.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ps5.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#define POOL_SIZE (256u * 1024 * 1024)

static void *pool;

/* The app has one thread, so the first call making the pool is enough */
static void *space(void)
{
    if (!pool)
    {
        void *memory = mmap(0, POOL_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (memory == MAP_FAILED || !(pool = sceLibcMspaceCreate("soundshaper", memory, POOL_SIZE, 0)))
        {
            ps5_log("no memory (%d)", errno);
            abort();
        }
    }
    return pool;
}

void *malloc(size_t size) { return sceLibcMspaceMalloc(space(), size ? size : 1); }

void *calloc(size_t count, size_t size)
{
    return count && size ? sceLibcMspaceCalloc(space(), count, size) : sceLibcMspaceCalloc(space(), 1, 1);
}

void *realloc(void *address, size_t size)
{
    return address ? sceLibcMspaceRealloc(space(), address, size ? size : 1) : malloc(size);
}

void free(void *address)
{
    if (address)
        sceLibcMspaceFree(space(), address);
}

char *strdup(const char *s)
{
    size_t size = strlen(s) + 1;
    char *copy = malloc(size);
    return copy ? memcpy(copy, s, size) : 0;
}
