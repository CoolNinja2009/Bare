/*
 * bare_backend.h: advanced header. The platform and renderer interfaces a
 * backend implements. See docs/ARCHITECTURE.md §10.
 */
#ifndef BARE_BACKEND_H
#define BARE_BACKEND_H

#include "bare_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* BareEvent lives in bare_core.h: the core consumes it (bare_ctx_event). */

typedef enum BareNativeKind {
    BARE_NATIVE_SDL_WINDOW = 1,
    BARE_NATIVE_HWND = 2          /* Windows: the window's HWND */
} BareNativeKind;

enum {
    BARE_WINDOW_TRANSPARENT = 1, BARE_WINDOW_FRAMELESS = 2,
    BARE_WINDOW_TOPMOST = 4, BARE_WINDOW_NO_FOCUS = 8, BARE_WINDOW_NO_TASKBAR = 16,
    BARE_WINDOW_CLICK_THROUGH = 32, BARE_WINDOW_SQUARE = 64, BARE_WINDOW_FIXED = 128,
    BARE_WINDOW_MAXIMIZED = 256
};

/* A display. Positions are the desktop's: physical pixels on Windows. */
typedef struct BareMonitorInfo {
    uint32_t id;              /* the same for a display each time it's connected; never 0 */
    int      x, y, w, h;      /* the whole of it */
    int      wx, wy, ww, wh;  /* its work area: without the taskbar */
    float    scale, refresh;
    bool     primary;
} BareMonitorInfo;

/* One per window: `self` is the window. Functions about the whole app (events, clipboard, clock, cursor, wake,
 * monitors, quit) ignore it. */
typedef struct BarePlatform {
    void *self;               /* set by whoever opens the window, to what open_window returned */
    /* Opens a window, hidden; show_window reveals it after its first frame is drawn. The first one also starts the
     * platform. flags: BARE_WINDOW_* bits. scale: the one its logical size is meant for (0 = the primary's). NULL: failed. */
    void  *(*open_window)(int width, int height, const char *title, unsigned flags, float scale);
    void   (*show_window)(void *self);
    void   (*hide_window)(void *self);
    void   (*close_window)(void *self);
    void   (*quit)(void);                                    /* after the last window: ends the platform */
    /* Fills `out` with up to `max` events. If none are queued, blocks up to
     * `wait` seconds (0 = don't block, < 0 = until something happens).
     * windows[i] is the window out[i] belongs to, NULL for the app's own. */
    int    (*poll_events)(BareEvent *out, void **windows, int max, double wait);
    void   (*wake)(void *self);                              /* thread-safe */
    void   (*window_size)(void *self, float *width, float *height, float *scale);
    double (*time)(void *self);                              /* seconds, monotonic */
    void   (*set_cursor)(void *self, BareCursor cursor);
    void   (*set_title)(void *self, const char *title);
    const char *(*clipboard_get)(void *self);
    void   (*clipboard_set)(void *self, const char *text);
    /* Text fields: deliver TEXT and COMPOSITION events while on; `caret` is in
     * logical window pixels (the IME's window goes under it). Called again
     * when the caret moves. */
    void   (*start_text_input)(void *self, BareTextInputKind kind, BareRect caret);
    void   (*stop_text_input)(void *self);
    void  *(*native)(void *self, BareNativeKind what);
    /* The system's file dialog, without blocking: the answer comes back from
     * poll_events as a BARE_EVENT_FILE_CHOSEN with this `request`. kind: 0
     * open, 1 save, 2 folder. filters: "Markdown:md;markdown|Text:txt" or
     * NULL. NULL if the platform has none. */
    void   (*file_dialog)(void *self, uint64_t request, int kind, const char *filters, const char *path);
    /* Window controls for apps that draw their own title bar. NULL if the
     * platform has none. */
    void   (*minimize)(void *self);
    void   (*maximize)(void *self);                          /* toggles maximised / restored */
    bool   (*maximized)(void *self);
    void   (*set_size)(void *self, int width, int height, bool maximized);   /* logical pixels, in the middle of the display */
    void   (*set_min_size)(void *self, int width, int height);   /* logical pixels */
    /* Frameless windows: the platform asks what's at a point of the window
     * (logical pixels) when the mouse is there: 1 = an area that moves the
     * window (a title bar), 0 = the app's. Called on the main thread. */
    void   (*set_drag_query)(void *self, int (*query)(void *user, float x, float y), void *user);
    /* The desktop behind the window (bare_window_backdrop): starts on the
     * first call; RGBA8 pixels when a new picture arrived since the last
     * call, else NULL (valid until the next call). NULL if unsupported. */
    const void *(*backdrop)(void *self, int *width, int *height);
    /* bare_window_backdrop_mode: 0 resting (refresh_ms: a quick look this
     * often, 0 none), 1 live (out of capture the whole time), 2 off (stopped:
     * no capture at all, an ordinary window). NULL if unsupported. */
    void   (*backdrop_mode)(void *self, int mode, int refresh_ms);
    /* Windows' move and resize loops block the event poll until the mouse is
     * let go. The platform calls `live` from inside them (main thread) with
     * BARE_EVENT_RESIZE as the size changes and BARE_EVENT_EXPOSE when a frame
     * is due, so the app can keep drawing. NULL if not needed. */
    void   (*set_live)(void (*live)(void *user, void *window, const BareEvent *e), void *user);
    /* Puts the (still hidden) window inside another program's window, filling
     * it (bare_window_with .parent). NULL if the platform can't. */
    bool   (*set_parent)(void *self, uintptr_t parent);
    /* Platforms that own the main loop set this; others leave it NULL. */
    void   (*run)(void *self, void (*frame)(void *ctx), void *ctx);
    /* The Beater (src/beater.c): shows the still hidden window at once with this picture (physical pixels, rows
     * top first), drawn without the GPU, before the renderer claims the window. False, and the window stays
     * hidden, if the picture isn't the window's size or the platform can't. NULL if unsupported. */
    bool   (*show_picture)(void *self, const void *pixels, int width, int height, int pitch, bool bgra);
    /* The GPU showed frames in this window, and show_picture shows the next ones: from here on they need a place of their own,
     * because Windows ignores GDI in a window that had a flip model swap chain. False: the GPU's frames show again. NULL if unsupported. */
    void   (*picture_pane)(void *self, bool on);
    int    (*monitors)(BareMonitorInfo *out, int max);
    /* The window's content, position and size, in the desktop's units. */
    void   (*rect)(void *self, int *x, int *y, int *w, int *h);
    void   (*set_rect)(void *self, int x, int y, int w, int h);
    void   (*focus)(void *self);                             /* asks for the keyboard */
    void   (*click_through)(void *self, bool on);
    void   (*pace)(void);                                    /* waits for the desktop's next frame */
    /* bare_window_blur: the system blurs what is behind these boxes (physical pixels, opacity as it is). Called right after
     * a frame is presented, so both change together, and once before with n = 0 to ask whether it works. NULL if it can't. */
    bool   (*blur)(void *self, const BareBlurBox *boxes, int n);
} BarePlatform;

