/* bare.c: the simple API (bare_window, bare_frame, bare_run, bare_quit) on top
 * of the core context and the backend chosen at build time (ARCHITECTURE §3). */
#include "bare/bare_backend.h"
#include "backend/record.h"
#include "beater.h"
#include "filemap.h"
#include "place.h"
#include "backend/uia.h"
#include "backend/headless/headless.h"
#include "test/run.h"
#ifdef _WIN32
#include "backend/contrast.h"
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bare__pictures_stop(void);   /* picture.c */
void bare__videos_stop(void);     /* video.c */
void bare__sound_virtual(bool on); /* sound: plays follow the fixed clock, unheard. In a test they always do */

BarePlatform bare__sdl3_platform(void);
#ifdef BARE_RENDERER_DILIGENT
BareRenderer bare__diligent_renderer(void);   /* bare_rt: Diligent's Vulkan, with ray tracing */
static BareRenderer pick_renderer(void) { return bare__diligent_renderer(); }   /* window_make refuses BARE_TEST */
static void bare__renderer_cpu(bool on) { (void)on; }
static bool bare__renderer_cpu_wanted(void) { return false; }
static void bare__renderer_low_power(bool on) { (void)on; }
#else
BareRenderer bare__sdl3gpu_renderer(void);
static BareRenderer pick_renderer(void) { return bare__headless() ? bare__headless_renderer() : bare__sdl3gpu_renderer(); }
void bare__sdl3gpu_cpu(bool on);
bool bare__sdl3gpu_cpu_wanted(void);
void bare__sdl3gpu_low_power(bool on);
#define bare__renderer_cpu bare__sdl3gpu_cpu
#define bare__renderer_cpu_wanted bare__sdl3gpu_cpu_wanted
#define bare__renderer_low_power bare__sdl3gpu_low_power
#endif

/* BARE_TEST: the app runs with nothing on the desktop (src/backend/headless/). */
static BarePlatform pick_platform(void) { return bare__headless() ? bare__headless_platform() : bare__sdl3_platform(); }

#define MAX_EVENTS  256
#define MAX_WINDOWS 64
#define MAX_MONITORS 16

/* One window. The fields a frame changes are its own; what the app has once is in `app`. */
typedef struct Win {
    BareWindow    id;                 /* 0: this slot is free */
    BareContext  *ctx;
    BarePlatform  platform;           /* .self is this window */
    void         *target;             /* its part of the renderer */
    char          title[256];         /* cut off when longer: for tests */
    bool          hidden, shown;      /* hidden: the app wants it so; shown: on screen, after its first frame */
    bool          prepared;           /* BareWindowOptions.prepared, until bare_window_start: it draws, but nobody sees it */
    bool          continuous, dirty;
    bool          skipped;            /* dirty, but the app didn't bare_use it last time: not worth staying awake for */
    bool          focused, see_through, desktop_glass;
    bool          close_guard, close_asked;   /* bare_window_guard_close: the close button only asks */
    float         width, height, scale;
    float         zoom;               /* BareWindowOptions.zoom: logical pixels = the system's / zoom */
    double        time, prev_time;    /* of its last two frames */
    long          drawn_in;           /* app.frames of its last frame */
    BarePlace     place;
    BareTextInputKind text_input;     /* what the platform was last told */
    BareRect      text_rect;
    BareId        chosen_id;          /* a file dialog's answer, shown for one frame */
    char          chosen[4096];
    int           chosen_frames;
    bool          files_over;         /* dragged files are above it */
    char          dropped[8][4096];   /* files dropped on the window, one handed out a frame */
    int           drops, drop_shown;
    BareImage     backdrop;           /* bare_window_backdrop's image */
    int           backdrop_w, backdrop_h;
    int           backdrop_mode, backdrop_ms;
    BareBlurBox  *blur;               /* bare_window_blur's boxes, physical pixels; the platform gets them with the frame */
    int           blur_n, blur_cap;
    bool          blur_on, blur_failed;
#ifdef BARE_SCREEN_READER
    BareUia      *uia;                /* screen readers (UI Automation, AT-SPI) */
#endif
} Win;

static struct {
    bool          open;               /* the platform, the GPU device and `root` are up */
    BareContext  *root;               /* owns what windows share, so it outlives any of them */
    BarePlatform  platform;
    BareRenderer  renderer;
    Win          *wins[MAX_WINDOWS];
    uint32_t      made;               /* windows ever made: no handle comes back */
    Win          *main;               /* bare_window's; NULL when every window is a bare_window_new */
    Win          *cur;                /* what calls act on; &none when nothing is */
    Win          *probe;              /* BARE_CAPTURE, BARE_RECORD and BARE_EVENTS are about this one */
    Win          *hover;              /* the mouse was last here: its cursor counts */
    bool          in_frame, quit;     /* in_frame: cur's frame is open */
    bool          paced, presented;   /* this app frame: a window waited for vsync; anything was drawn */
    double        start, time, prev_time;
    int           capture_frames;     /* BARE_CAPTURE: frames left before quitting */
    const char   *record_path;        /* BARE_RECORD: the video being written */
    int           record_fps;
    long          record_frames;      /* frames left to record before quitting */
    BareRecorder *recorder;           /* opened on the first frame, when its size is known */
    double        fixed_dt;           /* BARE_FIXED_DT: seconds per frame, whatever the clock says */
    const char   *script;             /* BARE_EVENTS: input to play, by frame (see play_script) */
    long          script_last;        /* its last frame: until then frames don't wait, on any clock */
    long          frames;             /* frames begun */
    int           script_up[5], script_ups, script_up_mods;   /* a scripted chord, released the frame after */
    BareEvent     events[MAX_EVENTS];
    void         *event_windows[MAX_EVENTS];
    int           event_at, event_n;  /* events[event_at] is the next one: a chord can leave some for the next frame */
    BareMonitorInfo monitors[MAX_MONITORS];
    int           monitor_count;
    bool          monitors_known, monitors_event, monitors_changed;
    void        (*run_frame)(void *user);   /* bare_run's frame, drawn from move/resize loops too */
    void         *run_user;
    bool          in_live;
    bool          no_snapshot;        /* BareWindowOptions.no_snapshot */
    Win          *early;              /* bare_window_early: the window is there, the renderer is not */
    char          beater_path[1024];  /* the Beater's snapshot; empty = off */
} app;

static Win none;   /* never changed: what cur is when no window is current */

static Win *cur(void) { return app.cur ? app.cur : &none; }

static Win *find(BareWindow id) {
    for (int i = 0; id && i < MAX_WINDOWS; i++) if (app.wins[i] && app.wins[i]->id == id) return app.wins[i];
    return NULL;
}

static void touch(Win *w) { w->dirty = true, w->skipped = false; }
static void touch_all(void) {
    for (int i = 0; i < MAX_WINDOWS; i++) if (app.wins[i]) touch(app.wins[i]);
}
static bool several(void) {
    int n = 0;
    for (int i = 0; i < MAX_WINDOWS; i++) n += app.wins[i] != NULL;
    return n > 1;
}

/* picture.c: whether what was last asked for at `used` is still on this window's picture. */
bool bare__window_shows(BareWindow id, double used) {
    const Win *w = find(id);
    return w && !w->hidden && used >= (app.in_frame && app.cur == w ? w->prev_time : w->time);
}
BareWindow bare__window_current(void) { return cur()->id; }

/* backend/headless: a driver knows windows as the platform does. */
static Win *find_self(const void *self) {
    for (int i = 0; self && i < MAX_WINDOWS; i++) if (app.wins[i] && app.wins[i]->platform.self == self) return app.wins[i];
    return NULL;
}
BareContext *bare__window_ctx(void *platform_self) { const Win *w = find_self(platform_self); return w ? w->ctx : NULL; }
const char *bare__window_title(void *platform_self) { const Win *w = find_self(platform_self); return w ? w->title : NULL; }
void *bare__window_main(void) { return app.main ? app.main->platform.self : NULL; }
int bare__window_drops(void *platform_self) { const Win *w = find_self(platform_self); return w ? w->drops : 0; }
float bare__window_zoom(void *platform_self) { const Win *w = find_self(platform_self); return w ? w->zoom : 1; }
static void keep_title(Win *w, const char *title) { snprintf(w->title, sizeof w->title, "%s", title ? title : ""); }

