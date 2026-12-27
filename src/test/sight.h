/* sight.h: what of an element a user can see, and what of a list isn't declared (sight.c). */
#pragma once
#include "target.h"

struct BareContext;

/* Why a user can't see element i of the list, NULL: he can. Valid until the next call. mark: short, to go after its line. */
const char *bare__unseen(const struct BareContext *ctx, const BareSeenList *l, int i, bool mark);
/* "   ! covered by box #sheet [...]", or "". */
void        bare__sight_mark(const struct BareContext *ctx, const BareSeenList *l, int i, char *out, size_t size);
/* The one element that t means: the only match, or the only one of several that counts. Returns how many it may be; 1: it is *out.
 * seen: only what a user can see counts, for a check. Else all but what is transparent or has no size: what an action does mustn't depend on
 * where something is scrolled to. */
int         bare__pick(const struct BareContext *ctx, const BareSeenList *l, const BareTarget *t, bool seen, int *out);
/* bare_visible declares only the rows in view: a list has others now, which nothing here can find. */
bool        bare__rows_left_out(const struct BareContext *ctx);
/* It is in something that scrolls, so it may be a row, or may become one when the list grows. */
bool        bare__in_scroll(const struct BareContext *ctx, const BareSeen *s);
/* After bare__test_fail, when nothing matched t: if it can be a row that isn't declared, how to get there. */
void        bare__say_rows(const struct BareContext *ctx, const BareSeenList *l, const BareTarget *t);
