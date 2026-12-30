/* why.h: what the test saw happen to the thing that a failed command is about, and what stands on the screen in its place (why.c). Only facts:
 * the app took it away, it stands there in two pieces, the app undid what the user did. */
#pragma once
#include "script.h"
#include "bare/bare_core.h"

void        bare__why_script(const BareScript *s);          /* before the first frame. NULL: it is over */
void        bare__why_begin(const BareCommand *c);          /* c starts */
/* Around the script's part of a turn. look: the last frame is there to be seen; from: the running command, or the next one. drew: what the coming
 * frame is for. input: it has events of the mouse, the keyboard or another; enter: Enter goes down in it. */
void        bare__why_look(int from);
void        bare__why_drew(bool input, bool enter);
/* Why c failed, NULL: nothing is known. Valid until the next call. Each is about its own cause, the surest first: */
const char *bare__why_undone(const BareCommand *c);         /* the app set the variable of a control back after the user changed it */
const char *bare__why_ran_away(const BareCommand *c);       /* the number in it was counted up in every frame */
const char *bare__why_almost(const BareCommand *c);         /* it stands in several texts, or only a sign is different */
const char *bare__why_left(const BareCommand *c);           /* it was there, until when */
const char *bare__why_enter(const BareCommand *c);          /* a field took Enter, and that changed nothing */
bool        bare__why_enter_unseen(void);                 /* a one-line field got the last Enter, and the screen is the same since */
const char *bare__why_label(const BareCommand *c);          /* a text beside a field, and the field without a name */
