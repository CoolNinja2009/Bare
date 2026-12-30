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
    bool     nudged;            /* by `nudge`, 0 if it has no room for one */
    BareVec2 nudge;
    int      tried;             /* the ways it was nudged: 1 right, 2 left, 4 down, 8 up */
    int      frames;
} BareSpot;

/* The window that commands are for: the picked one, else the main one, else the oldest. NULL: it is closed or hidden, or none is open. */
void         *bare__aim_window(void);
void          bare__aim_pick(void *window);                 /* NULL: none is picked */
void         *bare__aim_titled(const char *title, int *count, bool *hidden);   /* the last window on the screen with it; how many; one isn't shown */
/* A look ahead: picks made between the two are taken back by the second. */
void          bare__aim_ahead(void);
void          bare__aim_back(void);
bool          bare__aim_picked_closed(void);                /* the commands are for a window that is gone */
bool          bare__aim_no_window(void);                    /* fails: why bare__aim_window is NULL. Always false */
const char   *bare__aim_no_window_short(void);
const char   *bare__aim_title(void *window);                /* in quotes, as a script has it. Valid until the call after the next */
void          bare__aim_list_windows(void);                 /* after a failure: the open ones */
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
typedef enum {
    BARE_DROP_HERE,
    BARE_DROP_MOVED,        /* no, go after it: its point is up to date */
    BARE_DROP_ASK,          /* something is there that the mouse may carry: bare__aim_note, once the app has settled */
    BARE_DROP_FAILED
} BareDrop;
/* Would a user let go where the mouse is? */
BareDrop      bare__aim_drop(BareSpot *s, const BareSpot *dragged);
/* To find out what the mouse carries: note what is under it, a frame, nudge it to the point that is returned, settle. Then
 * bare__aim_drop knows what went along. What moves in that one frame moves by itself and doesn't count. When it asks again, nudge again:
 * that goes another way, as what is carried can be at its limit on one side. */
void          bare__aim_note(const BareSpot *s);
BareVec2      bare__aim_nudge(BareSpot *s);
/* At the press: what the dragged element is in can go with it, like the row of a grip. */
void          bare__aim_hold(const BareSpot *dragged);
bool          bare__aim_lost(const BareSpot *s);        /* fails: tried often enough. Always false */

/* The one element of the window that t means. false: failed. The list is that of bare__inspect. */
bool          bare__aim_find(const BareTarget *t, bool seen, BareHold lost, void **window, BareSeenList *l, int *found);
/* The last bare__aim_find failed with "no element matches" and nothing that shows the target to be written wrongly. */
bool          bare__aim_plain_miss(void);
const char   *bare__aim_focused(BareContext *ctx);      /* the element with the focus, printed; NULL: none */
