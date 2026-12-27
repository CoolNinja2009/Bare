/* read.h: one command of a script while it's being read. read.c has its tokens, command.c the grammar, element.c that of an element,
 * expect.c that of expect, suggest.c what to write instead of a wrong one, and script.c the script around it. For these only. */
#pragma once
#include "script.h"
#include "words.h"

typedef enum BareTokenKind { BARE_TOK_END, BARE_TOK_WORD, BARE_TOK_STRING, BARE_TOK_ID } BareTokenKind;

typedef struct BareToken {
    BareTokenKind kind;
    const char   *from, *to;    /* all of it */
    const char   *in, *in_to;   /* STRING and ID: what is in the quotes, or after the # */
    bool          quoted;       /* in may have escapes */
} BareToken;

/* A repair of the command's text: text instead of [from, to). [means, means_to): the words in it that text says in another way, such as
 * "tap" for click. Every other word of the line has to be there after the repair, or it isn't used (suggest.c). */
typedef struct BareRepair { const char *from, *to, *means, *means_to; char text[200]; } BareRepair;

typedef struct BareRead {
    const char *at, *end;
    const char *begin;
    BareToken   tok;            /* the one to look at now */
    BareToken   before;         /* and the one before it */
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
/* Adds a repair to the error, which leaves out or puts in what has no meaning. Does nothing if it's too long to show. */
void        bare__read_repair(BareRead *r, const char *from, const char *to, const char *text);
void        bare__read_replace(BareRead *r, const char *from, const char *to, const char *text);   /* text means [from, to) */
void        bare__read_unquote(BareRead *r, const BareToken *t);        /* "3" is 3 */
void        bare__read_cut(BareRead *r, const char *from, const char *to);      /* with the spaces after it */
void        bare__read_quote(BareRead *r, const char *before, const char *from, const char *to);   /* before "text" */

/* The text of a token without its escapes: at most size - 1 bytes to out and a NUL. Returns its whole length, -1 after an error. */
long        bare__read_text(BareRead *r, const BareToken *t, char *out, size_t size);

/* s for a message: short, on one line. buf has BARE_SHOWN bytes. */
#define BARE_SHOWN 48
const char *bare__shown(char *buf, const char *s, const char *end);

bool        bare__is_word(const BareToken *t, const char *word);
bool        bare__is_number(const BareToken *t);        /* 40, -2.5 */
BareWant    bare__want_of(const BareToken *t);     /* 0: none */
int         bare__role_of(const BareToken *t);      /* 0: a box, -1: none */
/* The first word of s, outside double quotes, that is a state, a misspelled one or means one ("hidden", "visible"). NULL: none. */
const char *bare__find_state(const char *s, const char *end);
/* The command says that something isn't there: gone, absent, count 0, or what means them. Then a name, role or ID that a repair guesses
 * wrong would pass, so it guesses none. */
bool        bare__must_be_gone(const BareRead *r);
const char *bare__trim(const char *s, const char *end);     /* end without the spaces before it */

/* command.c. s to end: one command, without the spaces around it. line_end: the end of the comment that follows it, NULL: none.
 * false: r has the error, and c holds nothing. */
bool        bare__read_command(BareRead *r, BareCommand *c, const char *s, const char *end, const char *line_end);
void        bare__free_command(BareCommand *c);
/* A number between two whole ones. */
typedef struct BareRange { const char *what, *takes; int min, max; bool whole; } BareRange;
bool        bare__read_number(BareRead *r, const BareRange *g, float *out);
typedef enum BareTextUse { BARE_TEXT_ANY, BARE_TEXT_TYPED, BARE_TEXT_TITLE, BARE_TEXT_PATH } BareTextUse;
bool        bare__read_string(BareRead *r, BareCommand *c, const char *word, BareTextUse use);
bool        bare__leftover(BareRead *r, BareCommandKind kind);      /* the error for a token where the command should end */

/* element.c */
bool        bare__read_target(BareRead *r, BareTarget *t, BareCommandKind kind);
void        bare__free_target(BareTarget *t);       /* what is behind its `in` */
/* The end of a text without quotes that starts at the token of r: before the next word that means something. numbers: those do too. */
const char *bare__unquoted_end(const BareRead *r, BareCommandKind kind, bool numbers);
const BareHint *bare__hint_here(const BareRead *r, const BareHint *list, size_t *len);
void        bare__repair_hint(BareRead *r, const BareHint *h, size_t len);

/* expect.c */
bool        bare__read_expect(BareRead *r, BareCommand *c);

/* suggest.c: the message of r with what to write instead of its line, s to end. */
void        bare__suggest(const BareRead *r, const char *s, const char *end, char *out, size_t size);
