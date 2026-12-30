/*
 * What is in a folder, on the PS5. An app started this way may not use opendir in /data: it answers EPERM (seen on firmware 10.01), while
 * opening the folder as a file and reading its entries works. So there are three ways here, each tried when the one before it finds
 * nothing. Every folder has "." and ".." in it, so nothing at all is a failure too. The log says which way works, and what the others
 * answered.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ps5.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

typedef int (*name_fn)(const char *name, void *ctx);

/* Each returns how many names there were, or -1 with errno (and at, the step that failed) */
static int by_opendir(const char *path, name_fn on, void *ctx, const char **at)
{
    *at = "opendir";
    errno = 0;
    DIR *dir = opendir(path);
    if (!dir)
        return -1;
    *at = "readdir";
    int count = 0;
    for (struct dirent *d; (d = readdir(dir)); count++)
        if (on(d->d_name, ctx) < 0)
            break;
    int error = errno;
    closedir(dir);
    errno = error;
    return count;
}

static int by_getdents(const char *path, int flags, name_fn on, void *ctx, const char **at)
{
    static _Alignas(16) char block[65536];
    *at = "open";
    errno = 0;
    int fd = open(path, flags);
    if (fd < 0)
        return -1;
    *at = "getdents";
    int count = 0, size, full = 0;
    while (!full && (size = getdents(fd, block, sizeof(block))) > 0)
        for (int p = 0; !full && p + 8 < size;)
        {
            const struct dirent *d = (const struct dirent *)(block + p);
            if (d->d_reclen < 8 || p + d->d_reclen > size)
                break;
            p += d->d_reclen;
            if (!d->d_fileno || !d->d_namlen)
                continue;
            count++;
            full = on(d->d_name, ctx) < 0;
        }
    int error = errno;
    close(fd);
    errno = error;
    return count ? count : size < 0 ? -1 : 0;
}

int ps5_each_name(const char *path, name_fn on, void *ctx)
{
    static unsigned said; /* a bit for each way that has been in the log */
    for (int way = 0; way < 3; way++)
    {
        const char *at = "";
        int count = way == 0 ? by_opendir(path, on, ctx, &at)
                             : by_getdents(path, way == 1 ? O_RDONLY : O_RDONLY | O_DIRECTORY, on, ctx, &at);
        if (count > 0)
        {
            if (!(said & 8))
                ps5_log("folders are listed by way %d (%s: %d names)", way + 1, path, count);
            said |= 8;
            return 0;
        }
        /* A folder that is not there is no news */
        if (errno == ENOENT)
            break;
        if (!(said & 1u << way))
            ps5_log("%s not listed by way %d: %s, %d, error %d", path, way + 1, at, count, errno);
        said |= 1u << way;
    }
    return -1;
}
