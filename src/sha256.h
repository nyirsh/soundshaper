#ifndef SOUNDSHAPER_SHA256_H
#define SOUNDSHAPER_SHA256_H

#include <stddef.h>
#include <stdint.h>

/* SHA-256 (FIPS 180-4), which the server gives each mod's zip, so that a download can be checked */
void sha256(const void *data, size_t len, uint8_t digest[32]);

/* The same, as 64 lower-case hex digits and a NUL, as the server writes it */
void sha256_hex(const void *data, size_t len, char hex[65]);

#endif
