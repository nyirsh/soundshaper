#include "json.h"

#include <string.h>

void json_init(json_cursor *c, const char *text, size_t len)
{
    c->p = text;
    c->end = text + len;
    /* A byte order mark, as some editors on Windows write at the start of a file */
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) c->p += 3;
}

static void skip_ws(json_cursor *c)
{
    while (c->p < c->end && (*c->p == ' ' || *c->p == '\t' || *c->p == '\r' || *c->p == '\n')) c->p++;
}

char json_peek(json_cursor *c)
{
    skip_ws(c);
    return c->p < c->end ? *c->p : 0;
}

int json_expect(json_cursor *c, char ch)
{
    skip_ws(c);
    if (c->p >= c->end || *c->p != ch) return -1;
    c->p++;
    return 0;
}

static int hex4(const char *p, unsigned *out)
{
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char h = p[i];
        v <<= 4;
        if (h >= '0' && h <= '9') v |= (unsigned)(h - '0');
        else if (h >= 'a' && h <= 'f') v |= (unsigned)(h - 'a' + 10);
        else if (h >= 'A' && h <= 'F') v |= (unsigned)(h - 'A' + 10);
        else return -1;
    }
    *out = v;
    return 0;
}

static size_t encode_utf8(unsigned cp, char *out)
{
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

int json_string(json_cursor *c, char *out, size_t cap)
{
    if (json_peek(c) != '"') return -1;
    c->p++;
    size_t n = 0;
    int full = 0; /* once a character did not fit, nothing more is added */
    if (out && cap) out[0] = 0;

    while (c->p < c->end) {
        unsigned char ch = (unsigned char)*c->p++;
        char piece[4];
        size_t len;
        if (ch == '"') {
            if (out && cap) out[n] = 0;
            return 0;
        }
        if (ch < 0x20) return -1;
        if (ch == '\\') {
            if (c->p >= c->end) return -1;
            char e = *c->p++;
            unsigned cp;
            switch (e) {
            case '"': cp = '"'; break;
            case '\\': cp = '\\'; break;
            case '/': cp = '/'; break;
            case 'b': cp = '\b'; break;
            case 'f': cp = '\f'; break;
            case 'n': cp = '\n'; break;
            case 'r': cp = '\r'; break;
            case 't': cp = '\t'; break;
            case 'u':
                if (c->end - c->p < 4 || hex4(c->p, &cp) < 0) return -1;
                c->p += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    unsigned low;
                    if (c->end - c->p >= 6 && c->p[0] == '\\' && c->p[1] == 'u' && hex4(c->p + 2, &low) == 0 && low >= 0xDC00 &&
                        low <= 0xDFFF) {
                        c->p += 6;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    } else {
                        cp = 0xFFFD;
                    }
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    cp = 0xFFFD;
                }
                break;
            default: return -1;
            }
            len = encode_utf8(cp, piece);
        } else if (ch < 0x80) {
            piece[0] = (char)ch;
            len = 1;
        } else {
            /* A character written as UTF-8 itself: its bytes go together, so a cut never lands inside one */
            size_t want = ch >= 0xF0 ? 4 : ch >= 0xE0 ? 3 : ch >= 0xC0 ? 2 : 1;
            piece[0] = (char)ch;
            len = 1;
            while (len < want && c->p < c->end && ((unsigned char)*c->p & 0xC0) == 0x80) piece[len++] = *c->p++;
        }
        if (!out || !cap || full) continue;
        if (n + len + 1 > cap) { full = 1; continue; }
        memcpy(out + n, piece, len);
        n += len;
    }
    return -1;
}

int json_number(json_cursor *c, char *out, size_t cap)
{
    skip_ws(c);
    const char *start = c->p, *p = c->p;
    if (p < c->end && *p == '-') p++;
    if (p >= c->end || *p < '0' || *p > '9') return -1;
    if (*p == '0') p++;
    else while (p < c->end && *p >= '0' && *p <= '9') p++;
    if (p < c->end && *p == '.') {
        p++;
        if (p >= c->end || *p < '0' || *p > '9') return -1;
        while (p < c->end && *p >= '0' && *p <= '9') p++;
    }
    if (p < c->end && (*p == 'e' || *p == 'E')) {
        p++;
        if (p < c->end && (*p == '+' || *p == '-')) p++;
        if (p >= c->end || *p < '0' || *p > '9') return -1;
        while (p < c->end && *p >= '0' && *p <= '9') p++;
    }
    size_t len = (size_t)(p - start);
    if (out) {
        if (len + 1 > cap) return -1;
        memcpy(out, start, len);
        out[len] = 0;
    }
    c->p = p;
    return 0;
}

static int literal(json_cursor *c, const char *word)
{
    size_t n = strlen(word);
    if ((size_t)(c->end - c->p) < n || strncmp(c->p, word, n) != 0) return -1;
    c->p += n;
    return 0;
}

static int skip_value(json_cursor *c, int depth)
{
    if (depth > 32) return -1;
    switch (json_peek(c)) {
    case '"': return json_string(c, 0, 0);
    case 't': return literal(c, "true");
    case 'f': return literal(c, "false");
    case 'n': return literal(c, "null");
    case '{':
        c->p++;
        if (json_peek(c) == '}') { c->p++; return 0; }
        for (;;) {
            if (json_string(c, 0, 0) < 0 || json_expect(c, ':') < 0 || skip_value(c, depth + 1) < 0) return -1;
            char next = json_peek(c);
            if (!next) return -1;
            c->p++;
            if (next == '}') return 0;
            if (next != ',') return -1;
        }
    case '[':
        c->p++;
        if (json_peek(c) == ']') { c->p++; return 0; }
        for (;;) {
            if (skip_value(c, depth + 1) < 0) return -1;
            char next = json_peek(c);
            if (!next) return -1;
            c->p++;
            if (next == ']') return 0;
            if (next != ',') return -1;
        }
    default: return json_number(c, 0, 0);
    }
}

int json_skip_value(json_cursor *c)
{
    return skip_value(c, 0);
}
