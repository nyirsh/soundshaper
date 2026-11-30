#ifndef SOUNDSHAPER_JSON_H
#define SOUNDSHAPER_JSON_H

#include <stddef.h>

/* A minimal JSON reader: just what mod.json and mods.json need. A cursor walks the text; every call moves it past what it reads. */
typedef struct {
    const char *p, *end;
} json_cursor;

void json_init(json_cursor *c, const char *text, size_t len);

/* The next character that is not white space, without moving past it; 0 at the end */
char json_peek(json_cursor *c);

/* Skips white space, then that character: 0, or -1 when something else is there */
int json_expect(json_cursor *c, char ch);

/*
 * A string, its escapes decoded, as UTF-8 into out (NUL-terminated; cut at a whole character when it does not fit). out may be null
 * to just skip the string. 0, or -1 when there is no well-formed string.
 */
int json_string(json_cursor *c, char *out, size_t cap);

/* A number, as it is written, into out (null to just skip it): 0, or -1 when it is not a JSON number or does not fit */
int json_number(json_cursor *c, char *out, size_t cap);

/* Any value, skipped: 0, or -1 when it is not well-formed */
int json_skip_value(json_cursor *c);

#endif
