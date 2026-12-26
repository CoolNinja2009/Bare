/* place.h: where an anchored window goes. Plain arithmetic, tested without a window (tests/test_place.c). */
#ifndef BARE_PLACE_H
#define BARE_PLACE_H
#include "bare/bare_backend.h"

typedef struct BarePlace {
    bool       anchored, over_taskbar;
    uint32_t   monitor;          /* 0 = the primary */
    BareAnchor anchor;
    float      x, y;             /* from the anchor, logical pixels */
    float      w, h;             /* the window's size, logical pixels */
} BarePlace;

/* The monitor `id` if it's there, else the primary, else the first; NULL with none. */
const BareMonitorInfo *bare__place_monitor(const BareMonitorInfo *m, int n, uint32_t id);
/* The window's rectangle in the desktop's units (x, y, w, h). zoom: BareWindowOptions.zoom. */
void bare__place(const BarePlace *p, const BareMonitorInfo *m, float zoom, int out[4]);

#endif
