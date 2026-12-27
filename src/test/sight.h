/* sight.h: what of an element a user can see, and what of a list isn't declared (sight.c). */
#pragma once
#include "target.h"

struct BareContext;

/* Why a user can't see element i of the list, NULL: he can. Valid until the next call. mark: short, to go after its line. */
const char *bare__unseen(const struct BareContext *ctx, const BareSeenList *l, int i, bool mark);
/* "   ! covered by box #sheet [...]", or "". */
void        bare__sight_mark(const struct BareContext *ctx, const BareSeenList *l, int i, char *out, size_t size);
/* The one element that t means: the only match, or the only one of several that can be seen. Returns how many it may be; 1: it is *out. */
int         bare__pick(const struct BareContext *ctx, const BareSeenList *l, const BareTarget *t, int *out);
/* bare_visible declares only the rows in view. Can t be one of the others? Then no list has it. *list: the element of the list that has a
 * line of its own, -1 if there is none; *count: its rows. */
bool        bare__rows_left_out(const struct BareContext *ctx, const BareSeenList *l, const BareTarget *t, int *list, int *count);
/* After bare__test_fail, when nothing matched t: if it can be a row that isn't declared, how to get there. */
void        bare__say_rows(const struct BareContext *ctx, const BareSeenList *l, const BareTarget *t);
