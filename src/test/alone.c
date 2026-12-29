/* alone.c: see alone.h. A thread of the app's stores its result and then wakes the app, and between any two steps of the test it may be at
 * any point of that. So that wake can be older than the frame, or still to come. */
#include "alone.h"
#include "../backend/headless/headless.h"

#define GRACE_S 0.05    /* real: for an app that has a thread and also looks at the time */

static int wakes;   /* bare__headless_wakes, just before that frame */

bool bare__alone_from(void) {
    bare__time_asked = false;
    wakes = bare__headless_wakes();   /* first: a wake that comes after this line differs from it, one before it still waits for its frame */
    return !bare__headless_rest(0);
}

/* An app that didn't look at the time shows nothing that is new because the test let some pass: it comes from elsewhere, say from a thread. */
bool bare__alone_was(void) {
    return bare__time_asked && bare__headless_wakes() == wakes && !bare__headless_rest(GRACE_S);
}
