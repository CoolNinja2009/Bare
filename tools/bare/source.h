/* source.h: the app's own source, where the compiler's message isn't enough: which call is it, and is that name the app's own? */
#pragma once
#include <stdbool.h>

typedef struct BareSource {
    const char *text;       /* what is in quotes and in comments is blank */
} BareSource;

/* path: as the compiler printed it. args: its arguments, as in main; the source is one of them, in case the path is in letters that got
 * lost on the way. False: it can't be read, and every question below has no answer. */
bool bare_source_open(BareSource *s, const char *path, char *const *args);

/* These look from the start of a line on, and give the line where they found it in *line. The names are never freed; NULL: none. */

/* The call that .member or ->member stands in: "bare_text" for bare_text("Hi", .size = 20). kind: "BareTextStyle", what it must take. */
const char *bare_source_around(const BareSource *s, const char *member, const char *kind, int *line);
/* The call before a dot: "bare_slider" for bare_slider(&x, 0, 1).changed. *member is that word; if it is "" before, any is right.
 * assigned: only where a value is put into it. */
const char *bare_source_before_dot(const BareSource *s, const char **member, bool assigned, int *line);
/* The same on this very line, with what is put there in *value: "clicked" and "on_start;..." for bare_button("Start").clicked = on_start; */
const char *bare_source_put(const BareSource *s, const char **member, const char **value, int line);
/* The number that is the first argument of this call on the line: "celsius" for bare_input(celsius, 20) with float celsius.
 * NULL too when no declaration says that it is a number. *in_if: the call is in the ( ) of an if. */
const char *bare_source_number(const BareSource *s, const char *call, int line, bool *in_if);
/* The next bare_ call on this line with nothing behind its ), and its result is a condition or meets ! && || ?, or, with assigned, is
 * put into a variable. *at: 0 at first. */
const char *bare_source_whole(const BareSource *s, int line, bool assigned, int *at);
/* A .field = right in the brackets of a bare_ call, the next one on this line. *index: how many arguments are before it. *outer: the call around
 * that call, NULL: none. *at: 0 at first. */
const char *bare_source_field(const BareSource *s, int line, int *at, const char **field, int *index, const char **outer);
/* .field = value or .field = &value in the brackets of a call or a struct. */
typedef struct BareValue {
    const char *field, *value;   /* the value without its &, if it is a plain name: card, t->card, bare_theme()->card. NULL: anything else */
    bool address;                /* it has an & */
    const char *root;            /* the call or the struct's type that it is in: "bare_row", "BareBox". NULL: unknown */
    const char *nest[3];         /* .hover = { .color = ... }: "hover", the innermost first */
    int depth;                   /* how many of nest */
    const char *from, *to;       /* its place in the text */
    const char *open;            /* the bracket right around it, the same one for all fields of a call */
} BareValue;
/* The line, and with it the whole of a call that goes on over several lines: a compiler can name another line of it than the one that is wrong. */
bool bare_source_region(const BareSource *s, int line, const char **from, const char **to);
/* The next one between *at, which moves on, and `to`. */
bool bare_source_value(const BareSource *s, const char **at, const char *to, BareValue *v);
/* Where the compiler points. NULL: it gives no column, or the line has tabs or é, which each compiler counts in its own way. */
const char *bare_source_point(const BareSource *s, int line, int column);
int bare_source_line(const BareSource *s, const char *at);
/* The type that a variable is declared with, without const: "BareTheme". *stars: 1 for a pointer or an array. NULL: there is no declaration,
 * or two that differ. */
const char *bare_source_declared(const BareSource *s, const char *name, int *stars);
/* What follows a word and "::", as Button in ImGui::Button. */
const char *bare_source_after_colons(const BareSource *s, const char *word, int line);
bool bare_source_includes(const BareSource *s, const char *header);
bool bare_source_makes(const BareSource *s, const char *name);   /* it has a function of this name */