/* Screen readers: what they asked for goes in before the frame, the new tree out after it. */
static void a11y_begin(void) {
#ifdef BARE_SCREEN_READER
    bare__uia_frame_begin(cur()->uia);
#endif
}
static void a11y_end(void) {
#ifdef BARE_SCREEN_READER
    bare__uia_frame_end(cur()->uia);
#endif
}

static const char *clip_get(void *user) { (void)user; return app.platform.clipboard_get(NULL); }
static void clip_set(void *user, const char *text) { (void)user; app.platform.clipboard_set(NULL, text); }

static int drag_query(void *user, float x, float y) {
    const Win *w = user;
    return bare_ctx_window_drag(w->ctx, (BareVec2){ x / w->zoom, y / w->zoom });
}

/* BARE_RECORD=out.mp4: the app runs on a fixed clock (BARE_RECORD_FPS frames
 * a second, default 60) for BARE_RECORD_SECONDS (default 10), every frame is
 * read back and encoded, then it quits. The clock is the video's, not the
 * wall's, so the video is smooth however slowly frames are made, and the same
 * on every run. Input is ignored, as with BARE_FIXED_DT; BARE_EVENTS still
 * plays. */
static void record_sink(void *user, const void *pixels, int width, int height, int pitch, bool bgra) {
    (void)user;
    if (!app.record_path) return;
    if (!app.recorder) {
        app.recorder = bare__record_open(app.record_path, width & ~1, height & ~1, app.record_fps);
        if (!app.recorder) { app.record_path = NULL; return; }
        fprintf(stderr, "bare: recording %ld frames (%dx%d, %d fps) to %s\n", app.record_frames,
                width & ~1, height & ~1, app.record_fps, app.record_path);
    }
    if (!bare__record_frame(app.recorder, pixels, pitch, bgra)) app.quit = true;
}

static void record_start(void) {
    const char *path = getenv("BARE_RECORD");
    if (!path || !*path) return;
    if (!app.renderer.read_frames) {
        fprintf(stderr, "bare: BARE_RECORD: this renderer can't read frames back\n");
        return;
    }
    const char *fps = getenv("BARE_RECORD_FPS"), *secs = getenv("BARE_RECORD_SECONDS");
    app.record_fps = fps && atoi(fps) > 0 ? atoi(fps) : 60;
    double seconds = secs && atof(secs) > 0 ? atof(secs) : 10.0;
    app.record_frames = (long)ceil(seconds * app.record_fps);
    app.record_path = path;
    if (app.fixed_dt <= 0) app.fixed_dt = 1.0 / app.record_fps;
    app.renderer.read_frames(app.probe->target, record_sink, NULL);
}

static void record_stop(void) {
    if (!app.recorder) return;
    long frames = bare__record_close(app.recorder);
    app.recorder = NULL;
    fprintf(stderr, "bare: recorded %ld frames (%.2f s) to %s\n", frames, (double)frames / app.record_fps,
            app.record_path ? app.record_path : "the video");
}

/* The Beater (src/beater.c): last session's final frame on screen before the GPU is up. Off for runs that must be
 * the same every time (captures, recordings, scripts), see-through windows and windows inside another program. */
static void beater_show(Win *win, const char *title, unsigned flags, uintptr_t parent) {
    const char *off = getenv("BARE_BEATER");
    if (app.no_snapshot || (off && !strcmp(off, "0")) || (flags & BARE_WINDOW_TRANSPARENT) || parent ||
        getenv("BARE_CAPTURE") || getenv("BARE_RECORD") || getenv("BARE_FIXED_DT") || getenv("BARE_EVENTS") ||
        !app.platform.show_picture || !app.renderer.last_frame ||
        !bare__beater_path(title, app.beater_path, sizeof app.beater_path)) {
        app.beater_path[0] = 0;
        return;
    }
    if (win->prepared) return;   /* the picture of the last frame is still saved at the end */
    int w = 0, h = 0;
    bool bgra = false;
    void *pixels = bare__beater_load(app.beater_path, &w, &h, &bgra);
    if (pixels && app.platform.show_picture(win->platform.self, pixels, w, h, w * 4, bgra)) win->shown = true;
    free(pixels);
}

static void beater_sink(void *user, const void *pixels, int width, int height, int pitch, bool bgra) {
    (void)user;
    bare__beater_save(app.beater_path, pixels, width, height, pitch, bgra);
}

static void learn_monitors(void) {
    app.monitor_count = app.platform.monitors ? app.platform.monitors(app.monitors, MAX_MONITORS) : 0;
    app.monitors_known = true;
}

/* Puts an anchored window where it belongs, if it isn't there. */
static void settle(Win *w) {
    if (!w->place.anchored || !app.platform.set_rect) return;
    if (!app.monitors_known) learn_monitors();
    const BareMonitorInfo *m = bare__place_monitor(app.monitors, app.monitor_count, w->place.monitor);
    if (!m) return;
    int want[4], x, y, wide, high;
    bare__place(&w->place, m, w->zoom, want);
    app.platform.rect(w->platform.self, &x, &y, &wide, &high);
    if (x != want[0] || y != want[1] || wide != want[2] || high != want[3])
        app.platform.set_rect(w->platform.self, want[0], want[1], want[2], want[3]);
}

/* Capturing the desktop for a window nobody sees would be wasted. */
static void desktop_mode(Win *w) {
    if (app.platform.backdrop_mode && (w->desktop_glass || w->backdrop_mode))
        app.platform.backdrop_mode(w->platform.self, w->hidden ? BARE_BACKDROP_OFF : w->backdrop_mode, w->backdrop_ms);
}

static void drop_window(Win *w) {
    if (app.cur == w) {
        /* What it made this frame may be shared: only its picture is dropped. */
        if (app.in_frame) app.renderer.render(w->target, bare_ctx_end(w->ctx, NULL), BARE_RENDER_RESOURCES);
        app.in_frame = false;
        app.cur = NULL;
        bare_ctx_make_current(app.root);
    }
#ifdef BARE_SCREEN_READER
    bare__uia_stop(w->uia);
#endif
    if (w->backdrop) bare_image_free(w->backdrop);
    free(w->blur);
    if (w->ctx) bare_ctx_destroy(w->ctx);
    if (!bare_ctx_current()) bare_ctx_make_current(app.root);
    if (app.renderer.remove_window && w->target) app.renderer.remove_window(w->target);
    app.platform.close_window(w->platform.self);
    for (int i = 0; i < MAX_WINDOWS; i++) if (app.wins[i] == w) app.wins[i] = NULL;
    for (int i = app.event_at; i < app.event_n; i++)   /* events it hasn't had yet */
        if (app.event_windows[i] == w->platform.self) app.events[i].kind = BARE_EVENT_NONE, app.event_windows[i] = NULL;
    if (app.main == w) app.main = NULL;
    if (app.probe == w) app.probe = NULL;
    if (app.hover == w) app.hover = NULL;
    free(w);
}

/* The first window also starts the platform, the GPU device and what windows share. */
static bool app_start(const BarePlatform *platform, void **target, bool soon) {
    if (!(*target = (soon && app.renderer.init_early ? app.renderer.init_early : app.renderer.init)(platform))) return false;
    BareConfig config;
    memset(&config, 0, sizeof config);
    config.map_file = bare__file_map;
    config.unmap_file = bare__file_unmap;
    if (!(app.root = bare_ctx_create(&config))) return false;
    if (bare__headless()) bare__test_watch(app.root);   /* the windows' contexts get it from this one */
    app.start = app.platform.time(NULL);
    const char *capture = getenv("BARE_CAPTURE");
    /* BARE_CAPTURE: save frame BARE_CAPTURE_FRAMES (default 2) to a .bmp and quit. */
    const char *frames = getenv("BARE_CAPTURE_FRAMES");
    app.capture_frames = capture && *capture ? (frames && atoi(frames) > 0 ? atoi(frames) : 2) : 0;
    /* BARE_FIXED_DT: frame n starts at n * dt seconds, so a capture of something
     * animated is the same picture on every run (and comparable to a browser
     * driven by the same clock). */
    const char *fixed = getenv("BARE_FIXED_DT");
    app.fixed_dt = fixed ? atof(fixed) : 0;
    if (app.fixed_dt < 0) app.fixed_dt = 0;
    app.script = getenv("BARE_EVENTS");
    /* Played on the real clock too (no BARE_FIXED_DT), the script must not wait for input that only it brings. */
    app.script_last = 0;
    for (const char *p = app.script; p && *p; p++) {
        long frame;
        if ((p == app.script || p[-1] == ';' || p[-1] == ' ') && sscanf(p, "%ld:", &frame) == 1 && frame > app.script_last)
            app.script_last = frame;
    }
    app.open = true;
    return true;
}

