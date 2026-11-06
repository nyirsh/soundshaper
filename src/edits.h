#ifndef SOUNDSHAPER_EDITS_H
#define SOUNDSHAPER_EDITS_H

#include "common.h"

/*
 * A .edit file: changes to part of a file, each one a block.
 *
 *   @@ find                      @@ after                     @@ before
 *   text to find                 text to find                 text to find
 *   @@ replace                   @@ insert                    @@ insert
 *   what it becomes              lines to add after the       lines to add before the
 *   @@ end                       line it ends on              line it starts on
 *                                @@ end                       @@ end
 *
 * Every block's text is its lines as they are, without the last line break, so it can be part of a line or several lines; lines that
 * are empty or only spaces and tabs are left out at its start and end (not in its middle). The text to
 * find must be in the file exactly once. "@@ find any-indent" (and "@@ after any-indent", "@@ before any-indent") ignores spaces and
 * tabs at the start of lines when finding it, and what is written is indented relative to the text to find as written, from where
 * that text is in the file; without it, everything is matched and written exactly. Outside blocks, lines that are empty or start with #
 * are comments. Line breaks are made to match the file's; a file with mostly \r\n ones is written back with \r\n ones throughout.
 */
typedef enum { EDIT_REPLACE, EDIT_AFTER, EDIT_BEFORE } edit_kind;

typedef struct {
    edit_kind kind;
    int any_indent;
    int line;       /* where it starts in its .edit file */
    char *find;
    char *text;
} edit;

typedef struct {
    edit *items;
    int count;
} edit_list;

int edits_parse(const char *source, size_t len, edit_list *list, char *err, size_t err_len);
void edits_free(edit_list *list);

/* Makes every edit to file, in order; when one cannot be made, none are, and the file is as it was */
int edits_apply(buf *file, const edit_list *list, char *err, size_t err_len);

#endif
