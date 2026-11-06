#ifndef SOUNDSHAPER_MD5_H
#define SOUNDSHAPER_MD5_H

#include <stddef.h>
#include <stdint.h>

/* MD5 (RFC 1321), which a PSARC's table of contents keys each file's path with */
void md5(const void *data, size_t len, uint8_t digest[16]);

#endif