/* BARE_CAPTURE, BARE_RECORD and BARE_EVENTS are about the first window, or the one whose title is BARE_WINDOW. */
static void choose_probe(Win *w, const char *title) {
    const char *asked = getenv("BARE_WINDOW");
    if (app.probe || (asked && *asked && (!title || strcmp(asked, title)))) return;
    app.probe = w;
    if (app.renderer.capture) app.renderer.capture(w->target);
    record_start();
    bare__sound_virtual(app.fixed_dt > 0);
}

/* The first frames can come from the CPU while the driver starts (src/backend/sdl3/soft.c). Not for runs that must be the same
 * every time. BARE_SOFT=0 turns it off. BARE_SOFT=only never uses the GPU, also in captures: to compare the two. */
static bool first_frames_on_cpu(const Win *w, const BareWindowOptions *o) {
    bool shows = app.platform.show_picture || bare__headless();   /* headless it only answers what a normal start would do */
    const char *soft = getenv("BARE_SOFT");
    if (soft && !strcmp(soft, "only")) return true;
    if (bare__renderer_cpu_wanted()) return !w->hidden && !o->transparent && !o->parent && shows;
    return !(soft && !strcmp(soft, "0")) && !w->prepared && !w->hidden && !o->transparent && !o->parent && shows &&
           !getenv("BARE_CAPTURE") && !getenv("BARE_RECORD") && !getenv("BARE_FIXED_DT") && !getenv("BARE_EVENTS");
}

static void end_start(Win *w) {   /* the first window failed: as if nothing was opened */
    app.platform.quit();   /* closes the window too */
    memset(&app, 0, sizeof app);
    free(w);
}

/* The window itself, and the start picture of the first one. It does not wait for the GPU. */
static Win *window_make(const BareWindowOptions *o, bool is_main) {
    bool first = !app.open;
    if (first) {
        if (bare__headless()) bare__test_mark("window", NULL);
#ifdef BARE_RENDERER_DILIGENT
        if (bare__headless()) {
            bare__test_start();
            bare__test_refuse("bare test doesn't work with bare_rt yet");
            fprintf(stderr, "bare: tests don't work with bare_rt yet; link bare\n");   /* a tested app may have started it */
            return NULL;
        }
#endif
        if (bare__headless()) bare__test_start();   /* before the renderer: its options say which one */
        app.platform = pick_platform();
        app.renderer = pick_renderer();
    }
    Win *w = calloc(1, sizeof *w);
    if (!w) return NULL;
    keep_title(w, o->title ? o->title : "Bare");   /* as the platform names it */
    float width = o->width > 0 ? (float)o->width : 1280, height = o->height > 0 ? (float)o->height : 800;
    unsigned flags = (o->transparent ? BARE_WINDOW_TRANSPARENT : 0) | (o->frameless ? BARE_WINDOW_FRAMELESS : 0) |
                     (o->topmost ? BARE_WINDOW_TOPMOST : 0) | (o->no_focus ? BARE_WINDOW_NO_FOCUS : 0) |
                     (o->no_taskbar ? BARE_WINDOW_NO_TASKBAR : 0) | (o->square ? BARE_WINDOW_SQUARE : 0) |
                     (o->fixed ? BARE_WINDOW_FIXED : 0) | (o->click_through ? BARE_WINDOW_CLICK_THROUGH : 0) |
                     (o->maximized ? BARE_WINDOW_MAXIMIZED : 0);
    w->zoom = o->zoom > 0 ? o->zoom : 1;
    w->hidden = o->hidden;
    w->prepared = o->prepared;
    w->see_through = o->transparent;
    w->desktop_glass = o->desktop_glass && o->transparent && app.renderer.set_desktop && app.platform.backdrop;
    w->place = (BarePlace){ .anchored = o->monitor || o->anchor || o->x != 0 || o->y != 0 || o->over_taskbar,
                            .over_taskbar = o->over_taskbar, .monitor = o->monitor, .anchor = o->anchor,
                            .x = o->x, .y = o->y, .w = width, .h = height };
    float scale = 0;
    if (w->place.anchored) {
        if (!app.monitors_known) learn_monitors();
        const BareMonitorInfo *m = bare__place_monitor(app.monitors, app.monitor_count, o->monitor);
        if (m) scale = m->scale;
    }
    w->platform = app.platform;
    w->platform.self = app.platform.open_window((int)(width * w->zoom + 0.5f), (int)(height * w->zoom + 0.5f), o->title,
                                                flags, scale);
    if (!w->platform.self) {
        if (first) end_start(w);
        else free(w);
        return NULL;
    }
    if (app.platform.set_drag_query) app.platform.set_drag_query(w->platform.self, drag_query, w);
    /* Before the renderer, so the swap chain starts at the host's size. */
    if (o->parent && (!app.platform.set_parent || !app.platform.set_parent(w->platform.self, o->parent))) {
        if (first) end_start(w);
        else app.platform.close_window(w->platform.self), free(w);
        return NULL;
    }
    settle(w);
    if (first && is_main) beater_show(w, o->title, flags, o->parent);   /* while the GPU device is still being made */
    return w;
}

static Win *window_open(const BareWindowOptions *o, bool is_main) {
    bool first = !app.open;
    int slot = 0;
    while (slot < MAX_WINDOWS && app.wins[slot]) slot++;
    if (slot == MAX_WINDOWS) { fprintf(stderr, "bare: too many windows (%d)\n", MAX_WINDOWS); return NULL; }
    if (!first && !app.renderer.add_window) {
        fprintf(stderr, "bare: this renderer draws one window only\n");
        return NULL;
    }
    Win *w = app.early ? app.early : window_make(o, is_main);
    app.early = NULL;
    if (!w) return NULL;
    bool ok;
    if (first) {
        bool soon = first_frames_on_cpu(w, o);
#ifdef _WIN32   /* init_early does it nowhere else */
        if (bare__headless()) bare__test_first(soon);
#endif
        ok = app_start(&w->platform, &w->target, soon);
    } else {
        ok = (w->target = app.renderer.add_window(&w->platform)) != NULL;
    }
    if (ok) ok = (w->ctx = bare_ctx_create_shared(app.root)) != NULL;
    if (!ok) {
        if (first) {
#ifndef BARE_RENDERER_DILIGENT
            if (bare__headless() && bare__headless_refusal()) bare__test_refuse(bare__headless_refusal());
#endif
            if (app.root) bare_ctx_destroy(app.root);
            app.renderer.shutdown(w->target);
            end_start(w);
        } else {
            if (w->target) app.renderer.remove_window(w->target);
            app.platform.close_window(w->platform.self);
            free(w);
        }
        return NULL;
    }
    w->id = ++app.made;
    app.wins[slot] = w;
    if (is_main) app.main = w;
    bare_ctx_set_clipboard(w->ctx, clip_get, clip_set, NULL);
    if (w->see_through && !is_main) bare_ctx_set_clear(w->ctx, (BareColor){ 0, 0, 0, 0 });
#ifdef BARE_SCREEN_READER
    if (app.platform.native && !bare__headless())   /* `wake` is about the app, so a late call from a screen reader's thread is harmless */
        w->uia = bare__uia_start(app.platform.native(w->platform.self, BARE_SCREEN_READER), w->ctx, app.platform.wake, NULL);
#endif
    if (o->click_through && app.platform.click_through) app.platform.click_through(w->platform.self, true);
    if ((o->min_width > 0 || o->min_height > 0) && app.platform.set_min_size)
        app.platform.set_min_size(w->platform.self, (int)(o->min_width * w->zoom + 0.5f), (int)(o->min_height * w->zoom + 0.5f));
    app.platform.window_size(w->platform.self, &w->width, &w->height, &w->scale);
    w->width /= w->zoom, w->height /= w->zoom, w->scale *= w->zoom;
    w->time = w->prev_time = app.time;
    w->drawn_in = -1;
    if (w->hidden) desktop_mode(w);
    choose_probe(w, o->title);
    touch(w);
    if (!app.in_frame) {   /* resources made before the first frame go to the shared pool through it */
        app.cur = w;
        bare_ctx_make_current(w->ctx);
    }
    return w;
}

