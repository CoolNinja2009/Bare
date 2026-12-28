/* names.h: what bare.h has, read from the header itself when a build failed (cc.c). So a hint can't name what isn't there. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct BareField {
    const char *type, *name;    /* type: "BareColor", "const struct BareBox *" */
    const char *about;          /* the comment behind it, "" if there is none */
} BareField;

typedef struct BareStruct {
    const char *name;
    BareField *fields;
    int count;
} BareStruct;

typedef struct BareName {       /* a function, a macro or an enum's value */
    const char *name;
    const char *form;           /* as it is called: "bare_text(str, ...)", "bare_row(...) { }", "BARE_GROW" */
    const char *returns;        /* a function's type; NULL: a macro or a value */
    bool internal;              /* bare_text_, BARE__CAT: only macros use it */
} BareName;

typedef struct BareNames {
    BareStruct *structs;
    int struct_count;
    BareName *names;
    int name_count;
    const char *inner;          /* the headers in bare/ beside it, for bare__names_inner; "" if they aren't there */
} BareNames;

/* False: it can't be read, or it isn't bare.h. Nothing of it is freed: the tool ends right after its hints. */
bool bare_names_load(BareNames *n, const char *header);
const BareStruct *bare_names_struct(const BareNames *n, const char *name);        /* NULL: there is none */
const BareField  *bare_names_field(const BareStruct *s, const char *name);        /* NULL too, also for s == NULL */
const BareName   *bare_names_find(const BareNames *n, const char *name);
/* The type of what a call gives back, also of a macro around a function (bare_text is around bare_text_). NULL: nothing or unknown. */
const char *bare_names_returns(const BareNames *n, const char *call);
bool bare_names_inner(const BareNames *n, const char *word);                      /* it is in one of the headers for backends */

void bare_names_give_up(int exit_code);   /* how the tool ends when a hint finds no memory. It isn't said */

/* Text helpers, for the source of the app too. */
char *bare_read_text(const char *path);                      /* NULL: can't. With a 0 at its end */
char *bare_plain_code(const char *text, bool strings);       /* the same length, comments blank; with strings, what is in quotes too */
char *bare_piece(const char *from, const char *to);          /* a copy without spaces around it, and with single ones in it */
bool  bare_is_word(char c);                                  /* a letter of a name */
const char *bare_find_word(const char *text, const char *word);   /* as a whole word */
