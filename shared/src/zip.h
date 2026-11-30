#ifndef SOUNDSHAPER_ZIP_H
#define SOUNDSHAPER_ZIP_H

#include <stddef.h>

/*
 * A mod's zip, as the server takes them, unpacked into the folder dest (made when it is missing): the folder that has mod.json,
 * which is the zip's top or, when every file is in one folder, that folder. Only stored and deflated files, and no zip64, which mods
 * never need. Paths that would leave dest are refused, and each file is checked against its CRC. 0, or -1 with err saying why (dest may
 * then have part of the mod).
 */
int zip_extract_mod(const void *data, size_t len, const char *dest, char *err, size_t err_len);

#endif
