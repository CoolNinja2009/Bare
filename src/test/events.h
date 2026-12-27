/* events.h: writes down what the app is told of its user, in the order and with the data of the SDL backend (events.c). */
#pragma once
#include "act.h"

/* A zeroed event of this kind to fill in. window NULL: for the whole app. If the window is gone or there is no room, it goes nowhere. */
BareEvent  *bare__event(BareActEvents *e, void *window, BareEventKind kind);
void        bare__event_frame(BareActEvents *e);                               /* a frame, even if nothing asks for one */
void        bare__event_mouse(BareActEvents *e, void *window, BareVec2 at);    /* it leaves the window it was in first */
bool        bare__event_focus(BareActEvents *e, void *window);                 /* false: it has the keyboard, or never takes it */
const char *bare__typed_by(int key, int mods);                                 /* on a US keyboard. NULL: nothing. Valid until the next call */
