/* act.h: does the commands of a script that use the app, as a user would: with events of the mouse and keyboard that go through
 * Bare's own hit test, never around it. run.c calls it between frames. */
#pragma once
#include "bare/bare_core.h"
#include "script.h"

typedef enum BareActResult {
    BARE_ACT_FRAME,     /* call again after a frame, with the events that were written in it */
    BARE_ACT_SETTLE,    /* call again when the app has settled */
    BARE_ACT_FRAME_SETTLE,   /* the same, but a frame comes first: something was asked for that it will do */
    BARE_ACT_DONE,      /* what the command did was in a frame already */
    BARE_ACT_FAILED,    /* bare__test_fail was called */
    BARE_ACT_FAILED_DRAWN   /* the same, and the last frame was drawn: it shows the failure */
} BareActResult;

/* The events of one turn (BareHeadlessTurn). */
typedef struct BareActEvents { BareEvent *out; void **windows; int count, max; } BareActEvents;

void          bare__act_begin(const BareCommand *c);                /* of a settled app; c stays until the end */
BareActResult bare__act(double wait, BareActEvents *e);             /* wait: poll_events' own */
bool          bare__act_sent(void);                                 /* the app has all that the command does to it: it may end now */
bool          bare__act_release(BareActEvents *e);                  /* lets go of what is still held down. false: nothing was */
