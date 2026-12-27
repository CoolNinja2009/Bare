/* platform_headless.c: a BarePlatform with no desktop behind it, for tests (headless.h).
 *
 * It includes no windowing header, so nothing here can open a window. Everything but the wake is the main thread's. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* clock_gettime */
#endif
#include "headless.h"
#include "../../thread.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MONITOR_W BARE_HEADLESS_W
#define MONITOR_H BARE_HEADLESS_H
#define FRAME_S   (1.0 / 60)

typedef struct Window {
    struct Window *next;
    int  x, y, w, h;             /* physical pixels */
    int  old[4];                 /* x, y, w, h from before it was maximized */
    int  min_w, min_h;
    bool maximized, shown, no_focus;
    bool wants_focus;            /* asked for while hidden: bare_window_show comes a frame before the window */
    unsigned shown_at;           /* h.shows when it was last shown */
    bool resized;                /* its BARE_EVENT_RESIZE is due */
} Window;

static struct {
    /* these stay when the app quits */
    bool   ready;                /* the lock is made; it never goes, as a thread can wake a closed app */
    Lock   lock;
    Cond   cond;
    bool   woken;                /* under lock: a wake that no frame has answered */
    BareHeadlessOptions options;
    BareHeadlessTurn turn;
    void  *user;
    double clock;
    double polled;               /* the clock when poll_events last returned */
    /* these are the app's */
    Window *windows;             /* oldest first */
    bool    opened;              /* the first window took the size of the options */
    Window *focused, *told;      /* who has the keyboard, and who the app thinks has it */
    unsigned shows;              /* counts show_window */
    char   *clipboard;
} h;

static void get_ready(void) {
    if (h.ready) return;
    lock_init(&h.lock);
    cond_init(&h.cond);
    h.ready = true;
}

bool bare__headless(void) {
    static int on = -1;
    if (on < 0) {
        const char *v = getenv("BARE_TEST");
        on = v && *v;
    }
    return on;
}

void bare__headless_options(const BareHeadlessOptions *o) { h.options = *o; }
const BareHeadlessOptions *bare__headless_asked(void) { return &h.options; }

void bare__headless_drive(BareHeadlessTurn turn, void *user) {
    h.turn = turn;
    h.user = user;
}

void bare__headless_advance(double seconds) { if (seconds > 0) h.clock += seconds; }
double bare__headless_clock(void) { return h.clock; }

void *bare__headless_window(int i) {
    Window *w = i >= 0 ? h.windows : NULL;
    while (w && i-- > 0) w = w->next;
    return w;
}

static float scale(void) { return h.options.scale > 0 ? h.options.scale : 1; }
static int to_physical(int logical) { return (int)lroundf((float)logical * scale()); }

/* ---- sleep and wake ---------------------------------------------------------- */

static double real_seconds(void) {
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
#endif
}

static void wake(void *self) {
    (void)self;
    lock(&h.lock);
    h.woken = true;
    cond_all(&h.cond);
    unlock(&h.lock);
}

bool bare__headless_rest(double seconds) {
    get_ready();
    double end = real_seconds() + seconds;
    lock(&h.lock);
    while (!h.woken) {   /* the wait can end early, for no reason */
        double left = end - real_seconds();
        if (!(left > 0)) break;
        cond_wait_ms(&h.cond, &h.lock, left > 60 ? 60000 : (int)ceil(left * 1000));
    }
    bool woken = h.woken;
    unlock(&h.lock);
    return woken;
}

/* ---- events ------------------------------------------------------------------ */

static int put(BareEvent *out, void **windows, int n, Window *w, BareEventKind kind) {
    memset(&out[n], 0, sizeof out[n]);
    out[n].kind = kind;
    out[n].time = h.clock;
    windows[n] = w;
    return n + 1;
}

