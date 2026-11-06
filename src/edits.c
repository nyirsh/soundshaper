#include "edits.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_blank(char c) { return c == ' ' || c == '\t'; }

/* Takes off the lines at the start and the end of b that are empty or only spaces and tabs */
static void trim_blank_lines(buf *b)
{
    if (!b->data) return;
    size_t first = 0, i = 0;
    for (; i < b->len; i++) {
        if (b->data[i] == '\n') first = i + 1;
        else if (!is_blank(b->data[i])) break;
    }
    if (i == b->len) { b->len = 0; b->data[0] = 0; return; }

    size_t last = b->len;
    for (size_t j = b->len; j > first; j--) {
        char c = b->data[j - 1];
        if (c == '\n') last = j - 1;
        else if (!is_blank(c)) break;
    }
    memmove(b->data, b->data + first, last - first);
    b->len = last - first;
    b->data[b->len] = 0;
}

static char *copy_text(const buf *b)
{
    char *s = malloc(b->len + 1);
    if (!s) return 0;
    memcpy(s, b->data ? b->data : "", b->len);
    s[b->len] = 0;
    return s;
}

void edits_free(edit_list *list)
{
    for (int i = 0; i < list->count; i++) {
        free(list->items[i].find);
        free(list->items[i].text);
    }
    free(list->items);
    list->items = 0;
    list->count = 0;
}

static int starts_with(const char *line, size_t len, const char *what)
{
    size_t n = strlen(what);
    return len >= n && memcmp(line, what, n) == 0;
}

/* "@@ find", "@@ find any-indent" and the like: the kind, and whether any indent goes; -1 when it is not an opening marker */
static int opening(const char *line, size_t len, edit_kind *kind, int *any_indent)
{
    static const struct { const char *name; edit_kind kind; } opens[] = {
        { "@@ find", EDIT_REPLACE }, { "@@ after", EDIT_AFTER }, { "@@ before", EDIT_BEFORE },
    };
    for (unsigned i = 0; i < sizeof(opens) / sizeof(opens[0]); i++) {
        size_t n = strlen(opens[i].name);
        if (len == n && memcmp(line, opens[i].name, n) == 0) { *kind = opens[i].kind; *any_indent = 0; return 0; }
        if (len == n + 11 && memcmp(line, opens[i].name, n) == 0 && memcmp(line + n, " any-indent", 11) == 0) {
            *kind = opens[i].kind; *any_indent = 1; return 0;
        }
    }
    return -1;
}

int edits_parse(const char *source, size_t len, edit_list *list, char *err, size_t err_len)
{
    enum { OUTSIDE, FIND, TEXT } state = OUTSIDE;
    buf find = { 0 }, text = { 0 };
    edit current = { 0 };
    int find_lines = 0, text_lines = 0;
    list->items = 0;
    list->count = 0;

    size_t at = 0;
    for (int number = 1; at <= len; number++) {
        if (at == len && (len == 0 || source[len - 1] == '\n')) break;
        const char *line = source + at;
        const char *end = memchr(line, '\n', len - at);
        size_t n = end ? (size_t)(end - line) : len - at;
        at += n + 1;
        if (n && line[n - 1] == '\r') n--;

        if (state == OUTSIDE) {
            if (n == 0 || line[0] == '#') continue;
            if (opening(line, n, &current.kind, &current.any_indent) < 0) {
                snprintf(err, err_len, "line %d: expected \"@@ find\", \"@@ after\" or \"@@ before\"", number);
                goto fail;
            }
            current.line = number;
            find.len = text.len = 0;
            find_lines = text_lines = 0;
            state = FIND;
        } else if (state == FIND && starts_with(line, n, "@@ ")) {
            const char *expected = current.kind == EDIT_REPLACE ? "@@ replace" : "@@ insert";
            if (n != strlen(expected) || memcmp(line, expected, n) != 0) {
                snprintf(err, err_len, "line %d: expected \"%s\"", number, expected);
                goto fail;
            }
            trim_blank_lines(&find);
            if (find.len == 0) {
                snprintf(err, err_len, "line %d: the edit has nothing to find", current.line);
                goto fail;
            }
            state = TEXT;
        } else if (state == TEXT && starts_with(line, n, "@@ ")) {
            if (n != 6 || memcmp(line, "@@ end", 6) != 0) {
                snprintf(err, err_len, "line %d: expected \"@@ end\"", number);
                goto fail;
            }
            trim_blank_lines(&text);
            current.find = copy_text(&find);
            current.text = copy_text(&text);
            edit *items = realloc(list->items, (list->count + 1) * sizeof(edit));
            if (!current.find || !current.text || !items) {
                free(current.find); free(current.text);
                if (items) list->items = items;
                snprintf(err, err_len, "out of memory");
                goto fail;
            }
            list->items = items;
            list->items[list->count++] = current;
            memset(&current, 0, sizeof(current));
            state = OUTSIDE;
        } else {
            buf *b = state == FIND ? &find : &text;
            int *lines = state == FIND ? &find_lines : &text_lines;
            if ((*lines)++ && buf_append(b, "\n", 1) < 0) goto memory;
            if (buf_append(b, line, n) < 0) goto memory;
        }
    }
    if (state != OUTSIDE) {
        snprintf(err, err_len, "line %d: the edit is not ended with \"@@ end\"", current.line);
        goto fail;
    }
    if (list->count == 0) {
        snprintf(err, err_len, "there are no edits in it");
        goto fail;
    }
    buf_free(&find);
    buf_free(&text);
    return 0;
memory:
    snprintf(err, err_len, "out of memory");
fail:
    buf_free(&find);
    buf_free(&text);
    edits_free(list);
    return -1;
}

