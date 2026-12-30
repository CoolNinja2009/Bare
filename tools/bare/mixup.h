/* mixup.h: a colour, a box style or a text style of the theme that stands where another of the three has to. The compiler names the types;
 * what to write in place of it is in the app's own line. A value is only blamed if the compiler points at it, or if its type is known and
 * can't stand there: the one beside it may be right. */
#pragma once
#include "errors.h"
#include "names.h"
#include "source.h"
#include <stddef.h>

/* A value of type e->a where an e->b must stand. Writes the hint to out; false: the line doesn't show what was meant. */
bool bare_mixup(const BareNames *n, const BareSource *s, const BareError *e, int *line, char *out, size_t size);
/* &t->text_style.muted: BareTheme has no e->a, but what follows it. */
bool bare_mixup_group(const BareNames *n, const BareSource *s, const BareError *e, char *out, size_t size);
/* t->danger, which the theme hasn't. value: "BARE_RGB(220, 60, 60)". What to write with it: ".border_color = BARE_RGB(220, 60, 60)". */
const char *bare_mixup_missing(const BareNames *n, const BareSource *s, const BareError *e, const char *value);
/* " .style = &bare_theme()->title (or heading body caption)": what the theme has of this type. "": nothing. */
const char *bare_mixup_choice(const BareNames *n, const char *type, const char *field);
/* The struct of a call's fields: "BareBox" for bare_row. NULL: it has none, or not one of the usual. */
const char *bare_call_fields(const char *call);
