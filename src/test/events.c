/* events.c: see events.h. */
#include "events.h"
#include "aim.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <string.h>

BareEvent *bare__event(BareActEvents *e, void *window, BareEventKind kind) {
    static BareEvent lost;
    if (e->count >= e->max || (window && !bare__aim_open(window))) return &lost;
    BareEvent *out = &e->out[e->count];
    memset(out, 0, sizeof *out);
    out->kind = kind;
    out->time = -1;
    e->windows[e->count++] = window;
    return out;
}

void bare__event_frame(BareActEvents *e) { bare__event(e, NULL, BARE_EVENT_EXPOSE); }

void bare__event_mouse(BareActEvents *e, void *window, BareVec2 at) {
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        const BareContext *ctx = bare__window_ctx(w);
        if (w != window && ctx && ctx->mouse_in) bare__event(e, w, BARE_EVENT_MOUSE_LEAVE);
    }
    BareEvent *move = bare__event(e, window, BARE_EVENT_MOUSE_MOVE);
    move->as.mouse.x = at.x, move->as.mouse.y = at.y;
}

bool bare__event_focus(BareActEvents *e, void *window) {
    int n = bare__headless_focus(window, e->out + e->count, e->windows + e->count, e->max - e->count);
    e->count += n;
    return n > 0;
}

const char *bare__typed_by(int k, int mods) {
    static const char *const signs[][2] = {   /* from BARE_KEY_MINUS on, in the order of BareKey */
        { "-", "_" }, { "=", "+" }, { ",", "<" }, { ".", ">" }, { "/", "?" }, { ";", ":" }, { "'", "\"" }, { "\\", "|" },
        { "[", "{" }, { "]", "}" }, { "`", "~" },
    };
    static const char above[] = ")!@#$%^&*(";   /* the digits, with Shift */
    static char letter[2];
    bool shift = (mods & BARE_MOD_SHIFT) != 0;
    if (mods & ~BARE_MOD_SHIFT) return NULL;   /* a shortcut, not a letter */
    if (k == BARE_KEY_SPACE) return " ";
    if (k >= BARE_KEY_A && k <= BARE_KEY_Z) {
        letter[0] = (char)((shift ? 'A' : 'a') + (k - BARE_KEY_A));
        return letter;
    }
    if (k >= BARE_KEY_0 && k <= BARE_KEY_9) {
        letter[0] = shift ? above[k - BARE_KEY_0] : (char)('0' + (k - BARE_KEY_0));
        return letter;
    }
    int sign = k - BARE_KEY_MINUS;
    return sign >= 0 && sign < (int)(sizeof signs / sizeof signs[0]) ? signs[sign][shift] : NULL;
}
