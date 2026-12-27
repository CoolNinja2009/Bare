/* inspect.h: what a test sees of a frame (inspect.c). The accessibility tree says what a user can read and use; a test
 * also needs the boxes an app gave no role, and where everything can be hit. */
#ifndef BARE_INSPECT_H
#define BARE_INSPECT_H

#include "bare/bare_core.h"

typedef struct BareSeen {
    BareId      id;                 /* Bare's: the one in ctx->hits */
    BareId      app_id;             /* the one the app gave, 0 = none. Two elements by mistake can have the same */
    int         parent;             /* index of the nearest listed ancestor, -1 */
    BareRole    role;               /* 0: a box without a role */
    const char *name;               /* a box: the text in it when it's clickable; else its texts say it themselves */
    const char *value;              /* a password's is NULL. A bare_editor's is its whole text */
    const char *id_name;            /* "#room[1]". These three: NULL = none */
    BareRect    rect;               /* as drawn, logical window pixels */
    BareRect    visible;            /* the part its clipping ancestors and the window leave; empty when it's transparent */
    bool        checked, mixed, selected;
    bool        focused;            /* one element at most */
    bool        disabled;           /* it or an ancestor is .disabled */
    bool        only_a11y_disabled; /* .a11y.disabled alone: clicks still go through */
    bool        clickable;          /* a look, a cursor or focus says so. Bare can't know who reads .clicked */
    bool        password;
    bool        text;               /* a bare_text, not a box */
    bool        field;              /* a bare_input or bare_editor: .label names it, not .a11y.label */
    bool        own;                /* a part Bare made, like a scrollbar */
    float       now, min, max;
    const char *file; int line;     /* where the app declared it */
    int         hit;                /* index in ctx->hits */
    /* Mistakes in the layout. Only in a list of all elements: */
    float       shown;              /* the part of it, 0..1, that nothing cuts off. What a scroll box can bring into view counts */
    bool        cut_text;           /* letters are missing: an ellipsis, .max_lines, or a narrower box that clips it */
    float       overflow;           /* how far what is in it sticks out, 0 = not */
} BareSeen;
typedef struct BareSeenList { const BareSeen *at; int count; } BareSeenList;

/* The elements of the frame that just ended, in paint order: every accessibility node, and the boxes with an ID or that
 * look clickable, but not the parts Bare makes itself (scrollbars, a minimap). all: every other element too, those and the
 * root as well. A bare_editor is one element: its frame's place in the tree and ID, its text area's state and rectangle.
 *
 * When bare_ctx_end says that no other frame is due, the list agrees with the app's variables and with what was drawn. The
 * exceptions are an app that changes something without a frame (a thread that doesn't call bare_wake), and one that reacts to
 * a screen reader's click after it declared what shows it.
 *
 * Call it between frames. The list and all its strings are copies in memory of the context's, so they stay valid until
 * the next call for the same context (or its end), however many frames run in between.
 * Empty during a frame, and after a frame whose names nobody asked to keep (they may point at strings that are gone by
 * now), also when it was switched off for a part of the frame; that call asks, so the next frame has them. With
 * bare__name_ids on, every frame has. */
BareSeenList bare__inspect(BareContext *ctx, bool all);

/* Remember the names given to bare_id and bare_id_index, in all windows that share with ctx, and keep the names of
 * elements for bare__inspect. Off by default. Off again forgets them.
 *
 * It holds BARE__ID_NAMES names. When they're full, those not given in the last half as many calls are forgotten, so IDs
 * made from texts that change don't fill the memory. A name that is given every frame stays, if all windows together make at
 * most BARE__ID_NAMES / 2 calls of bare_id and bare_id_index a frame; with more, or for an ID made once and stored, it can be
 * forgotten: the element is printed without it, and found all the same. A name of BARE__ID_BYTES or more isn't kept: no
 * target can hold it. While it's on, bare_id belongs to the thread that has the context, as every other bare_ call does. */
void bare__name_ids(BareContext *ctx, bool on);
#define BARE__ID_NAMES 16384
#define BARE__ID_BYTES 128

#endif