/*
 * Whether pattern is at file[at] with any indent: at the start of each line, spaces and tabs are skipped in both. The match ends at
 * *end.
 */
static int matches_any_indent(const char *file, size_t len, size_t at, const char *pattern, size_t *end)
{
    size_t i = at;
    const char *p = pattern;
    while (is_blank(*p)) p++;
    while (*p) {
        if (*p == '\n') {
            if (i >= len || file[i] != '\n') return 0;
            i++;
            p++;
            while (i < len && is_blank(file[i])) i++;
            while (is_blank(*p)) p++;
            continue;
        }
        if (i >= len || file[i] != *p) return 0;
        i++;
        p++;
    }
    *end = i;
    return 1;
}

/* Where the edit's text is in the file: 0, or -1 with why not */
static int locate(const buf *file, const edit *e, size_t *start, size_t *end, char *err, size_t err_len)
{
    int found = 0;
    size_t flen = strlen(e->find);
    if (!e->any_indent) {
        for (size_t i = 0; i + flen <= file->len; i++) {
            if (memcmp(file->data + i, e->find, flen) != 0) continue;
            if (found++ == 0) { *start = i; *end = i + flen; }
        }
    } else {
        /* Only from the start of a line, after its indent */
        for (size_t i = 0; i < file->len; i++) {
            if (i > 0 && file->data[i - 1] != '\n') continue;
            size_t s = i, e_end;
            while (s < file->len && is_blank(file->data[s])) s++;
            if (!matches_any_indent(file->data, file->len, s, e->find, &e_end)) continue;
            if (found++ == 0) { *start = s; *end = e_end; }
        }
    }
    if (found == 1) return 0;
    snprintf(err, err_len, found ? "the edit at line %d matches %d places, not one" : "the edit at line %d matches nothing", e->line, found);
    return -1;
}

/* text with \n made \r\n */
static int to_crlf(const char *text, size_t len, buf *out)
{
    out->len = 0;
    for (size_t i = 0; i < len; i++) {
        if (text[i] == '\n' && buf_append(out, "\r", 1) < 0) return -1;
        if (buf_append(out, text + i, 1) < 0) return -1;
    }
    if (!out->data) return buf_set(out, "", 0);
    return 0;
}

/* The indent (spaces and tabs) of the line at in file is on, as a string kept until the next call */
static const char *indent_of(const buf *file, size_t at)
{
    static char indent[256];
    size_t line = at < file->len ? at : file->len;
    while (line > 0 && file->data[line - 1] != '\n') line--;
    size_t n = 0;
    while (line + n < file->len && is_blank(file->data[line + n]) && n + 1 < sizeof(indent)) n++;
    memcpy(indent, file->data + line, n);
    indent[n] = 0;
    return indent;
}

/*
 * text, indented as the code it goes into. It is written relative to the text found, whose first line was written with base blanks
 * and is in the file with indent: each line keeps how much deeper than base it is, from indent. When bare_first, the first line has
 * no indent put on, as the file already has it. Lines of only spaces and tabs become empty.
 */
