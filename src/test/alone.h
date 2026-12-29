/* alone.h: a frame that nothing in the app asked for: only the test draws it, and a user would go on seeing the old picture. */
#pragma once
#include <stdbool.h>

/* Just before that frame comes. false: a wake is there, so the app did ask for it. */
bool bare__alone_from(void);
/* What was awaited came true in that frame, or in one after it. true: only because the test drew it. In doubt it is
 * false. Doubt that is left: a thread that takes longer than a moment from its result to bare_wake, in an app that also asks for the time. */
bool bare__alone_was(void);
