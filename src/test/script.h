/* script.h: the language of `bare test`, text to commands. docs/superpowers/specs/2026-12-27-invisible-testing-design.md defines it.
 *
 *     click checkbox "Night mode"            # a comment: # and a space, up to the end of the line
 *     type "Ada" in edit "Name" #name; key shortcut+s
 *     expect button "Delete" in #todo[3] is enabled
 *
 * Whatever isn't understood completely is an error that says what to write: a wrong test must not pass. Anything that
 * bare__seen_print writes as a role, name and ID can be read back (target.h).
 *
 * script.c, command.c, element.c, expect.c, read.c, suggest.c and words.c need nothing of the library, only its headers: the tool reads a
 * script before it starts the app, and the app reads it again to run it. They keep no state. */
#pragma once
#include "target.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum BareCommandKind {
    BARE_CMD_CLICK = 1, BARE_CMD_DOUBLE, BARE_CMD_RIGHT, BARE_CMD_HOVER,   /* target */
    BARE_CMD_TYPE,          /* text (never empty; can hold line breaks and tabs), target if has_target */
    BARE_CMD_KEY,           /* key: a BareKey; mods: BARE_MOD_*. SHORTCUT stays as it is: only the app knows what it means */
    BARE_CMD_SCROLL_BY,     /* target, y: pixels, down is positive */
    BARE_CMD_SCROLL_TO,     /* target, x: the item, a whole number from 0 */
    BARE_CMD_DRAG_TO,       /* target, to */
    BARE_CMD_DRAG_BY,       /* target, x and y */
    BARE_CMD_WAIT,          /* x: seconds */
    BARE_CMD_RESIZE,        /* x and y: whole numbers */
    BARE_CMD_DROP,          /* text: a path */
    BARE_CMD_ANSWER,        /* text: a path, NULL = cancel */
    BARE_CMD_CLOSE,
    BARE_CMD_WINDOW,        /* text: the title */
    BARE_CMD_EXPECT,        /* target, want; text for VALUE and CONTAINS; x: a whole number for COUNT */
    BARE_CMD_EXPECT_EXIT,   /* always the last one */
    BARE_CMD_SHOT,          /* text: a path that ends with .png */
    BARE_CMD_TREE
} BareCommandKind;

typedef enum BareWant {
    BARE_WANT_VISIBLE = 0, BARE_WANT_GONE, BARE_WANT_ABSENT, BARE_WANT_CHECKED, BARE_WANT_UNCHECKED, BARE_WANT_SELECTED,
    BARE_WANT_FOCUSED, BARE_WANT_ENABLED, BARE_WANT_DISABLED, BARE_WANT_VALUE, BARE_WANT_CONTAINS, BARE_WANT_COUNT
} BareWant;

typedef struct BareCommand {
    BareCommandKind kind;
    int         line;           /* from 1 */
    const char *source;         /* the command as written, without the comment */
    BareTarget  target, to;
    bool        has_target;
    BareWant    want;
    const char *text;
    float       x, y;
    int         key, mods;
} BareCommand;

/* The strings and the targets behind `in` belong to the script. */
typedef struct BareScript {
    BareCommand *at;
    int          count;
    char         error[512];    /* without the line, which the caller prints as it likes: "settings.test:3" */
    int          error_line;    /* from 1; 0: no error */
} BareScript;

/* Limits. Reaching one is an error, nothing is cut. A name has at most BARE_SEEN_TEXT bytes, an ID fewer than BARE__ID_BYTES. */
#define BARE_SCRIPT_BYTES    (1 << 20)
#define BARE_SCRIPT_LINE     (1 << 16)  /* bytes of a line; all of -c is one */
#define BARE_SCRIPT_COMMANDS 10000
#define BARE_SCRIPT_IN       4          /* button "x" in #a in #b in ... */

/* UTF-8, with or without a BOM. false: error and error_line are set, and there are no commands. A script without commands is
 * fine. out needn't be initialised, and what it held isn't freed.
 * one_line: the text is that of -c, where a comment with a ; in it is an error: it would hide the commands after it. */
bool bare__script_parse(const char *text, size_t size, bool one_line, BareScript *out);
void bare__script_free(BareScript *s);     /* also after a failed parse, and twice; error stays */