/* The platform's own events. What does not fit waits for the next call. */
static int take(BareEvent *out, void **windows, int max) {
    int n = 0;
    if (max <= 0) return 0;
    lock(&h.lock);
    bool woken = h.woken;
    h.woken = false;
    unlock(&h.lock);
    if (woken) n = put(out, windows, n, NULL, BARE_EVENT_EXPOSE);   /* bare.c drops BARE_EVENT_NONE */
    if (h.told != h.focused && n + 2 <= max) {
        if (h.told) n = put(out, windows, n, h.told, BARE_EVENT_FOCUS);
        if (h.focused) {
            n = put(out, windows, n, h.focused, BARE_EVENT_FOCUS);
            out[n - 1].as.focused = true;
        }
        h.told = h.focused;
    }
    for (Window *w = h.windows; w && n < max; w = w->next) {
        if (!w->resized) continue;
        w->resized = false;
        n = put(out, windows, n, w, BARE_EVENT_RESIZE);
        out[n - 1].as.size.w = (float)w->w / scale();
        out[n - 1].as.size.h = (float)w->h / scale();
        out[n - 1].as.size.scale = scale();
    }
    return n;
}

static int collect(BareEvent *out, void **windows, int max, double wait) {
    int n = take(out, windows, max);
    if (h.turn) {
        int more = h.turn(h.user, n ? 0 : wait, out + n, windows + n, max - n);
        n += more > 0 ? more : 0;
        return n + take(out + n, windows + n, max - n);   /* a wake that ended the driver's rest */
    }
    if (wait > 0 && !n) h.clock += wait;
    while (wait < 0 && !n) {
        bare__headless_rest(60);
        n = take(out, windows, max);
    }
    return n;
}

static int poll_events(BareEvent *out, void **windows, int max, double wait) {
    if (max <= 0) return 0;
    int n = collect(out, windows, max, wait);
    /* A real frame always takes time, and apps divide by bare_dt(). */
    if (h.clock == h.polled) h.clock += FRAME_S;
    h.polled = h.clock;
    return n;
}

static double now(void *self) { (void)self; return h.clock; }

/* ---- windows ----------------------------------------------------------------- */

static void set_window_size(Window *w, int width, int height) {
    if (width < w->min_w) width = w->min_w;
    if (height < w->min_h) height = w->min_h;
    if (width < 1) width = 1;
    if (height < 1) height = 1;
    if (width == w->w && height == w->h) return;
    w->w = width, w->h = height;
    w->resized = true;
}

/* In the middle of the monitor and no larger than it, as on a real desktop. */
static void set_centered(Window *w, int width, int height) {
    set_window_size(w, width < MONITOR_W ? width : MONITOR_W, height < MONITOR_H ? height : MONITOR_H);
    w->x = (MONITOR_W - w->w) / 2, w->y = (MONITOR_H - w->h) / 2;
}

static bool maximized(void *self) { return ((Window *)self)->maximized; }

static void maximize(void *self) {
    Window *w = self;
    w->maximized = !w->maximized;
    if (w->maximized) {
        w->old[0] = w->x, w->old[1] = w->y, w->old[2] = w->w, w->old[3] = w->h;
        w->x = w->y = 0;
        set_window_size(w, MONITOR_W, MONITOR_H);
    } else {
        w->x = w->old[0], w->y = w->old[1];
        set_window_size(w, w->old[2], w->old[3]);
    }
}

static void *open_window(int width, int height, const char *title, unsigned flags, float at_scale) {
    (void)title, (void)at_scale;   /* bare.c keeps the title; there is one monitor */
    Window *w = calloc(1, sizeof *w);
    if (!w) return NULL;
    bool asked = !h.opened && (h.options.width > 0 || h.options.height > 0);
    if (asked && h.options.width > 0) width = h.options.width;
    if (asked && h.options.height > 0) height = h.options.height;
    h.opened = true;
    w->no_focus = (flags & BARE_WINDOW_NO_FOCUS) != 0;
    set_centered(w, to_physical(width), to_physical(height));
    if ((flags & BARE_WINDOW_MAXIMIZED) && !asked) maximize(w);
    w->resized = false;   /* the app asks for its size when it is open */
    Window **end = &h.windows;
    while (*end) end = &(*end)->next;
    *end = w;
    return w;
}

