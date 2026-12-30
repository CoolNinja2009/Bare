/* errors.h: the errors in what a C compiler printed that a hint can be about. GCC, Clang and Visual Studio, in English. */
#pragma once

typedef enum BareErrorKind {
    BARE_ERR_MEMBER,       /* the struct `b` has no `a` */
    BARE_ERR_CONVERT,      /* a value of type `a` where a `b` must stand. Both as the compiler has them */
    BARE_ERR_NOT_STRUCT,   /* .a behind what is no struct; a is "" when the compiler doesn't say it */
    BARE_ERR_UNKNOWN,      /* nothing has the name `a` */
    BARE_ERR_CALL,         /* the same, and it is called */
    BARE_ERR_CONDITION,    /* a struct as a condition, or with ! && || */
    BARE_ERR_ASSIGN,       /* a value for what can't have one */
    BARE_ERR_ADDRESS,      /* & before what has no address */
    BARE_ERR_SYNTAX,       /* something else than an expression. What it was, only some compilers say */
    BARE_ERR_TEXT          /* the first argument of bare_input is a number, `a` if the compiler says it */
} BareErrorKind;

typedef struct BareError {
    BareErrorKind kind;
    const char *file;
    int line, column;      /* column 0: the compiler gives none */
    const char *a, *b;
} BareError;

/* The next one in *text, which moves on. 0: there is none. header: an error inside of a macro of bare.h is where the macro is used.
 * What it gives is never freed. */
int bare_next_error(const char **text, const char *header, BareError *e);
/* A copy without colours and links, and with ' for the quotes of a UTF-8 locale. */
char *bare_plain_output(const char *text);
const char *bare_file_name(const char *path);   /* without its folder */