bool bare_window(int width, int height, const char *title) {
    return bare_window_with(.width = width, .height = height, .title = title);
}

bool bare_window_transparent(int width, int height, const char *title) {
    return bare_window_with(.width = width, .height = height, .title = title, .transparent = true);
}

void bare_prepare(void) {
    if (!app.open && !bare__headless()) (void)pick_renderer();   /* the renderer starts its device thread when it is made */
}

bool bare_window_with_(const BareWindowOptions *o) {
    if (app.main) return true;
    if (!app.open && !app.early) app.no_snapshot = o->no_snapshot;
    return window_open(o, true) != NULL;
}

static void end_frame(void);

/* The size of the window as the platform has it now. */
static void learn_size(Win *w) {
    app.platform.window_size(w->platform.self, &w->width, &w->height, &w->scale);
    w->width /= w->zoom, w->height /= w->zoom, w->scale *= w->zoom;
}

void bare_window_start(void) {
    Win *w = cur();
    if (!w->id || !w->prepared) return;
    if (app.in_frame) end_frame();
    w->prepared = false;
    touch(w);
    app.start = app.platform.time(NULL) - app.time;
    learn_size(w);   /* the display can be different now */
}

bool bare_window_early_(const BareWindowOptions *o) {
    if (app.open || app.early) return true;
    app.no_snapshot = o->no_snapshot;
    app.early = window_make(o, true);
    if (!app.early) app.no_snapshot = false;
    return app.early != NULL;
}

BareWindow bare_window_new_(const BareWindowOptions *o) {
    const Win *w = window_open(o, false);
    return w ? w->id : 0;
}

void bare_window_free(BareWindow id) {
    Win *w = find(id);
    if (w) drop_window(w);
}
bool bare_window_open(BareWindow id) { return find(id) != NULL; }

void bare_window_show(BareWindow id, bool on) {
    Win *w = find(id);
    if (!w || w->hidden == !on) return;
    w->hidden = !on;
    desktop_mode(w);
    if (on) {   /* on screen once its next frame is drawn, never with an old one */
        settle(w);
        touch(w);
    } else if (w->shown) {
        app.platform.hide_window(w->platform.self);
        w->shown = false;
        bare_ctx_event(w->ctx, &(BareEvent){ .kind = BARE_EVENT_MOUSE_LEAVE });
    }
}
bool bare_window_shown(BareWindow id) { const Win *w = find(id); return w && !w->hidden; }
void bare_window_focus(BareWindow id) {
    const Win *w = find(id);
    if (w && !w->hidden) app.platform.focus(w->platform.self);
}
bool bare_window_focused(BareWindow id) { const Win *w = find(id); return w && w->focused; }

void bare_window_resize(BareWindow id, float width, float height) {
    Win *w = find(id);
    if (!w || !(width > 0) || !(height > 0)) return;
    w->place.w = width, w->place.h = height;
    if (w->place.anchored) { settle(w); return; }
    int x, y, wide, high;
    app.platform.rect(w->platform.self, &x, &y, &wide, &high);
    app.platform.set_rect(w->platform.self, x, y, (int)lroundf(width * w->scale), (int)lroundf(height * w->scale));
}

void bare_window_anchor(BareWindow id, uint32_t monitor, BareAnchor anchor, float x, float y) {
    Win *w = find(id);
    if (!w) return;
    if (!w->place.anchored) w->place.w = w->width, w->place.h = w->height;   /* the user may have resized it */
    w->place.anchored = true;
    w->place.monitor = monitor, w->place.anchor = anchor;
    w->place.x = x, w->place.y = y;
    settle(w);
}

void bare_window_place(BareWindow id, BareRect r) {
    Win *w = find(id);
    if (!w) return;
    if (!app.monitors_known) learn_monitors();
    float scale = w->scale;
    for (int i = 0; i < app.monitor_count; i++) {   /* the scale of where it goes, not of where it is */
        const BareMonitorInfo *m = &app.monitors[i];
        if (r.x >= (float)m->x && r.x < (float)(m->x + m->w) && r.y >= (float)m->y && r.y < (float)(m->y + m->h))
            scale = m->scale * w->zoom;
    }
    w->place.anchored = false;
    w->place.w = r.w, w->place.h = r.h;
    app.platform.set_rect(w->platform.self, (int)lroundf(r.x), (int)lroundf(r.y), (int)lroundf(r.w * scale),
                          (int)lroundf(r.h * scale));
}

BareRect bare_window_rect(BareWindow id) {
    const Win *w = find(id);
    if (!w) return (BareRect){ 0 };
    int x, y, wide, high;
    app.platform.rect(w->platform.self, &x, &y, &wide, &high);
    return (BareRect){ (float)x, (float)y, (float)wide / w->scale, (float)high / w->scale };
}

void bare_window_click_through(BareWindow id, bool on) {
    const Win *w = find(id);
    if (w && app.platform.click_through) app.platform.click_through(w->platform.self, on);
}

void *bare_window_native(BareWindow id) {
    const Win *w = find(id);
    return w && app.platform.native ? app.platform.native(w->platform.self, BARE_NATIVE_HWND) : NULL;
}

int bare_monitors(BareMonitor *out, int max) {
    if (!app.open) app.platform = pick_platform();
    if (!app.monitors_known) learn_monitors();
    int n = 0;
    for (; n < app.monitor_count && n < max; n++) {
        const BareMonitorInfo *m = &app.monitors[n];
        out[n] = (BareMonitor){ m->id, { (float)m->x, (float)m->y, (float)m->w, (float)m->h },
                                { (float)m->wx, (float)m->wy, (float)m->ww, (float)m->wh }, m->scale, m->refresh, m->primary };
    }
    return n;
}
bool bare_monitors_changed(void) { return app.monitors_changed; }

void bare_window_minimize(void) { if (cur()->id && app.platform.minimize) app.platform.minimize(cur()->platform.self); }
void bare_window_maximize(void) { if (cur()->id && app.platform.maximize) app.platform.maximize(cur()->platform.self); }
bool bare_window_maximized(void) {
    return cur()->id && app.platform.maximized && app.platform.maximized(cur()->platform.self);
}

void bare_window_set_size(int width, int height, bool maximized) {
    Win *w = cur();
    if (!w->id || !app.platform.set_size || width <= 0 || height <= 0) return;
    w->place.anchored = false;
    app.platform.set_size(w->platform.self, (int)(width * w->zoom + 0.5f), (int)(height * w->zoom + 0.5f), maximized);
    learn_size(w);
    touch(w);
}
bool bare_ray_tracing(void) {
    return app.open && app.renderer.ray_tracing && app.renderer.ray_tracing(NULL);
}
void bare_quit_loop(void) { app.quit = true; if (app.open) app.platform.wake(NULL); }
void bare_window_close(void) {
    if (!cur()->id || cur() == app.main) bare_quit_loop();
    else drop_window(cur());
}
void bare_window_cpu(bool on) {
    if (on == bare__renderer_cpu_wanted()) return;
    bare__renderer_cpu(on);
    if (app.open) app.platform.wake(NULL);
}
bool bare_window_cpu_on(void) { return bare__renderer_cpu_wanted(); }
void bare_window_low_power(bool on) { bare__renderer_low_power(on); }
void bare_window_guard_close(bool on) {
    if (!cur()->id) return;
    cur()->close_guard = on;
    if (!on) cur()->close_asked = false;
}
bool bare_window_close_asked(void) {
    if (!cur()->close_asked) return false;
    cur()->close_asked = false;
    return true;
}

