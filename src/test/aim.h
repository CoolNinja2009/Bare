/* aim.h: finds the element a command means and a point where the mouse would really hit it (aim.c). What a user couldn't click
 * is a failure that says why. */
#pragma once
#include "act.h"

typedef enum BareHold { BARE_HOLDS, BARE_GONE, BARE_MOVED, BARE_COVERED } BareHold;

typedef struct BareSpot {
    const BareTarget *target;
    bool     presses;           /* a button goes down on it: something disabled inside it would swallow that */
    bool     loose;             /* don't ask yet what covers it: it may be what is dragged there */
    BareHold lost;              /* why it is aimed at again */
    /* What bare__aim found: */
    void    *window;            /* BarePlatform.self */
    BareId   id;                /* Bare's own. Kept when it is aimed at again: the name may have changed by then */
    BareRole role;
    bool     sure;              /* no other element can get the ID */
    BareRect rect;
    BareVec2 at;
    bool     aimed, shown;
    bool     reached;           /* bare__aim_track: the mouse was over it when it moved */
    int      frames;
} BareSpot;

/* The window that commands are for: the oldest one with a frame, NULL if there is none. */
void         *bare__aim_window(void);
bool          bare__aim_open(const void *window);
/* Call it when the app has settled, and again as its result says. DONE: the point is good now. */
BareActResult bare__aim(BareSpot *s);
/* Is the point still good? same_place: the element mustn't have moved either. */
BareHold      bare__aim_holds(const BareSpot *s, bool same_place);
/* The other end of a drag. First, when what goes there is aimed at: brings its point up to date. false: failed, it is gone, out of sight
 * or covered. */
bool          bare__aim_end(BareSpot *s, const BareSpot *dragged);
/* Before each move: it may have moved. Not when the mouse is over it already: then it makes room, and following would never end. */
void          bare__aim_track(BareSpot *s);
/* After each of the last moves: where everything is, to know what goes with the mouse. first: forget the drag before this one. */
void          bare__aim_watch(void *window, bool first);
typedef enum { BARE_DROP_HERE, BARE_DROP_MOVED, BARE_DROP_FAILED } BareDrop;
/* Would a user let go where the mouse is? MOVED: no, go after it, its point is up to date. */
BareDrop      bare__aim_drop(BareSpot *s, const BareSpot *dragged);
bool          bare__aim_lost(const BareSpot *s);        /* fails: tried often enough. Always false */

/* The one element of the window that t means. false: failed. The list is that of bare__inspect. */
bool          bare__aim_find(const BareTarget *t, BareHold lost, void **window, BareSeenList *l, int *found);
const char   *bare__aim_focused(BareContext *ctx);      /* the element with the focus, printed; NULL: none */