static void focus(void *self) {
    Window *w = self;
    if (w->no_focus) return;
    if (w->shown) h.focused = w;
    else w->wants_focus = true;
}

static void show_window(void *self) {
    Window *w = self;
    w->shown = true;
    w->shown_at = ++h.shows;
    if (w->wants_focus || !h.focused) focus(w);
    w->wants_focus = false;
}

/* The keyboard goes to the window that was shown last, as on a desktop. */
static void hide_window(void *self) {
    Window *w = self;
    w->shown = false;
    if (h.focused != w) return;
    h.focused = NULL;
    for (Window *o = h.windows; o; o = o->next)
        if (o->shown && !o->no_focus && (!h.focused || o->shown_at > h.focused->shown_at)) h.focused = o;
}

static void close_window(void *self) {
    Window *w = self;
    hide_window(w);
    if (h.told == w) h.told = NULL;
    for (Window **at = &h.windows; *at; at = &(*at)->next)
        if (*at == w) { *at = w->next; break; }
    free(w);
}

static void quit(void) {
    while (h.windows) close_window(h.windows);
    free(h.clipboard);
    h.clipboard = NULL;
    h.opened = false;
    lock(&h.lock);
    h.woken = false;
    unlock(&h.lock);
}

static void window_size(void *self, float *width, float *height, float *s) {
    const Window *w = self;
    *s = scale();
    *width = (float)w->w / *s;
    *height = (float)w->h / *s;
}

static void set_size(void *self, int width, int height, bool max) {
    Window *w = self;
    w->maximized = false;
    set_centered(w, to_physical(width), to_physical(height));
    if (max) maximize(w);
}

static void set_min_size(void *self, int width, int height) {
    Window *w = self;
    w->min_w = to_physical(width), w->min_h = to_physical(height);
    set_window_size(w, w->w, w->h);
}

static void rect(void *self, int *x, int *y, int *width, int *height) {
    const Window *w = self;
    *x = w->x, *y = w->y, *width = w->w, *height = w->h;
}

static void set_rect(void *self, int x, int y, int width, int height) {
    Window *w = self;
    w->maximized = false;
    w->x = x, w->y = y;
    set_window_size(w, width, height);
}

static int monitors(BareMonitorInfo *out, int max) {
    if (max < 1) return 0;
    out[0] = (BareMonitorInfo){ .id = 1, .w = MONITOR_W, .h = MONITOR_H, .ww = MONITOR_W, .wh = MONITOR_H,
                                .scale = scale(), .refresh = 60, .primary = true };
    return 1;
}

/* ---- the rest ---------------------------------------------------------------- */

static void set_cursor(void *self, BareCursor cursor) { (void)self, (void)cursor; }
static void set_title(void *self, const char *title) { (void)self, (void)title; }

/* Never the user's own clipboard. */
static const char *clipboard_get(void *self) { (void)self; return h.clipboard ? h.clipboard : ""; }
static void clipboard_set(void *self, const char *text) {
    (void)self;
    size_t n = text ? strlen(text) + 1 : 0;
    char *copy = n ? malloc(n) : NULL;
    if (copy) memcpy(copy, text, n);
    free(h.clipboard);   /* last: `text` can be the clipboard itself */
    h.clipboard = copy;
}

/* What is missing here is optional for bare.c: no native window, no dialogs, nothing behind the window, no pace. */
BarePlatform bare__headless_platform(void) {
    get_ready();
    BarePlatform p = {
        .open_window = open_window,
        .show_window = show_window,
        .hide_window = hide_window,
        .close_window = close_window,
        .quit = quit,
        .poll_events = poll_events,
        .wake = wake,
        .window_size = window_size,
        .time = now,
        .set_cursor = set_cursor,
        .set_title = set_title,
        .clipboard_get = clipboard_get,
        .clipboard_set = clipboard_set,
        .maximize = maximize,
        .maximized = maximized,
        .set_size = set_size,
        .set_min_size = set_min_size,
        .monitors = monitors,
        .rect = rect,
        .set_rect = set_rect,
        .focus = focus,
    };
    return p;
}
