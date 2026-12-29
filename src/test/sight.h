/* sight.h: what of an element a user can see, and what of a list isn't declared (sight.c). */
#pragma once
#include "target.h"

struct BareContext;

/* Why a user can't see element i of the list, NULL: he can. Valid until the next call. mark: short, to go after its line. */
const char *bare__unseen(const struct BareContext *ctx, const BareSeenList *l, int i, bool mark);
/* A bare_slider or bare_input that got no room to be used in: why, with the .width = BARE_GROW that did it if that is certain.
 * mark: as it goes after a line of the tree, else after the element's name in a sentence. false: it is fine, out is "". */
bool        bare__cramped(const struct BareContext *ctx, const BareSeenList *l, int i, bool mark, char *out, size_t size);
/* Element i lies past the right or lower edge of its window, or partly, because the window is too small for all that is in it. How large it would
 * have to be, in *w and *h (an axis on which that isn't so: its size now), 0 if that isn't certain; and which box a .scroll in would help,
 * written as "give the column around it .scroll = BARE_SCROLL_Y", with file:line if it isn't the innermost, "" if none surely does. false: neither is known. */
bool        bare__outgrown(const struct BareContext *ctx, const BareSeenList *l, int i, int *w, int *h, char *scroll, size_t size);
/* "   ! covered by box #sheet [...]", or "". */
void        bare__sight_mark(const struct BareContext *ctx, const BareSeenList *l, int i, char *out, size_t size);
/* The line of element i in `bare tree`, indented, with all its marks. all: the list is of all elements, and mistakes in the layout
 * are marked too: cut, clipped 50%, overflows by 40 px. */
#define BARE_TREE_LINE (3 * BARE_SEEN_LINE + 200)
void        bare__tree_line(const struct BareContext *ctx, const BareSeenList *l, int i, bool all, char *out, size_t size);
/* The one element that t means: the only match, or the only one of several that counts. Returns how many it may be, and the first max of
 * them in out; 1: it is out[0].
 * seen: only what a user can see counts, for a check. Else all but what is transparent or has no size: what an action does mustn't depend on
 * where something is scrolled to, so only those are returned. */
int         bare__pick(const struct BareContext *ctx, const BareSeenList *l, const BareTarget *t, bool seen, int *out, int max);
/* bare_visible declares only the rows in view: a list has others now, which nothing here can find. */
bool        bare__rows_left_out(const struct BareContext *ctx);
/* After bare__test_fail, when nothing matched t: if it can be a row that isn't declared, how to get there. */
void        bare__say_rows(const struct BareContext *ctx, const BareSeenList *l, const BareTarget *t);
