/* read.h: one command of a script while it's being read. read.c has its tokens and the repairs of a wrong one, command.c the
 * grammar, script.c the script around it. For these three only. */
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
typedef struct BareRepair { const char *from, *to; char text[160]; } BareRepair;

typedef struct BareRead {
    const char *at, *end;
    const char *begin;
    BareToken   tok;            /* the one to look at now */
    char        message[320];   /* what is wrong, without what to write instead */
    const char *example;        /* a correct command, when no repair makes one */
    const char *lead;           /* before the repaired command; NULL: "Did you mean" */
    const char *also;           /* to suggest beside the second repair */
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

/* command.c. From r->at to r->end. false: r has the error, and c what must be freed. */
bool        bare__read_command(BareRead *r, BareCommand *c);
