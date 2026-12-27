/* words.h: the words of the test language, what people write instead of them, and the nearest one to a misspelling. Like script.c it
 * needs nothing of the library, so the tool can read a script too. The names of roles are here for the same reason (target.h
 * declares their functions). */
#pragma once
#include "script.h"

/* Something else that people write, in lower case, one word or two. right "": leave it out. */
typedef struct BareHint { const char *wrong, *right, *other; } BareHint;

typedef struct BareWord { const char *name; BareCommandKind kind; const char *example; } BareWord;

extern const BareWord bare__commands[];           /* these lists end with a NULL name */
extern const BareHint bare__command_hints[], bare__role_hints[], bare__state_hints[], bare__after_hints[], bare__key_hints[];

#define BARE_WANTS (BARE_WANT_COUNT + 1)
extern const char *const bare__states[BARE_WANTS]; /* by BareWant; the first is "" */
extern const char *const bare__roles[BARE_ROLE_COUNT];

/* The word at s (n bytes of letters; its case and a . or , after it don't count) that is at most 2 edits away and not a wholly different one; NULL: none.
 * A state has the same first letter, so "unselected" doesn't become "selected", and a short role is only 1 edit away. */
const char *bare__role_near(const char *s, size_t n);
const char *bare__state_near(const char *s, size_t n);
const char *bare__command_near(const char *s, size_t n);

/* One key ("s", "enter", "f4") or modifier ("ctrl"), in any case. 0: unknown. */
int  bare__key_from(const char *s, size_t n);
int  bare__mod_from(const char *s, size_t n);
void bare__keys_near(const char *s, size_t n, char *out, size_t size);   /* "enter, end", "" = none */

/* The hint for the text at s, up to end; *len: how much of it the hint is about. NULL: none. */
const BareHint *bare__hint(const BareHint *list, const char *s, const char *end, size_t *len);

/* not, no, isn't, never...: a word that turns a check around. */
bool bare__negates(const char *s, const char *end);

/* "visible" and the like, which say what an expect without a state says. */
bool bare__says_visible(const char *s, const char *end);

/* What a suggestion may leave out (suggest.c). A word that carries no meaning here; expects: in an expect; turned: something in the
 * line is negated. And what bare tree prints that can't be checked, such as a place: its end, NULL = s isn't exactly that. */
bool        bare__means_nothing(const char *s, const char *end, bool expects, bool turned);
const char *bare__printed(const char *s, const char *end);

/* A word that can be a part of a name or a comment, since the language and the lists above don't know it. */
bool bare__ordinary(const char *s, const char *end);
