/* headless.h: an unchanged app with nothing on the desktop (BARE_TEST).
 *
 * bare.c takes this platform and renderer in place of SDL's: windows are only numbers, the CPU draws (sdl3/soft.c), and
 * time moves when the app waits, not when the wall clock does. A driver, called from poll_events, plays the user. All of
 * it belongs to the main thread, except the platform's wake. */
#pragma once
#include "bare/bare_backend.h"

/* The one monitor, physical pixels. No window is larger. */
#define BARE_HEADLESS_W 3840
#define BARE_HEADLESS_H 2160

typedef struct BareHeadlessOptions { int width, height; float scale; bool gpu, draw_always; } BareHeadlessOptions; /* 0 = the app's */

/* Called by poll_events. Returns how many events it wrote. wait is poll_events' own (0 = a frame is due, < 0 = nothing is), but
 * 0 when the platform has events already: a wake, a new size, the focus. The app draws one frame after each turn.
 * A turn that doesn't move the clock gets 1/60 s from the platform, so bare_dt() is never 0. One that moves it gets nothing more. */
typedef int (*BareHeadlessTurn)(void *user, double wait, BareEvent *out, void **windows, int max);

bool         bare__headless(void);                       /* BARE_TEST is set and not empty; read once */
void         bare__headless_options(const BareHeadlessOptions *o);   /* before the first window; width and height are for that one */
const BareHeadlessOptions *bare__headless_asked(void);
BarePlatform bare__headless_platform(void);
BareRenderer bare__headless_renderer(void);
void         bare__headless_drive(BareHeadlessTurn turn, void *user);   /* NULL: none. Then a frame takes 1/60 s, and a timer is jumped to */
void         bare__headless_advance(double seconds);     /* the virtual clock */
double       bare__headless_clock(void);
bool         bare__headless_rest(double real_seconds);   /* true: bare_wake came. It stays: the coming frame is its answer */
void        *bare__headless_window(int i);               /* the open windows (BarePlatform.self), oldest first; NULL past the last */
void         bare__headless_draw_next(void);             /* the next frame is drawn, not only its resources: each window's */
const uint32_t *bare__headless_pixels(void *window, int *w, int *h);   /* BGRA of the last drawn frame, NULL if none */
/* Both stay after bare_quit, until the next app starts. */
const char  *bare__headless_needs_gpu(void);             /* why this app can't run on the CPU, or NULL */
bool         bare__headless_used_canvas(void);           /* a picture can have a placeholder in it */

/* What a driver asks the rest of Bare. */
BareContext *bare__window_ctx(void *platform_self);      /* bare.c; NULL: no such window */
const char  *bare__window_title(void *platform_self);
/* Something is being loaded. This ends when its wake is sent, not when a frame shows it, and that can be in the middle of a turn. So a
 * turn with wait < 0 asks these two first, then bare__headless_rest(0): only when all three say no is the app settled. */
bool         bare__pictures_busy(void);                  /* picture.c */
bool         bare__videos_busy(void);                    /* video.c */