/* A frame as presented: rows top first, `pitch` bytes apart, 8-bit BGRA or
 * RGBA (alpha meaningless), physical pixels. Valid only during the call. */
typedef void (*BareFrameSink)(void *user, const void *pixels, int width, int height, int pitch, bool bgra);

enum { BARE_RENDER_NO_WAIT = 1, BARE_RENDER_RESOURCES = 2 /* only make what the list brings, draw nothing */ };

/* `self` is a window's part of the renderer; init makes the first one. */
typedef struct BareRenderer {
    void *self;
    void *(*init)(const BarePlatform *platform);   /* the first window's `self`, or NULL; shutdown after either */
    /* Uploads, draw, present. flags: BARE_RENDER_* bits. False: NO_WAIT was given and no image was free, so nothing
     * was shown (resources are up to date either way). */
    bool (*render)(void *self, const BareDrawList *list, unsigned flags);
    void (*shutdown)(void *self);
    /* From the next render on, read every frame back and hand it to `sink`
     * (NULL stops). Slow (waits for the GPU each frame): for recording video
     * (BARE_RECORD), not for normal frames. NULL if the renderer can't. */
    void (*read_frames)(void *self, BareFrameSink sink, void *user);
    /* Whether passes and draws can trace rays through scenes (after init).
     * NULL: never (scene ops are ignored). */
    bool (*ray_tracing)(void *self);
    /* Reads back the last frame rendered and hands it to `sink` once (waits for the GPU). For the Beater's
     * snapshot at quit. NULL if the renderer can't. */
    void (*last_frame)(void *self, BareFrameSink sink, void *user);
    /* Another window on the same device: its `self`, or NULL. NULL if the renderer draws one window only. */
    void *(*add_window)(const BarePlatform *platform);
    void (*remove_window)(void *self);
    void (*capture)(void *self);             /* BARE_CAPTURE's pictures are of this window */
    /* .desktop_glass: glass bends these pixels (RGBA8) with the window's own drawn over them. NULL pixels: off. */
    void (*set_desktop)(void *self, const void *pixels, int width, int height);
    /* In place of init, for a first window that must have its first frame at once: returns before the GPU is ready. Until then
     * render draws on the CPU and shows the result with BarePlatform.show_picture. NULL if the renderer can't. */
    void *(*init_early)(const BarePlatform *platform);
    /* After init_early: the GPU became ready and waits for the next render. The platform's wake comes with it. */
    bool (*pending)(void);
    /* bare_window_cpu: the seconds until the renderer wants a frame to change between the CPU and the GPU. Below 0: never. */
    double (*rests_in)(void);
} BareRenderer;

#ifdef __cplusplus
}
#endif

#endif /* BARE_BACKEND_H */