/* BARE_CONTRAST presets: near copies of the Windows 11 contrast themes, for captures only.
 * window, text, hot, gray, highlight, highlight_text, button, button_text (0xRRGGBB). */
static const struct { const char *name; uint32_t c[8]; } contrast_presets[] = {
    { "aquatic",  { 0x202020, 0xFFFFFF, 0x75E9FC, 0xA6A6A6, 0x8EE3F0, 0x263B50, 0x202020, 0xFFFFFF } },
    { "desert",   { 0xFFFAEF, 0x3D3D3D, 0x1C5E75, 0x676767, 0x903909, 0xFFF5E3, 0xFFFAEF, 0x202020 } },
    { "dusk",     { 0x2D3236, 0xFFFFFF, 0x70EBDE, 0xA6A6A6, 0xA1BFDE, 0x212D3B, 0x2D3236, 0xFFFFFF } },
    { "nightsky", { 0x000000, 0xFFFFFF, 0x8080FF, 0xA6A6A6, 0xD6B4FD, 0x2B2B2B, 0x000000, 0xFFFFFF } },
};

bool bare_system_contrast(BareContrast *out) {
    BareContrast c;
    memset(&c, 0, sizeof c);
    const char *force = getenv("BARE_CONTRAST");
    bool forced = false;
    if (force && !strcmp(force, "off")) forced = true;
    for (size_t i = 0; force && !forced && i < sizeof contrast_presets / sizeof *contrast_presets; i++) {
        if (strcmp(force, contrast_presets[i].name)) continue;
        BareColor *dst[8] = { &c.window, &c.text, &c.hot, &c.gray, &c.highlight, &c.highlight_text, &c.button,
                              &c.button_text };
        for (int k = 0; k < 8; k++) {
            uint32_t v = contrast_presets[i].c[k];
            *dst[k] = (BareColor){ (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255 };
        }
        c.on = forced = true;
    }
#ifdef _WIN32
    if (!forced && !bare__headless()) bare__contrast_system(&c);   /* a test is the same on every computer */
#endif
    if (out) *out = c;
    return c.on;
}

void bare_window_backdrop_mode(BareBackdropMode mode, float refresh_seconds) {
    Win *w = cur();
    if (!w->id || !app.platform.backdrop_mode) return;
    w->backdrop_mode = (int)mode;
    w->backdrop_ms = mode == BARE_BACKDROP_RESTING && refresh_seconds > 0 ? (int)(refresh_seconds * 1000.0f) : 0;
    app.platform.backdrop_mode(w->platform.self, w->hidden ? BARE_BACKDROP_OFF : w->backdrop_mode, w->backdrop_ms);
    if (mode != BARE_BACKDROP_OFF) return;
    if (w->desktop_glass) app.renderer.set_desktop(w->target, NULL, 0, 0);
    if (w->backdrop) {   /* its last picture goes too */
        bare_image_free(w->backdrop);
        w->backdrop = 0;
    }
}

BareImage bare_window_backdrop(void) {
    Win *win = cur();
    if (!win->id || !app.platform.backdrop || win->desktop_glass) return 0;   /* the glass has the pictures */
    int w = 0, h = 0;
    const void *pixels = app.platform.backdrop(win->platform.self, &w, &h);
    if (pixels && w > 0 && h > 0) {
        if (win->backdrop && (w != win->backdrop_w || h != win->backdrop_h)) {
            bare_image_free(win->backdrop);
            win->backdrop = 0;
        }
        if (win->backdrop) bare_image_update(win->backdrop, pixels);
        else win->backdrop = bare_image_from_pixels(w, h, pixels);
        win->backdrop_w = w, win->backdrop_h = h;
    }
    return win->backdrop;
}

bool bare_window_blur(const BareBlurBox *boxes, int n) {
    Win *w = cur();
    if (!w->id || !w->see_through || !app.platform.blur || w->blur_failed) return false;
    if (n <= 0 || !boxes) { w->blur_n = 0; return true; }
    if (!w->blur_on) w->blur_on = app.platform.blur(w->platform.self, NULL, 0);
    if (w->blur_on && n > w->blur_cap) {
        BareBlurBox *more = realloc(w->blur, (size_t)n * sizeof *more);
        if (!more) return false;
        w->blur = more, w->blur_cap = n;
    }
    w->blur_failed = !w->blur_on;
    if (w->blur_failed) return false;
    for (int i = 0; i < n; i++) {
        const BareBlurBox *b = &boxes[i];
        float k = w->scale;
        w->blur[i] = (BareBlurBox){ { b->rect.x * k, b->rect.y * k, b->rect.w * k, b->rect.h * k }, b->radius * k,
                                    b->opacity == 0 && !signbit(b->opacity) ? 1 : b->opacity, b->id };
    }
    w->blur_n = n;
    return true;
}

static bool is_input(BareEventKind k) {
    return k == BARE_EVENT_MOUSE_MOVE || k == BARE_EVENT_MOUSE_BUTTON || k == BARE_EVENT_MOUSE_LEAVE ||
           k == BARE_EVENT_WHEEL || k == BARE_EVENT_KEY || k == BARE_EVENT_TEXT || k == BARE_EVENT_COMPOSITION;
}

static void size_changed(Win *w, const BareEvent *e) {
    w->width = e->as.size.w / w->zoom;
    w->height = e->as.size.h / w->zoom;
    w->scale = e->as.size.scale * w->zoom;
    touch(w);
}

/* Applies one platform event to its window (NULL: it's the app's). */
static void apply(Win *w, const BareEvent *event) {
    if (event->kind == BARE_EVENT_NONE) return;
    if (event->kind == BARE_EVENT_MONITORS) {
        app.monitors_known = false;
        app.monitors_event = true;
        touch_all();
        return;
    }
    if (!w) {
        if (event->kind == BARE_EVENT_QUIT) {   /* the system wants the app gone, not one window */
            if (app.main && app.main->close_guard) app.main->close_asked = true, touch(app.main);
            else app.quit = true;
        } else {
            touch_all();   /* bare_wake */
        }
        return;
    }
    /* The system's logical pixels to the app's (a played script is in the app's already). */
    BareEvent zoomed = *event;
    const BareEvent *e = &zoomed;
    if (w->zoom != 1 && event->time != -1) {
        float z = w->zoom;
        if (e->kind == BARE_EVENT_MOUSE_MOVE) zoomed.as.mouse.x /= z, zoomed.as.mouse.y /= z;
        if (e->kind == BARE_EVENT_MOUSE_BUTTON) zoomed.as.button.x /= z, zoomed.as.button.y /= z;
        if (e->kind == BARE_EVENT_WHEEL && e->as.wheel.precise) zoomed.as.wheel.dx /= z, zoomed.as.wheel.dy /= z;
    }
    /* With a fixed clock nothing else may move the app either: the real mouse
     * over the window would make every capture different. */
    if (is_input(e->kind)) {
        if ((app.fixed_dt > 0 || app.script) && e->time != -1) return;
        if (e->kind == BARE_EVENT_MOUSE_MOVE || e->kind == BARE_EVENT_MOUSE_BUTTON) app.hover = w;
        touch_all();   /* what one window is told often changes what another shows */
    }
    switch (e->kind) {
    case BARE_EVENT_QUIT:
        if (w->close_guard) w->close_asked = true, touch_all();   /* the app asks the user first */
        else if (w == app.main) app.quit = true;
        else { drop_window(w); touch_all(); return; }
        break;
    case BARE_EVENT_FILE_CHOSEN: {
        const char *p = e->as.file.path ? e->as.file.path : "";
        size_t n = strlen(p);
        if (n >= sizeof w->chosen) n = 0;   /* a path that long can't be opened anyway */
        memcpy(w->chosen, p, n);
        w->chosen[n] = 0;
        w->chosen_id = e->as.file.request;
        w->chosen_frames = 1;   /* the coming frame sees it; it is gone after */
        touch(w);
        return;
    }
    case BARE_EVENT_FILES_OVER:
        if (w->files_over != e->as.over) touch(w);
        w->files_over = e->as.over;
        return;
    case BARE_EVENT_FILE_DROPPED: {
        const char *p = e->as.file.path ? e->as.file.path : "";
        size_t n = strlen(p);
        if (!n || n >= sizeof w->dropped[0] || w->drops >= 8) return;
        memcpy(w->dropped[w->drops], p, n + 1);
        w->drops++;
        touch(w);
        return;
    }
    case BARE_EVENT_RESIZE: {
        size_changed(w, e);
        settle(w);   /* its scale may be another monitor's now */
        break;
    }
    case BARE_EVENT_DRAGGED: w->place.anchored = false; return;
    case BARE_EVENT_FOCUS: w->focused = e->as.focused; touch_all(); break;
    default: touch(w); break;
    }
    bare_ctx_event(w->ctx, e);   /* mouse, buttons, wheel, keys, focus */
}

/* Which window waits for its monitor: one of them must, and only one, or a slow monitor holds back a fast one. */
static bool waits(const Win *w) {
    if (app.paced) return false;
    if (w->focused) return true;
    for (int i = 0; i < MAX_WINDOWS; i++) {
        const Win *o = app.wins[i];
        if (o && o != w && o->focused && !o->hidden && !o->see_through && o->dirty && !o->skipped && o->drawn_in != app.frames)
            return false;   /* its turn comes later in this frame */
    }
    return true;
}

/* The boxes given by id go where this frame's layout put them; the ones it doesn't have drop out. Returns how many are left. */
static int place_blur(Win *w) {
    int n = 0;
    for (int i = 0; i < w->blur_n; i++) {
        BareBlurBox b = w->blur[i];
        if (b.id) {
            BareRect r;
            if (!bare_ctx_rect(w->ctx, b.id, &r)) continue;
            b.rect = (BareRect){ r.x * w->scale, r.y * w->scale, r.w * w->scale, r.h * w->scale };
            b.id = 0;
        }
        w->blur[n++] = b;
    }
    return w->blur_n = n;
}

static void end_frame(void) {
    Win *w = app.cur;
    bool animating = false, draw = !several() || w->dirty || w->hidden || !w->shown;
    const BareDrawList *list = bare_ctx_end(w->ctx, &animating);
    w->dirty = false;
    bool waiting = w->prepared && bare__renderer_cpu_wanted();   /* a picture from the CPU would show the window */
    if (draw && !w->hidden && !waiting) {
        if (w->desktop_glass) {
            int dw = 0, dh = 0;
            const void *desk = app.platform.backdrop(w->platform.self, &dw, &dh);
            if (desk) app.renderer.set_desktop(w->target, desk, dw, dh);
        }
        bool wait = !w->see_through && waits(w);
        if (app.renderer.render(w->target, list, wait ? 0 : BARE_RENDER_NO_WAIT)) app.presented = true;
        else w->dirty = true;   /* no free image yet: again next time */
        if (bare__headless()) bare__test_mark("frame", w->platform.self);
        if (wait) app.paced = true;
        if (w->blur_on) app.platform.blur(w->platform.self, w->blur, place_blur(w));
    } else {
        app.renderer.render(w->target, list, BARE_RENDER_RESOURCES);
    }
    a11y_end();
    if (app.hover == w || !several()) app.platform.set_cursor(w->platform.self, bare_ctx_cursor(w->ctx));   /* no-op when unchanged */
    /* Text input on while a field has focus, the IME window following the caret. */
    BareRect caret;
    BareTextInputKind ti = bare_ctx_text_input(w->ctx, &caret);
    bool moved = caret.x != w->text_rect.x || caret.y != w->text_rect.y || caret.h != w->text_rect.h;
    if (ti != w->text_input || (ti && moved)) {
        BareRect at = { caret.x * w->zoom, caret.y * w->zoom, caret.w * w->zoom, caret.h * w->zoom };
        if (ti && app.platform.start_text_input) app.platform.start_text_input(w->platform.self, ti, at);
        else if (!ti && app.platform.stop_text_input) app.platform.stop_text_input(w->platform.self);
        w->text_input = ti;
        w->text_rect = caret;
    }
    if (!w->shown && !w->hidden && !w->prepared) {
        app.platform.show_window(w->platform.self);   /* no blank flash before the first frame */
        w->shown = true;
    }
    app.in_frame = false;
    /* The frame after a click or a key: what it changed may show in windows that were drawn before it. */
    if (bare_ctx_follow_up(w->ctx) && several()) touch_all();
    if (animating || w->continuous) touch(w);
    if (w->chosen_frames > 0 && --w->chosen_frames == 0) w->chosen_id = 0;
    if (w->drop_shown) {   /* the dropped file this frame saw is done; the next one waits for the next frame */
        memmove(w->dropped[0], w->dropped[1], sizeof w->dropped[0] * (size_t)(w->drops - 1));
        w->drops--;
        w->drop_shown = 0;
        if (w->drops) touch(w);
    }
    if (w != app.probe) return;
    if (app.capture_frames > 0) {
        touch(w);
        if (--app.capture_frames == 0) app.quit = true;
    }
    if (app.record_path) {
        touch(w);   /* every frame is drawn, animating or not */
        if (--app.record_frames <= 0) app.quit = true;
    }
}

/* "ctrl+shift+l", "enter", "f4", "a" -> a BareKey and BARE_MOD_* bits (0: unknown). */
static int script_key(const char *s, size_t n, int *mods) {
    static const struct { const char *name; int key; } named[] = {
        { "esc", BARE_KEY_ESCAPE }, { "escape", BARE_KEY_ESCAPE }, { "enter", BARE_KEY_ENTER },
        { "space", BARE_KEY_SPACE }, { "tab", BARE_KEY_TAB }, { "backspace", BARE_KEY_BACKSPACE },
        { "delete", BARE_KEY_DELETE }, { "home", BARE_KEY_HOME }, { "end", BARE_KEY_END },
        { "pageup", BARE_KEY_PAGE_UP }, { "pagedown", BARE_KEY_PAGE_DOWN }, { "left", BARE_KEY_LEFT },
        { "right", BARE_KEY_RIGHT }, { "up", BARE_KEY_UP }, { "down", BARE_KEY_DOWN },
        { "comma", BARE_KEY_COMMA }, { "period", BARE_KEY_PERIOD }, { "slash", BARE_KEY_SLASH },
    };
    *mods = 0;
    for (;;) {
        const char *plus = memchr(s, '+', n);
        if (!plus || plus == s + n - 1) break;
        size_t m = (size_t)(plus - s);
        if (m == 4 && !strncmp(s, "ctrl", 4)) *mods |= BARE_MOD_CTRL;
        else if (m == 5 && !strncmp(s, "shift", 5)) *mods |= BARE_MOD_SHIFT;
        else if (m == 3 && !strncmp(s, "alt", 3)) *mods |= BARE_MOD_ALT;
        else if (m == 5 && !strncmp(s, "super", 5)) *mods |= BARE_MOD_SUPER;
        else return 0;
        n -= m + 1, s = plus + 1;
    }
    if (n == 1 && s[0] >= 'a' && s[0] <= 'z') return BARE_KEY_A + (s[0] - 'a');
    if (n == 1 && s[0] >= '0' && s[0] <= '9') return BARE_KEY_0 + (s[0] - '0');
    if (n >= 2 && n <= 3 && s[0] == 'f') {
        int f = atoi(s + 1);
        if (f >= 1 && f <= 12) return BARE_KEY_F1 + f - 1;
    }
    for (size_t i = 0; i < sizeof named / sizeof named[0]; i++)
        if (strlen(named[i].name) == n && !strncmp(s, named[i].name, n)) return named[i].key;
    return 0;
}

/* BARE_EVENTS="2:move:640:360; 3:down:640:360; 4:up:640:360; 5:wheel:-100":
 * input played at the start of frame N (logical pixels; wheel in the DOM's
 * deltaY), so tests and captures can hover, click and scroll ("rdown"/"rup": the right button,
 * "mdown"/"mup": the middle one).
 * "6:drop:C:/clips/a.mp4" drops a file on the window (the path runs to the ';').
 * "7:key:ctrl+l" presses a key (released the next frame); "8:text:hello" types
 * text (it runs to the ';'; a backslash before a ';' types the ';'). */
static void play_script(void) {
    while (app.script_ups > 0) {   /* the key first, then its modifiers, as fingers lift */
        BareEvent up;
        memset(&up, 0, sizeof up);
        up.time = -1;
        up.kind = BARE_EVENT_KEY;
        up.as.key.key = app.script_up[--app.script_ups];
        up.as.key.mods = app.script_up_mods;
        apply(app.probe, &up);
    }
    for (const char *p = app.script; p && *p;) {
        while (*p == ' ' || *p == ';') p++;
        char kind[8] = { 0 };
        long frame = 0;
        float x = 0, y = 0;
        int used = 0;
        if (sscanf(p, "%ld:%7[a-z]:%n", &frame, kind, &used) == 2 && !strcmp(kind, "drop") && used) {
            const char *path = p + used, *end = strchr(path, ';');
            size_t n = end ? (size_t)(end - path) : strlen(path);
            p = path + n;
            Win *w = app.probe;
            if (frame != app.frames + 1 || !n || n >= sizeof w->dropped[0] || w->drops >= 8) continue;
            memcpy(w->dropped[w->drops], path, n);
            w->dropped[w->drops++][n] = 0;
            continue;
        }
        if (used && (!strcmp(kind, "key") || !strcmp(kind, "text"))) {
            /* text runs to the first ';' with no backslash before it: a backslash and ';' type a ';' */
            const char *arg = p + used, *end = arg;
            while (*end && !(*end == ';' && (end == arg || end[-1] != '\\'))) end++;
            size_t n = (size_t)(end - arg);
            p = end;
            if (frame != app.frames + 1 || !n) continue;
            BareEvent e;
            memset(&e, 0, sizeof e);
            e.time = -1;
            if (kind[0] == 't') {
                static char typed[1024];
                size_t k = 0;
                for (size_t i = 0; i < n && k < sizeof typed - 1; i++) {
                    if (arg[i] == '\\' && i + 1 < n && arg[i + 1] == ';') continue;
                    typed[k++] = arg[i];
                }
                typed[k] = 0;
                e.kind = BARE_EVENT_TEXT;
                e.as.text.utf8 = typed;
                e.as.text.len = (int)k;
            } else {
                int mods, key = script_key(arg, n, &mods);
                if (!key || app.script_ups) continue;
                /* the modifiers go down first, like a real chord, so bare_key_down sees them */
                static const int mod_bit[4] = { BARE_MOD_CTRL, BARE_MOD_SHIFT, BARE_MOD_ALT, BARE_MOD_SUPER };
                static const int mod_key[4] = { BARE_KEY_CTRL, BARE_KEY_SHIFT, BARE_KEY_ALT, BARE_KEY_SUPER };
                e.kind = BARE_EVENT_KEY;
                e.as.key.down = true;
                int held = 0;
                for (int m = 0; m < 4; m++) {
                    if (!(mods & mod_bit[m])) continue;
                    held |= mod_bit[m];
                    e.as.key.key = mod_key[m];
                    e.as.key.mods = held;
                    app.script_up[app.script_ups++] = mod_key[m];
                    apply(app.probe, &e);
                }
                e.as.key.key = key;
                e.as.key.mods = mods;
                app.script_up[app.script_ups++] = key;
                app.script_up_mods = mods;
            }
            apply(app.probe, &e);
            continue;
        }
        if (sscanf(p, "%ld:%7[a-z]:%f%n", &frame, kind, &x, &used) < 2) break;
        p += used;
        if (*p == ':') { p++; sscanf(p, "%f%n", &y, &used); p += used; }
        while (*p && *p != ';') p++;
        if (frame != app.frames + 1) continue;
        BareEvent e;
        memset(&e, 0, sizeof e);
        e.time = -1;   /* played, not from the platform */
        if (!strcmp(kind, "move")) {
            e.kind = BARE_EVENT_MOUSE_MOVE;
            e.as.mouse.x = x, e.as.mouse.y = y;
        } else if (!strcmp(kind, "down") || !strcmp(kind, "up") || !strcmp(kind, "rdown") || !strcmp(kind, "rup") ||
                   !strcmp(kind, "mdown") || !strcmp(kind, "mup")) {
            e.kind = BARE_EVENT_MOUSE_BUTTON;
            e.as.button.button = kind[0] == 'r' ? BARE_MOUSE_RIGHT : kind[0] == 'm' ? BARE_MOUSE_MIDDLE : BARE_MOUSE_LEFT;
            e.as.button.down = kind[0] == 'd' || kind[1] == 'd';
            e.as.button.x = x, e.as.button.y = y;
        } else if (!strcmp(kind, "wheel")) {
            e.kind = BARE_EVENT_WHEEL;
            e.as.wheel.dy = -x;
            e.as.wheel.precise = true;
        } else if (!strcmp(kind, "leave")) {
            e.kind = BARE_EVENT_MOUSE_LEAVE;
        } else {
            continue;
        }
        apply(app.probe, &e);
    }
}

static void begin(Win *w) {
    app.cur = w;
    bare_ctx_make_current(w->ctx);
    w->prev_time = w->time;
    w->time = app.time;
    w->drawn_in = app.frames;
    w->skipped = false;
    a11y_begin();
    bare_ctx_begin(w->ctx, w->width, w->height, w->scale, app.time);
    app.in_frame = true;
}

/* The app's next frame: the clock, then the main window's frame if there is one. */
static void begin_app_frame(void) {
    app.prev_time = app.time;
    app.time = app.fixed_dt > 0 ? (double)app.frames * app.fixed_dt : app.platform.time(NULL) - app.start;
    app.frames++;
    app.paced = app.presented = false;
    app.monitors_changed = app.monitors_event;
    app.monitors_event = false;
    if (app.monitors_changed)
        for (int i = 0; i < MAX_WINDOWS; i++) if (app.wins[i]) settle(app.wins[i]);
    /* The root never has a frame: each turn empties what bare_fmt made on it (also after a bare_use that said no), and
     * bare_wake_in before any window's frame counts from now. */
    bare_ctx_tick(app.root, app.time);
    if (app.main) { begin(app.main); return; }
    app.cur = NULL;
    bare_ctx_make_current(app.root);
}

/* Ends the app's frame: the open window's, then what the app left out. */
static void end_app_frame(void) {
    if (app.in_frame) end_frame();
    if (!app.frames || !several()) return;
    bool again = false;
    for (int i = 0; i < MAX_WINDOWS; i++) {
        Win *w = app.wins[i];
        if (!w || !w->dirty || w->hidden) continue;
        if (w->drawn_in != app.frames) w->skipped = true;   /* never bare_use'd: it keeps its frame, not the CPU */
        else again = true;
    }
    if (again && !app.paced && app.platform.pace && !(app.fixed_dt > 0)) app.platform.pace();   /* nothing waited for a monitor */
}

bool bare_use(BareWindow id) {
    Win *w = find(id);
    if (app.in_frame) end_frame();
    if (!w || app.quit) {
        app.cur = NULL;
        if (app.open) bare_ctx_make_current(app.root);
        return false;
    }
    app.cur = w;   /* so bare_window_size and the like answer for it either way */
    bare_ctx_make_current(w->ctx);
    if (w->drawn_in == app.frames) {
        fprintf(stderr, "bare: bare_use: this window already had its frame\n");
        return false;
    }
    if (w->hidden || !(w->dirty || w->continuous)) return false;
    begin(w);
    return true;
}

bool bare_frame(void) {
    if (!app.open) return false;
    if (app.platform.run) {
        /* The platform owns the loop; the while-loop form can't work here. */
        fprintf(stderr, "bare: this backend owns the main loop; use bare_run(frame, user) instead of bare_frame()\n");
        return false;
    }
    end_app_frame();
    if (app.quit) return false;

    /* Sleep until something happens unless a redraw is already needed. In
     * capture mode never block: there's no user to wake us. */
    if (app.renderer.pending && app.renderer.pending()) touch_all();
    double rest = app.renderer.rests_in ? app.renderer.rests_in() : -1;
    if (rest == 0) touch_all();
    bool scripted = app.script && app.frames <= app.script_last;   /* the frame after the last, for its key-ups */
    double wait = (app.capture_frames || app.record_path || scripted) ? 0.0 : -1.0, now = app.platform.time(NULL) - app.start;
    for (int i = 0; i < MAX_WINDOWS && wait != 0; i++) {
        const Win *w = app.wins[i];
        if (!w || w->hidden) continue;
        if (w->dirty && !w->skipped) { wait = 0; break; }
        double wake = bare_ctx_wake_time(w->ctx);   /* something timed, like a scrollbar fading out */
        if (wake < 0 || w->skipped) continue;
        double in = wake > now ? wake - now : 0.0;
        if (wait < 0 || in < wait) wait = in;
    }
    double turn = app.main ? -1 : bare_ctx_wake_time(app.root);   /* asked for outside the windows' frames */
    if (turn >= 0 && wait != 0 && (wait < 0 || turn - now < wait)) wait = turn > now ? turn - now : 0;
    if (rest > 0 && wait != 0 && (wait < 0 || rest < wait)) wait = rest + 0.01;
    if (app.event_at >= app.event_n) {
        app.event_n = app.platform.poll_events(app.events, app.event_windows, MAX_EVENTS, wait);
        app.event_at = 0;
    }
    now = app.platform.time(NULL) - app.start;
    for (int i = 0; i < MAX_WINDOWS; i++) {
        double wake = app.wins[i] ? bare_ctx_wake_time(app.wins[i]->ctx) : -1;
        if (wake >= 0 && wake <= now + 0.001) touch(app.wins[i]);
    }
    /* A slow frame can get all of Ctrl+C at once: Ctrl down, C, Ctrl up. The code of the frame asks for Ctrl later, so the
     * end of a chord and the events after it wait for the next frame. */
    for (bool pressed = false; app.event_at < app.event_n; app.event_at++) {
        const BareEvent *e = &app.events[app.event_at];
        bool key = e->kind == BARE_EVENT_KEY, down = key && e->as.key.down;
        bool modifier = key && (e->as.key.key == BARE_KEY_CTRL || e->as.key.key == BARE_KEY_SHIFT || e->as.key.key == BARE_KEY_ALT ||
                                e->as.key.key == BARE_KEY_SUPER);
        if (modifier && pressed) { touch_all(); break; }
        if ((down && !modifier) || e->kind == BARE_EVENT_MOUSE_BUTTON) pressed = true;
        Win *to = NULL;
        for (int i = 0; app.event_windows[app.event_at] && i < MAX_WINDOWS; i++)
            if (app.wins[i] && app.wins[i]->platform.self == app.event_windows[app.event_at]) to = app.wins[i];
        apply(to, e);
    }
    if (app.quit) return false;
    if (app.script && app.probe) play_script();

    begin_app_frame();
    return true;
}

void bare_file_dialog(BareId id, BareFileDialog kind, const char *filters, const char *path) {
    if (!cur()->id || !app.platform.file_dialog) return;
    app.platform.file_dialog(cur()->platform.self, id, (int)kind, filters, path);
}

bool bare_files_over(void) { return app.in_frame && cur()->files_over; }

const char *bare_file_dropped(void) {
    Win *w = cur();
    if (!app.in_frame || !w->drops) return NULL;
    w->drop_shown = 1;
    return w->dropped[0];
}

const char *bare_file_chosen(BareId id) {
    const Win *w = cur();
    return id && w->chosen_frames > 0 && w->chosen_id == id ? w->chosen : NULL;
}

/* One frame with no poll before it, for the loops that the system runs on this thread. */
static void frame_without_poll(void (*frame)(void *user), void *user) {
    app.in_live = true;
    begin_app_frame();
    frame(user);
    end_app_frame();
    app.in_live = false;
}

void bare_frame_inside(void (*frame)(void *user), void *user) {
    if (!app.open || !frame || app.in_live || app.quit) return;
    end_app_frame();
    if (!app.quit) frame_without_poll(frame, user);
}

/* A frame from inside Windows' move/resize loop (bare_run only: the while-loop
 * form is stuck in bare_frame's poll then). No new input arrives there. */
static void live(void *user, void *window, const BareEvent *e) {
    (void)user;
    Win *w = NULL;
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (app.wins[i] && app.wins[i]->platform.self == window) w = app.wins[i];
    if (!w) return;
    if (e->kind == BARE_EVENT_RESIZE) { size_changed(w, e); return; }
    if (!app.run_frame || app.in_frame || app.in_live || app.quit || !w->shown) return;
    touch(w);
    frame_without_poll(app.run_frame, app.run_user);
}

void bare_run(void (*frame)(void *user), void *user) {
    if (!app.open || !frame) return;
    if (app.platform.run) {
        /* M9: the platform calls back once per frame. */
        app.platform.run(NULL, frame, user);
        return;
    }
    app.run_frame = frame;
    app.run_user = user;
    if (app.platform.set_live) app.platform.set_live(live, NULL);
    while (bare_frame()) frame(user);
    if (app.platform.set_live) app.platform.set_live(NULL, NULL);
    app.run_frame = NULL;
}

void bare_quit(void) {
    if (!app.open) return;
    if (app.in_frame) bare_ctx_end(app.cur->ctx, NULL);
    app.in_frame = false;
    bare_ctx_make_current(app.root);
    bare__pictures_stop();
    bare__videos_stop();
    record_stop();
    if (app.beater_path[0] && app.main && app.frames > 0) app.renderer.last_frame(app.main->target, beater_sink, NULL);
    for (int i = 0; i < MAX_WINDOWS; i++) {
        Win *w = app.wins[i];
        if (!w) continue;
#ifdef BARE_SCREEN_READER
        bare__uia_stop(w->uia);
#endif
        bare_ctx_destroy(w->ctx);
    }
    bare_ctx_destroy(app.root);
    app.renderer.shutdown(NULL);   /* with every window's part of it */
    app.platform.quit();           /* and the windows */
    bare__test_quit();
    for (int i = 0; i < MAX_WINDOWS; i++) free(app.wins[i]);
    memset(&app, 0, sizeof app);
}

void bare_background(BareColor color) {
    if (cur()->ctx) bare_ctx_set_clear(cur()->ctx, color);
}

void bare_title(const char *title) {
    if (!cur()->id) return;
    keep_title(cur(), title);
    app.platform.set_title(cur()->platform.self, title);
}

BareVec2 bare_window_size(void) { return (BareVec2){ cur()->width, cur()->height }; }
float    bare_pixel_scale(void) { return cur()->scale > 0 ? cur()->scale : 1.0f; }
void bare_continuous(bool on) {
    if (!cur()->id) return;
    cur()->continuous = on;
    if (on) touch(cur());
}
void bare_wake(void) {
    void (*wake)(void *self) = app.platform.wake;   /* read once: another thread's call can come during bare_quit */
    if (app.open && wake) wake(NULL);
}

bool bare_window_frames(BareFrameFn fn, void *user) {
    if (!cur()->id || !app.renderer.read_frames) return false;
    app.renderer.read_frames(cur()->target, fn, user);
    return true;
}
bool bare__time_asked;
double bare_time(void) {
    bare__time_asked = true;
    return app.time;
}
float bare_dt(void) {
    bare__time_asked = true;
    const Win *w = cur();
    if (!w->id) return (float)(app.time - app.prev_time);
    float dt = (float)(w->time - w->prev_time);
    return w != app.main && dt > 0.1f ? 0.1f : dt;   /* a window that slept picks up where it was */
}

const char *bare_clipboard(void) { return app.open ? app.platform.clipboard_get(NULL) : ""; }
void bare_set_clipboard(const char *text) { if (app.open) app.platform.clipboard_set(NULL, text); }
