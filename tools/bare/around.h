/* around.h: a text that was given what only a box has, as .padding or .hover. The repair is a row around it, one for all of these fields. */
#pragma once
#include "errors.h"
#include "names.h"
#include "source.h"

typedef struct BareAround {
    const char *out;      /* "it", or ".border and .border_color": what the text loses */
    const char *fields;   /* ".border = 1, .border_color = t->border": what the row gets. "..." for a value that has a text in it */
    const char *place;    /* the brackets it was in, the same for each field of a call. NULL: not found, or it could be one of two */
    bool variable;        /* in a struct, as BareTextStyle s = { .width = 90 }, and not in a call */
    bool look;            /* a .hover or its like is among them. Then the letters' colour and .animate go to the row too */
} BareAround;

/* e: a BareTextStyle has no e->a. name: what a BareBox calls it. */
BareAround bare_around(const BareNames *n, const BareSource *s, const BareError *e, const char *name);
/* e is about something inside of these brackets, as the .color of a .hover = { .color = red }. */
bool bare_around_inside(const BareSource *s, const BareError *e, const char *place);
/* What the line gives to e->a. NULL: not found, or it isn't one value that can be said again. */
const char *bare_around_value(const BareSource *s, const BareError *e);
