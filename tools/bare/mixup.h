/* mixup.h: a colour, a box style or a text style of the theme that stands where another of the three has to. The compiler names the types;
 * what to write in place of it is in the app's own line. Each writes the hint to out; false: the line doesn't show what was meant. */
#pragma once
#include "names.h"
#include "source.h"
#include <stddef.h>

/* A value of type `from` where a `to` must stand, both as the compiler has them. */
bool bare_mixup(const BareNames *n, const BareSource *s, const char *from, const char *to, int *line, char *out, size_t size);
/* &t->text_style.muted: BareTheme has no `group`, but what follows it. */
bool bare_mixup_group(const BareNames *n, const BareSource *s, const char *group, int *line, char *out, size_t size);
/* " .style = &bare_theme()->title (or heading body caption)": what the theme has of this type. "": nothing. */
const char *bare_mixup_choice(const BareNames *n, const char *type, const char *field);