static int reindent(const char *text, size_t base, const char *indent, buf *out, int bare_first)
{
    out->len = 0;
    int first = 1;
    for (const char *line = text; ; first = 0) {
        const char *next = strchr(line, '\n');
        size_t len = next ? (size_t)(next - line) : strlen(line), n = 0;
        while (n < len && is_blank(line[n])) n++;
        if (!first && buf_append(out, "\n", 1) < 0) return -1;
        if (n < len) {
            size_t skip = first && bare_first ? n : (n < base ? n : base);
            if (!(first && bare_first) && buf_append(out, indent, strlen(indent)) < 0) return -1;
            if (buf_append(out, line + skip, len - skip) < 0) return -1;
        }
        if (!next) break;
        line = next + 1;
    }
    if (!out->data) return buf_set(out, "", 0);
    return 0;
}

/* How many spaces and tabs the first line of text starts with */
static size_t leading_blanks(const char *text)
{
    size_t n = 0;
    while (is_blank(text[n])) n++;
    return n;
}

static int splice(buf *file, size_t start, size_t end, const char *before, const char *text, const char *after)
{
    buf result = { 0 };
    if (buf_reserve(&result, file->len + strlen(before) + strlen(text) + strlen(after)) < 0) return -1;
    buf_append(&result, file->data, start);
    buf_append(&result, before, strlen(before));
    buf_append(&result, text, strlen(text));
    buf_append(&result, after, strlen(after));
    buf_append(&result, file->data + end, file->len - end);
    buf_free(file);
    *file = result;
    return 0;
}

int edits_apply(buf *file, const edit_list *list, char *err, size_t err_len)
{
    buf work = { 0 }, find = { 0 }, text = { 0 };
    if (buf_copy(&work, file) < 0) goto memory;

    /*
     * A file whose line breaks are mostly \r\n is edited with \n ones, and made \r\n again, all of them: some of the game's scripts
     * mix in a few \n ones, which would otherwise keep edits of several lines from matching. The game reads both alike.
     */
    size_t lf = 0, crlf = 0;
    for (size_t i = 0; i < work.len; i++)
        if (work.data[i] == '\n') { lf++; if (i && work.data[i - 1] == '\r') crlf++; }
    int windows = crlf > 0 && crlf * 2 >= lf;
    if (windows) {
        size_t o = 0;
        for (size_t i = 0; i < work.len; i++)
            if (!(work.data[i] == '\r' && i + 1 < work.len && work.data[i + 1] == '\n')) work.data[o++] = work.data[i];
        work.len = o;
        work.data[o] = 0;
    }

    for (int k = 0; k < list->count; k++) {
        const edit *e = &list->items[k];
        size_t start, end;
        if (locate(&work, e, &start, &end, err, err_len) < 0) goto fail;
        int ok;
        if (e->kind == EDIT_REPLACE) {
            /* With any indent, the match starts after its first line's indent, which stays; the rest is indented from that line's */
            if (e->any_indent) {
                if (reindent(e->text, leading_blanks(e->find), indent_of(&work, start), &text, 1) < 0) goto memory;
                ok = splice(&work, start, end, "", text.data, "");
            } else {
                ok = splice(&work, start, end, "", e->text, "");
            }
        } else {
            /* After the line the text ends on, or before the one it starts on; with any indent, indented from the text's first line */
            size_t at = e->kind == EDIT_AFTER ? end : start;
            if (e->kind == EDIT_AFTER)
                while (at < work.len && work.data[at] != '\n') at++;
            else
                while (at > 0 && work.data[at - 1] != '\n') at--;
            const char *insert = e->text;
            if (e->any_indent) {
                if (reindent(e->text, leading_blanks(e->find), indent_of(&work, start), &text, 0) < 0) goto memory;
                insert = text.data;
            }
            ok = e->kind == EDIT_AFTER ? splice(&work, at, at, "\n", insert, "") : splice(&work, at, at, "", insert, "\n");
        }
        if (ok < 0) goto memory;
    }
    text.len = 0;

    if (windows) {
        if (to_crlf(work.data, work.len, &text) < 0) goto memory;
        buf_free(&work);
        work = text;
        text = (buf){ 0 };
    }
    buf_free(file);
    *file = work;
    buf_free(&find);
    return 0;
memory:
    snprintf(err, err_len, "out of memory");
fail:
    buf_free(&work);
    buf_free(&find);
    buf_free(&text);
    return -1;
}
