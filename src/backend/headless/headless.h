/* headless.h: an unchanged app with nothing on the desktop (BARE_TEST).
 *
 * bare.c takes this platform and renderer in place of SDL's: windows are only numbers, and the CPU draws (sdl3/soft.c), or
 * with the option gpu SDL's GPU renderer, into a texture. Time moves when the app waits, not when the wall clock does. A
 * driver, called from poll_events, plays the user. All of it belongs to the main thread, except the platform's wake. */
#pragma once
#include "bare/bare_backend.h"

/* The one monitor, physical pixels. No window is larger. */
#define BARE_HEADLESS_W 3840
#define BARE_HEADLESS_H 2160

typedef struct BareHeadlessOptions {
    int   width, height;   /* 0 = the app's */
    float scale;
    bool  gpu, draw_always;
    bool  timed;           /* bare time: the clock is the real one, every frame is drawn and no picture of it is kept */
} BareHeadlessOptions;

/* Called by poll_events. Returns how many events it wrote. wait is poll_events' own (0 = a frame is due, < 0 = nothing is), but
 * 0 when the platform has events already: a wake, a new size, the focus. The app draws one frame after each turn.
 * A turn that doesn't move the clock gets 1/60 s from the platform, so bare_dt() is never 0. One that moves it gets nothing more. */
typedef int (*BareHeadlessTurn)(void *user, double wait, BareEvent *out, void **windows, int max);

/* With the CMake option BARE_TESTABLE off, the library has no test driver and no headless backend. bare.c calls these all the same. */
#ifdef BARE_NOT_TESTABLE
static inline bool         bare__headless(void) { return false; }
static inline BarePlatform bare__headless_platform(void) { return (BarePlatform){ 0 }; }
static inline BareRenderer bare__headless_renderer(void) { return (BareRenderer){ 0 }; }
static inline const char  *bare__headless_refusal(void) { return NULL; }
#else
bool         bare__headless(void);                       /* BARE_TEST is set and not empty; read once (asked.c) */
BarePlatform bare__headless_platform(void);
BareRenderer bare__headless_renderer(void);
const char  *bare__headless_refusal(void);               /* why the renderer couldn't start, or NULL */
#endif
void         bare__headless_options(const BareHeadlessOptions *o);   /* before the first window; width and height are for that one */
const BareHeadlessOptions *bare__headless_asked(void);
void         bare__headless_drive(BareHeadlessTurn turn, void *user);   /* NULL: none. Then a frame takes 1/60 s, and a timer is jumped to */
void         bare__headless_advance(double seconds);     /* the virtual clock */
double       bare__headless_clock(void);
bool         bare__headless_rest(double real_seconds);   /* true: bare_wake came. It stays: the coming frame is its answer */
int          bare__headless_wakes(void);                 /* how often bare_wake came, from any thread */
void        *bare__headless_window(int i);               /* the open windows (BarePlatform.self), oldest first; NULL past the last */
void         bare__headless_draw_next(void);             /* the next frame is drawn, not only its resources: each window's */
const uint32_t *bare__headless_pixels(void *window, int *w, int *h);   /* BGRA of the last drawn frame, NULL if none */
/* These stay after bare_quit, until the next app starts. */
const char  *bare__headless_needs_gpu(void);             /* why this app can't run on the CPU, or NULL */
bool         bare__headless_reads(void);                 /* it reads a canvas back, and got nothing: what it does then isn't what users get */
bool         bare__headless_used_canvas(void);           /* a picture can have a placeholder in it */

/* The option gpu (offscreen_sdl3.c). start: SDL runs without a desktop; false: it can't, bare__offscreen_error says why. A window is
 * only what SDL's renderer wants to be given, nothing is ever drawn into it. */
bool         bare__offscreen_start(void);
void         bare__offscreen_stop(void);
void        *bare__offscreen_window(int w, int h);        /* an SDL_Window */
void         bare__offscreen_close(void *window);
const char  *bare__offscreen_error(void);

/* What a user does with windows. A window that closed is never another one's address again, so a driver can keep it. */
bool         bare__headless_shown(const void *window);   /* it is on the screen: open, and not hidden by the app */
unsigned     bare__headless_flags(const void *window);   /* BARE_WINDOW_* it was opened with */
void        *bare__headless_focused(void);               /* who has the keyboard, NULL: nobody, or a file dialog */
/* The user goes to this window. Writes what the app is told of that, in SDL's order, and returns how many events. 0 also for a window
 * that never takes the keyboard. */
int          bare__headless_focus(void *window, BareEvent *out, void **windows, int max);
void         bare__headless_resize(void *window, int width, int height);   /* logical pixels, not below its smallest size; the corner stays */
void         bare__headless_size(const void *window, float *w, float *h, float *min_w, float *min_h);   /* logical pixels */
const char  *bare__headless_gpu_failure(void *window);   /* "the GPU failed: ..." if it couldn't draw this window's last picture. Then there is none */
bool         bare__headless_drawn(void *window);         /* its picture is of a frame after the last bare__headless_draw_next */

/* File dialogs. Each is open until it has an answer, and has the keyboard meanwhile. The oldest is answered first. */
typedef struct BareHeadlessDialog {
    void    *window;
    uint64_t request;
    int      kind;             /* BareFileDialog */
    char     filters[1024];    /* as the app wrote them, cut like SDL's */
} BareHeadlessDialog;
const BareHeadlessDialog *bare__headless_dialog(void);   /* the oldest one without an answer, NULL: none */
void         bare__headless_answer(const char *path);    /* NULL: cancelled. For the oldest dialog, or if none is open the next one */
bool         bare__headless_unanswered(void);            /* also after bare_quit, if one was open then */
bool         bare__headless_dialog_lost(void);           /* one had no answer yet when its window closed. Until the next bare__headless_drive */

/* What a driver asks the rest of Bare. */
void        *bare__window_main(void);                    /* bare_window's, NULL: there is none (any more) */
int          bare__window_drops(void *platform_self);    /* dropped files that the app didn't ask for yet */
BareContext *bare__window_ctx(void *platform_self);      /* bare.c; NULL: no such window */
const char  *bare__window_title(void *platform_self);
extern bool  bare__time_asked;                           /* bare_time or bare_dt was called since the driver cleared it. Of the main thread, as these calls are */
float        bare__window_zoom(void *platform_self);     /* the platform's logical pixels in one of the app's */
/* Something is being loaded. This ends when its wake is sent, not when a frame shows it, and that can be in the middle of a turn. So a
 * turn with wait < 0 asks these two first, then bare__headless_rest(0): only when all three say no is the app settled. */
bool         bare__pictures_busy(void);                  /* picture.c */
bool         bare__videos_busy(void);                    /* video.c */
