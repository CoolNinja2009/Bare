/* read.h: one command of a script while it's being read. read.c has its tokens, command.c the grammar, expect.c that of expect,
 * suggest.c what to write instead of a wrong one, and script.c the script around it. For these only. */
#pragma once
#include "script.h"

typedef enum BareTokenKind { BARE_TOK_END, BARE_TOK_WORD, BARE_TOK_STRING, BARE_TOK_ID } BareTokenKind;

typedef struct BareToken {
    BareTokenKind kind;
    const char   *from, *to;    /* all of it */
    const char   *in, *in_to;   /* STRING and ID: what is in the quotes, or after the # */
    bool          quoted;       /* in may have escapes */
} BareToken;

/* A repair of the command's text: text instead of [from, to). */
typedef struct BareRepair { const char *from, *to; char text[200]; } BareRepair;

typedef struct BareRead {
    const char *at, *end;
    const char *begin;
    BareToken   tok;            /* the one to look at now */
    char        message[320];   /* what is wrong, without what to write instead */
    const char *example;        /* a correct command, when no repair makes one */
    bool        comment;        /* one follows the command, up to line_end */
    const char *line_end;
    BareRepair  repair[2];
    int         repairs;
} BareRead;

/* The command that starts at s, which ends before a ; or a comment outside quotes. *next: after it, and after its ';'. */
const char *bare__command_end(const char *s, const char *end, const char **next);
/* The number of bytes of the character at s, 0: not UTF-8. *c: the character. */
int         bare__utf8_read(const char *s, const char *end, uint32_t *c);

/* These return false after an error, and wrong always does. The first error of a command stays. */
bool        bare__read_next(BareRead *r);
bool        bare__read_wrong(BareRead *r, const char *fmt, ...);
/* Adds a repair to the error. Does nothing if it's too long to show. */
void        bare__read_repair(BareRead *r, const char *from, const char *to, const char *text);
void        bare__read_cut(BareRead *r, const char *from, const char *to);      /* with the spaces after it */
void        bare__read_quote(BareRead *r, const char *before, const char *from, const char *to);   /* before "text" */

/* The text of a token without its escapes: at most size - 1 bytes to out and a NUL. Returns its whole length, -1 after an error. */
long        bare__read_text(BareRead *r, const BareToken *t, char *out, size_t size);

/* s for a message: short, on one line. buf has BARE_SHOWN bytes. */
#define BARE_SHOWN 48
const char *bare__shown(char *buf, const char *s, const char *end);

bool        bare__is_word(const BareToken *t, const char *word);
BareWant    bare__want_of(const BareToken *t);     /* 0: none */
int         bare__role_of(const BareToken *t);      /* 0: a box, -1: none */
/* The first word of s, outside double quotes, that is a state or means one ("hidden", "not checked"). NULL: none. */
const char *bare__find_state(const char *s, const char *end);
const char *bare__trim(const char *s, const char *end);     /* end without the spaces before it */

/* command.c. s to end: one command, without the spaces around it. line_end: the end of the comment that follows it, NULL: none.
 * false: r has the error, and c holds nothing. */
bool        bare__read_command(BareRead *r, BareCommand *c, const char *s, const char *end, const char *line_end);
void        bare__free_command(BareCommand *c);
void        bare__free_target(BareTarget *t);       /* what is behind its `in` */
bool        bare__read_target(BareRead *r, BareTarget *t, BareCommandKind kind);
/* A number between two whole ones. */
typedef struct BareRange { const char *what, *takes; int min, max; bool whole; } BareRange;
bool        bare__read_number(BareRead *r, const BareRange *g, float *out);
typedef enum BareTextUse { BARE_TEXT_ANY, BARE_TEXT_TYPED, BARE_TEXT_TITLE, BARE_TEXT_PATH } BareTextUse;
bool        bare__read_string(BareRead *r, BareCommand *c, const char *word, BareTextUse use);
const char *bare__number_end(const BareToken *t, const char *end);   /* of a slider's 40 (0..100) */
bool        bare__leftover(BareRead *r, BareCommandKind kind);      /* the error for a token where the command should end */

/* expect.c */
bool        bare__read_expect(BareRead *r, BareCommand *c);

/* suggest.c: the message of r with what to write instead. */
void        bare__suggest(const BareRead *r, char *out, size_t size);
