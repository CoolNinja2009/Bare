/* place.c: see place.h. */
#include "place.h"
#include <math.h>
#include <stddef.h>

const BareMonitorInfo *bare__place_monitor(const BareMonitorInfo *m, int n, uint32_t id) {
    const BareMonitorInfo *primary = NULL;
    for (int i = 0; i < n; i++) {
        if (id && m[i].id == id) return &m[i];
        if (m[i].primary && !primary) primary = &m[i];
    }
    return primary ? primary : n > 0 ? m : NULL;
}

void bare__place(const BarePlace *p, const BareMonitorInfo *m, float zoom, int out[4]) {
    float k = (m->scale > 0 ? m->scale : 1) * (zoom > 0 ? zoom : 1);
    int ax = p->over_taskbar ? m->x : m->wx, ay = p->over_taskbar ? m->y : m->wy;
    int aw = p->over_taskbar ? m->w : m->ww, ah = p->over_taskbar ? m->h : m->wh;
    int w = (int)lroundf(p->w * k), h = (int)lroundf(p->h * k);
    int column = (int)p->anchor % 3, row = (int)p->anchor / 3;   /* BareAnchor: left to right, top to bottom */
    out[0] = ax + (aw - w) * column / 2 + (int)lroundf(p->x * k);
    out[1] = ay + (ah - h) * row / 2 + (int)lroundf(p->y * k);
    out[2] = w > 0 ? w : 1;
    out[3] = h > 0 ? h : 1;
}
