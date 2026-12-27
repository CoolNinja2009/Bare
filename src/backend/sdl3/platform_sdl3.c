/* platform_sdl3.c: BarePlatform on SDL3 (ARCHITECTURE §10).
 *
 * Units: Bare's logical pixel = physical pixel / display scale. SDL reports
 * window and mouse coordinates in "window coordinates", which are pixels on
 * Windows and points on macOS, so everything goes through to_logical. */
#include "bare/bare_backend.h"
#include <SDL3/SDL.h>
#include "see_through.h"
#include <string.h>
#ifdef _WIN32
#include "../backdrop.h"
#include "blur_win32.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#endif

typedef struct TextChunk { struct TextChunk *next; int used, cap; char *data; } TextChunk;   /* data follows it */

typedef struct SdlWindow {
    SDL_Window *window;
    SDL_WindowID id;
    BareTextInputKind text_kind;   /* text input is on (and of this kind) */
    bool        frameless, fixed, no_focus, start_max;
    bool        on_drag_area;      /* the last hit test said so: a move that follows is the user's */
    int       (*drag_query)(void *user, float x, float y);
    void       *drag_user;
#ifdef _WIN32
    BareBackdrop *backdrop;
    bool        backdrop_failed;
    int         backdrop_mode;     /* bare_window_backdrop_mode */
    int         backdrop_refresh;  /* ms */
    HWND        pane;              /* picture_pane: a child as large as the window, which the mouse does not see */
#endif
    struct SdlWindow *next;
} SdlWindow;

typedef struct DialogAsk { uint64_t request; SDL_WindowID window; } DialogAsk;   /* on the heap until its answer */

typedef struct SdlPlatform {
    bool        started;
    SdlWindow  *windows;
    Uint32      wake_event;
    SDL_Cursor *cursors[BARE_CURSOR_RESIZE_NESW + 1];
    BareCursor  cursor;
    char       *clipboard;
    TextChunk  *text;              /* copies of this poll's text events */
    Uint32      file_event;        /* a dialog's answer, pushed from whatever thread SDL calls back on */
    bool        dropped;           /* something was, since the drag came */
    SDL_WindowID left;             /* a drag left this window, and Bare isn't told yet. 0: none */
    char       *chosen;            /* the last answer's path, freed at the next poll */
    SDL_DialogFileFilter filters[16];
    char        filter_text[1024]; /* what `filters` point into: SDL reads them until the dialog closes */
    void      (*live)(void *user, void *window, const BareEvent *e);
    void       *live_user;
} SdlPlatform;

static SdlPlatform sdl;

static SdlWindow *window_of(SDL_WindowID id) {
    for (SdlWindow *w = sdl.windows; w; w = w->next) if (w->id == id) return w;
    return NULL;
}

#ifdef _WIN32
static HWND hwnd_of(const SdlWindow *w) {
    return (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(w->window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
}
#endif

/* Logical pixels per window coordinate. */
static float to_logical(const SdlWindow *w) {
    float density = SDL_GetWindowPixelDensity(w->window);
    float scale = SDL_GetWindowDisplayScale(w->window);
    if (density <= 0) density = 1;
    if (scale <= 0) scale = 1;
    return density / scale;
}

/* Frameless windows: the edges resize, the app's drag areas move the window
 * (SDL turns these into the system's own moves, so snapping and double-click
 * to maximise work). */
static SDL_HitTestResult hit_test(SDL_Window *win, const SDL_Point *p, void *data) {
    SdlWindow *me = data;
    int w = 0, h = 0;
    SDL_GetWindowSize(win, &w, &h);
    float k = to_logical(me);
    int edge = (int)(6 / k + 0.5f);
    me->on_drag_area = false;
    if (!me->fixed && !(SDL_GetWindowFlags(win) & SDL_WINDOW_MAXIMIZED)) {
        bool l = p->x < edge, r = p->x >= w - edge, t = p->y < edge, b = p->y >= h - edge;
        if (t && l) return SDL_HITTEST_RESIZE_TOPLEFT;
        if (t && r) return SDL_HITTEST_RESIZE_TOPRIGHT;
        if (b && l) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
        if (b && r) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
        if (t) return SDL_HITTEST_RESIZE_TOP;
        if (b) return SDL_HITTEST_RESIZE_BOTTOM;
        if (l) return SDL_HITTEST_RESIZE_LEFT;
        if (r) return SDL_HITTEST_RESIZE_RIGHT;
    }
    me->on_drag_area = me->drag_query && me->drag_query(me->drag_user, p->x * k, p->y * k);
    if (me->on_drag_area) return SDL_HITTEST_DRAGGABLE;
    return SDL_HITTEST_NORMAL;
}

#ifdef _WIN32
/* A wallpaper (a WS_CHILD behind the desktop icons) gets its mouse posted by Screen+, never the real pointer, so the
 * WM_MOUSELEAVE SDL's TrackMouseEvent asks for arrives at once and would drop the hover after every move (unless a
 * button is held: SDL's capture ignores it). Only Screen+'s own leave, marked in lParam, gets through. */
#define BARE_SP_LEAVE ((LPARAM)0x53502B4C)   /* 'SP+L': Screen+'s app_renderer.c posts it */
static bool SDLCALL wallpaper_leave_hook(void *user, MSG *msg) {
    (void)user;
    if (msg->message == WM_MOUSELEAVE && msg->lParam != BARE_SP_LEAVE &&
        (GetWindowLongW(msg->hwnd, GWL_STYLE) & WS_CHILD))
        return false;
    return true;
}
#endif

/* A size that fits on the display: a window from a larger display must not leave its title bar outside. */
static void fit(SDL_DisplayID display, int *w, int *h) {
    SDL_Rect r;
    if (!SDL_GetDisplayUsableBounds(display, &r) || r.w <= 0 || r.h <= 0) return;
    if (*w > r.w) *w = r.w;
    if (*h > r.h) *h = r.h;
}

static bool start(void) {
    if (sdl.started) return true;
#ifdef _WIN32
    SDL_SetWindowsMessageHook(wallpaper_leave_hook, NULL);
#endif
    /* Bare draws the IME's composition inline in the field; the OS still
     * shows the candidate list. */
    SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");
    /* The click that activates the window also acts, as in native Windows and macOS apps. SDL's default drops it,
     * so a button clicked in a window behind another one needed a second click. */
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    /* Each window's close request arrives by itself; bare.c decides what closing the last one means. */
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        SDL_Log("bare: SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    sdl.wake_event = SDL_RegisterEvents(1);
    sdl.started = true;
    return true;
}

static void *open_window(int width, int height, const char *title, unsigned options, float scale) {
    if (!start()) return NULL;
    SdlWindow *w = SDL_calloc(1, sizeof *w);
    if (!w) return NULL;
    bool placed = scale > 0;       /* the caller puts it where it goes */
    if (!placed) scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (scale <= 0) scale = 1;
    w->frameless = (options & BARE_WINDOW_FRAMELESS) != 0;
    w->no_focus = (options & BARE_WINDOW_NO_FOCUS) != 0;
    w->fixed = (options & (BARE_WINDOW_FIXED | BARE_WINDOW_NO_FOCUS)) != 0;
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
    /* No SDL_WINDOW_TRANSPARENT: SDL's GPU API refuses to claim such a window. The renderer makes it see-through
     * itself (see_through.h), told by this property. */
    if (!w->fixed) flags |= SDL_WINDOW_RESIZABLE;
    if (w->frameless) flags |= SDL_WINDOW_BORDERLESS;
    if (options & BARE_WINDOW_TOPMOST) flags |= SDL_WINDOW_ALWAYS_ON_TOP;
    if (options & BARE_WINDOW_NO_FOCUS) flags |= SDL_WINDOW_NOT_FOCUSABLE;
    if (options & BARE_WINDOW_NO_TASKBAR) flags |= SDL_WINDOW_UTILITY;
    int pw = (int)(width * scale), ph = (int)(height * scale);
    if (!placed && !w->fixed) fit(SDL_GetPrimaryDisplay(), &pw, &ph);
    w->window = SDL_CreateWindow(title ? title : "Bare", pw, ph, flags);
    if (!w->window) {
        SDL_Log("bare: SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_free(w);
        return NULL;
    }
    w->id = SDL_GetWindowID(w->window);
    if (options & BARE_WINDOW_TRANSPARENT)
        SDL_SetBooleanProperty(SDL_GetWindowProperties(w->window), BARE__SDL3_TRANSPARENT, true);
    if (w->frameless) {
        SDL_SetWindowHitTest(w->window, hit_test, w);
#ifdef _WIN32
        /* Windows 11 rounds and shadows a frameless window when asked. */
        HWND hwnd = hwnd_of(w);
        if (hwnd) {
            bool square = (options & (BARE_WINDOW_SQUARE | BARE_WINDOW_TRANSPARENT)) != 0;
            int corners = square ? 1 : 2;   /* DWMWCP_DONOTROUND, DWMWCP_ROUND */
            DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corners, sizeof corners);
        }
#endif
    }
    w->start_max = (options & BARE_WINDOW_MAXIMIZED) != 0;
    if (w->start_max) SDL_MaximizeWindow(w->window);   /* a hidden window keeps this until it shows */
    w->next = sdl.windows;
    sdl.windows = w;
    return w;
}

static void show_window(void *self) { SDL_ShowWindow(((SdlWindow *)self)->window); }
static void hide_window(void *self) { SDL_HideWindow(((SdlWindow *)self)->window); }

/* The Beater's picture through SDL's window surface (GDI on Windows, XShm / wl_shm, or SDL's own on macOS), then
 * the surface is dropped: the GPU device claims the window next and must find it free. The picture stays on screen
 * until the first GPU frame replaces it. */
#ifdef _WIN32
static LRESULT CALLBACK pane_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;      /* the window under it gets the mouse */
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcW(hwnd, msg, wp, lp);
}
#endif

static void picture_pane(void *self, bool on) {
#ifdef _WIN32
    SdlWindow *w = self;
    HWND hwnd = hwnd_of(w);
    if (!on || !hwnd) {
        if (w->pane) DestroyWindow(w->pane);
        w->pane = NULL;
        return;
    }
    if (w->pane) return;
    WNDCLASSW wc = { .lpfnWndProc = pane_proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"BarePicture" };
    RegisterClassW(&wc);      /* from the second time on it is there */
    RECT rc;
    GetClientRect(hwnd, &rc);
    w->pane = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_NOPARENTNOTIFY, wc.lpszClassName, NULL, WS_CHILD | WS_CLIPSIBLINGS | WS_DISABLED, 0, 0, rc.right, rc.bottom,
                              hwnd, NULL, wc.hInstance, NULL);
    /* below the other children (a preview of the system, a player), and shown by the first picture */
    if (w->pane) SetWindowPos(w->pane, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
#else
    (void)self, (void)on;
#endif
}

static bool show_picture(void *self, const void *pixels, int width, int height, int pitch, bool bgra) {
    SdlWindow *w = self;
#ifdef _WIN32
    HWND hwnd = bgra && pitch == width * 4 && !w->start_max ? hwnd_of(w) : NULL;
    if (hwnd) {     /* right from these pixels: no second copy of the window in memory */
        RECT rc;
        if (!GetClientRect(hwnd, &rc) || rc.right != width || rc.bottom != height) return false;
        SDL_ShowWindow(w->window);
        BITMAPINFO info = { .bmiHeader = { .biSize = sizeof(BITMAPINFOHEADER), .biWidth = width, .biHeight = -height, .biPlanes = 1, .biBitCount = 32 } };
        if (w->pane) {
            RECT pc;
            hwnd = w->pane;
            if (GetClientRect(hwnd, &pc) && (pc.right != width || pc.bottom != height))
                SetWindowPos(hwnd, NULL, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        }
        HDC dc = GetDC(hwnd);
        bool done = dc && SetDIBitsToDevice(dc, 0, 0, (DWORD)width, (DWORD)height, 0, 0, 0, (UINT)height, pixels, &info, DIB_RGB_COLORS) > 0;
        if (dc) ReleaseDC(hwnd, dc);
        return done;
    }
    /* Plain GDI: an "accelerated" surface would make a D3D11 device first, the very wait this avoids. */
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
#endif
    if (w->start_max) {   /* it gets its size when it shows */
        SDL_ShowWindow(w->window);
        SDL_SyncWindow(w->window);
    }
    SDL_Surface *surface = SDL_GetWindowSurface(w->window);
    bool ok = surface && surface->w == width && surface->h == height && SDL_LockSurface(surface);
    if (ok) {
        ok = SDL_ConvertPixels(width, height, bgra ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32, pixels, pitch,
                               surface->format, surface->pixels, surface->pitch);
        SDL_UnlockSurface(surface);
    }
    if (ok) {
        SDL_ShowWindow(w->window);
        SDL_UpdateWindowSurface(w->window);
    }
    if (surface) SDL_DestroyWindowSurface(w->window);
#ifdef _WIN32
    SDL_ResetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION);
#endif
    return ok;
}

/* A child of another process's window (a wallpaper host): no frame, the
 * host's whole client area. The host resizes it; SDL sees WM_SIZE as usual. */
static bool set_parent(void *self, uintptr_t parent) {
    SdlWindow *w = self;
#ifdef _WIN32
    HWND hwnd = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(w->window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
    HWND host = (HWND)parent;
    if (!hwnd || !IsWindow(host)) return false;
    SetWindowLongPtrW(hwnd, GWL_STYLE, WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, 0);
    if (!SetParent(hwnd, host)) return false;
    RECT rc;
    GetClientRect(host, &rc);
    SetWindowPos(hwnd, HWND_TOP, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOACTIVATE | SWP_FRAMECHANGED);
    return true;
#else
    (void)parent;
    return false;
#endif
}

static void close_window(void *self) {
    SdlWindow *w = self;
#ifdef _WIN32
    bare__backdrop_stop(w->backdrop);
#endif
    for (SdlWindow **at = &sdl.windows; *at; at = &(*at)->next)
        if (*at == w) { *at = w->next; break; }
    SDL_DestroyWindow(w->window);
    SDL_free(w);
}

static void quit(void) {
    while (sdl.windows) close_window(sdl.windows);
    for (int i = 0; i <= BARE_CURSOR_RESIZE_NESW; i++) {
        if (sdl.cursors[i]) SDL_DestroyCursor(sdl.cursors[i]);
    }
    SDL_free(sdl.clipboard);
    SDL_free(sdl.chosen);
    while (sdl.text) { TextChunk *next = sdl.text->next; SDL_free(sdl.text); sdl.text = next; }
    if (sdl.started) SDL_Quit();
    memset(&sdl, 0, sizeof sdl);
}

static void window_size(void *self, float *w, float *h, float *scale) {
    SDL_Window *window = ((SdlWindow *)self)->window;
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(window, &pw, &ph);
    float s = SDL_GetWindowDisplayScale(window);
    if (s <= 0) s = 1;
    *w = pw / s;
    *h = ph / s;
    *scale = s;
}

/* SDL keycode (what the key types on the user's layout) -> BareKey; falls
 * back to the physical key for letters and digits on non-Latin layouts. */
static int map_key(SDL_Keycode k, SDL_Scancode sc) {
    if (k >= 'a' && k <= 'z') return BARE_KEY_A + (int)(k - 'a');
    if (k >= '0' && k <= '9') return BARE_KEY_0 + (int)(k - '0');
    if (k >= SDLK_F1 && k <= SDLK_F12) return BARE_KEY_F1 + (int)(k - SDLK_F1);
    switch (k) {
    case SDLK_ESCAPE: return BARE_KEY_ESCAPE;
    case SDLK_RETURN: case SDLK_KP_ENTER: return BARE_KEY_ENTER;
    case SDLK_SPACE: return BARE_KEY_SPACE;
    case SDLK_TAB: return BARE_KEY_TAB;
    case SDLK_BACKSPACE: return BARE_KEY_BACKSPACE;
    case SDLK_DELETE: return BARE_KEY_DELETE;
    case SDLK_INSERT: return BARE_KEY_INSERT;
    case SDLK_HOME: return BARE_KEY_HOME;
    case SDLK_END: return BARE_KEY_END;
    case SDLK_PAGEUP: return BARE_KEY_PAGE_UP;
    case SDLK_PAGEDOWN: return BARE_KEY_PAGE_DOWN;
    case SDLK_LEFT: return BARE_KEY_LEFT;
    case SDLK_RIGHT: return BARE_KEY_RIGHT;
    case SDLK_UP: return BARE_KEY_UP;
    case SDLK_DOWN: return BARE_KEY_DOWN;
    case SDLK_LSHIFT: case SDLK_RSHIFT: return BARE_KEY_SHIFT;
    case SDLK_LCTRL: case SDLK_RCTRL: return BARE_KEY_CTRL;
    case SDLK_LALT: case SDLK_RALT: return BARE_KEY_ALT;
    case SDLK_LGUI: case SDLK_RGUI: return BARE_KEY_SUPER;
    case SDLK_MINUS: return BARE_KEY_MINUS;
    case SDLK_EQUALS: return BARE_KEY_EQUALS;
    case SDLK_COMMA: return BARE_KEY_COMMA;
    case SDLK_PERIOD: return BARE_KEY_PERIOD;
    case SDLK_SLASH: return BARE_KEY_SLASH;
    case SDLK_SEMICOLON: return BARE_KEY_SEMICOLON;
    case SDLK_APOSTROPHE: return BARE_KEY_APOSTROPHE;
    case SDLK_BACKSLASH: return BARE_KEY_BACKSLASH;
    case SDLK_LEFTBRACKET: return BARE_KEY_LEFT_BRACKET;
    case SDLK_RIGHTBRACKET: return BARE_KEY_RIGHT_BRACKET;
    case SDLK_GRAVE: return BARE_KEY_GRAVE;
    default: break;
    }
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return BARE_KEY_A + (int)(sc - SDL_SCANCODE_A);
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return BARE_KEY_1 + (int)(sc - SDL_SCANCODE_1);
    if (sc == SDL_SCANCODE_0) return BARE_KEY_0;
    return BARE_KEY_NONE;
}

static int map_mods(SDL_Keymod m) {
    int out = 0;
    if (m & SDL_KMOD_SHIFT) out |= BARE_MOD_SHIFT;
    if (m & SDL_KMOD_CTRL) out |= BARE_MOD_CTRL;
    if (m & SDL_KMOD_ALT) out |= BARE_MOD_ALT;
    if (m & SDL_KMOD_GUI) out |= BARE_MOD_SUPER;
    return out;
}

/* Text event strings are SDL's until the next poll: copies live in chunks
 * that never move, reused from the next poll_events call on. */
static const char *keep_text(const char *s, int *len) {
    int n = s ? (int)SDL_strlen(s) : 0;
    *len = n;
    TextChunk *c = sdl.text;
    while (c && c->cap - c->used < n + 1) c = c->next;
    if (!c) {
        int cap = n + 1 > 4096 ? n + 1 : 4096;
        c = SDL_malloc(sizeof *c + (size_t)cap);
        if (!c) { *len = 0; return ""; }
        c->data = (char *)(c + 1);
        c->used = 0;
        c->cap = cap;
        c->next = sdl.text;
        sdl.text = c;
    }
    char *at = c->data + c->used;
    if (n) SDL_memcpy(at, s, (size_t)n);
    at[n] = 0;
    c->used += n + 1;
    return at;
}

/* Translates one SDL event; returns false for events Bare doesn't use. */
static bool translate(const SDL_Event *e, BareEvent *out, void **window) {
    memset(out, 0, sizeof *out);
    out->time = e->common.timestamp / 1e9;
    SDL_Window *from = SDL_GetWindowFromEvent(e);
    SdlWindow *w = from ? window_of(SDL_GetWindowID(from)) : NULL;
    *window = w;
    float k = w ? to_logical(w) : 1;
    bool of_window = (e->type >= SDL_EVENT_WINDOW_FIRST && e->type <= SDL_EVENT_WINDOW_LAST) ||
                     (e->type >= SDL_EVENT_KEY_DOWN && e->type <= SDL_EVENT_MOUSE_WHEEL) ||
                     (e->type >= SDL_EVENT_DROP_FILE && e->type <= SDL_EVENT_DROP_POSITION);
    if (of_window && !w) return false;   /* its window is gone already */
    switch (e->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        out->kind = BARE_EVENT_QUIT;
        return true;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        out->kind = BARE_EVENT_RESIZE;
        window_size(w, &out->as.size.w, &out->as.size.h, &out->as.size.scale);
        return true;
    case SDL_EVENT_WINDOW_MOVED:
        out->kind = BARE_EVENT_DRAGGED;
        return w->on_drag_area && (SDL_GetGlobalMouseState(NULL, NULL) & SDL_BUTTON_LMASK);
    case SDL_EVENT_DISPLAY_ADDED:
    case SDL_EVENT_DISPLAY_REMOVED:
    case SDL_EVENT_DISPLAY_MOVED:
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
    case SDL_EVENT_DISPLAY_USABLE_BOUNDS_CHANGED:
        out->kind = BARE_EVENT_MONITORS;
        return true;
    case SDL_EVENT_WINDOW_EXPOSED:
        out->kind = BARE_EVENT_EXPOSE;
        return true;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        out->kind = BARE_EVENT_FOCUS;
        out->as.focused = e->type == SDL_EVENT_WINDOW_FOCUS_GAINED;
        return true;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        out->kind = BARE_EVENT_MOUSE_LEAVE;
        return true;
    case SDL_EVENT_MOUSE_MOTION:
        out->kind = BARE_EVENT_MOUSE_MOVE;
        out->as.mouse.x = e->motion.x * k;
        out->as.mouse.y = e->motion.y * k;
        return true;
    case SDL_EVENT_DROP_POSITION:   /* no motion comes while files are dragged, and the app shows where they would go */
        out->kind = BARE_EVENT_MOUSE_MOVE;
        out->as.mouse.x = e->drop.x * k;
        out->as.mouse.y = e->drop.y * k;
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        out->kind = BARE_EVENT_MOUSE_BUTTON;
        out->as.button.button = e->button.button;   /* 1 left, 2 middle, 3 right */
        out->as.button.down = e->button.down;
        out->as.button.x = e->button.x * k;
        out->as.button.y = e->button.y * k;
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
        out->kind = BARE_EVENT_WHEEL;
        {
            /* Taken as SDL gives them, which already follows the system's direction: macOS's natural scrolling
             * reports SDL_MOUSEWHEEL_FLIPPED with the values flipped, and undoing that (as Bare once did) made
             * Bare scroll the other way from every other app, unlike a browser's deltaY. */
            float x = e->wheel.x, y = e->wheel.y;
            /* A mouse wheel moves in whole notches; touchpads (and free-spinning
             * wheels) report fractions of one, many times a second. Those are
             * followed directly instead of glided. */
            bool fine = x != SDL_floorf(x) || y != SDL_floorf(y);
            float unit = fine ? BARE_WHEEL_NOTCH : 1.0f;
            out->as.wheel.dx = x * unit;
            out->as.wheel.dy = y * unit;
            out->as.wheel.precise = fine;
        }
        return true;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        out->kind = BARE_EVENT_KEY;
        out->as.key.key = map_key(e->key.key, e->key.scancode);
        if (out->as.key.key == BARE_KEY_NONE) return false;
        out->as.key.down = e->key.down;
        out->as.key.repeat = e->key.repeat;
        out->as.key.mods = map_mods(e->key.mod);
        return true;
    case SDL_EVENT_TEXT_INPUT:
        out->kind = BARE_EVENT_TEXT;
        out->as.text.utf8 = keep_text(e->text.text, &out->as.text.len);
        out->as.text.cursor = out->as.text.len;
        return out->as.text.len > 0;
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_COMPLETE:
        out->kind = BARE_EVENT_FILES_OVER;
        out->as.over = e->type == SDL_EVENT_DROP_BEGIN;
        /* The drag moved the mouse (DROP_POSITION). When it leaves again, SDL says only this, and what was under it would stay hovered. */
        if (e->type == SDL_EVENT_DROP_COMPLETE && !sdl.dropped) sdl.left = e->drop.windowID;
        sdl.dropped = false;
        return true;
    case SDL_EVENT_DROP_TEXT:
        sdl.dropped = true;
        return false;
    case SDL_EVENT_DROP_FILE: {
        sdl.dropped = true;
        int len = 0;
        out->kind = BARE_EVENT_FILE_DROPPED;
        out->as.file.request = 0;
        out->as.file.path = keep_text(e->drop.data, &len);
        return len > 0;
    }
    case SDL_EVENT_TEXT_EDITING: {
        out->kind = BARE_EVENT_COMPOSITION;
        const char *t = keep_text(e->edit.text, &out->as.text.len);
        out->as.text.utf8 = t;
        /* SDL's cursor counts characters; Bare's is a byte offset. */
        int cursor = out->as.text.len;
        for (int i = 0, chars = 0; e->edit.start >= 0 && i <= out->as.text.len; i++) {
            if (i == out->as.text.len || (t[i] & 0xC0) != 0x80) {
                if (chars++ == e->edit.start) { cursor = i; break; }
            }
        }
        out->as.text.cursor = cursor;
        return true;
    }
    default:
        if (e->type == sdl.file_event && sdl.file_event) {
            SDL_free(sdl.chosen);
            sdl.chosen = e->user.data2;
            out->kind = BARE_EVENT_FILE_CHOSEN;
            const DialogAsk *ask = e->user.data1;
            out->as.file.request = ask->request;
            *window = window_of(ask->window);
            SDL_free(e->user.data1);
            out->as.file.path = sdl.chosen;
            return *window != NULL;
        }
        if (e->type == sdl.wake_event) {
            out->kind = BARE_EVENT_EXPOSE;
            return true;
        }
        return false;
    }
}

/* The second event of a drag that left, after the one that translate made; n with it. */
static int add_left(BareEvent *out, void **windows, int n, int max) {
    if (!sdl.left || n >= max) return n;
    SdlWindow *w = window_of(sdl.left);
    sdl.left = 0;
    if (!w) return n;
    memset(&out[n], 0, sizeof out[n]);
    out[n].kind = BARE_EVENT_MOUSE_LEAVE;
    out[n].time = SDL_GetTicksNS() / 1e9;
    windows[n] = w;
    return n + 1;
}

static int poll_events(BareEvent *out, void **windows, int max, double wait) {
    int n = add_left(out, windows, 0, max);
    for (TextChunk *c = sdl.text; c; c = c->next) c->used = 0;   /* the last batch has been handled */
    SDL_Event e;
    if (wait != 0 && max > 0 && n == 0) {
        Sint32 ms = wait < 0 ? -1 : (Sint32)(wait * 1000.0);
        /* Block until something Bare cares about arrives (or the timeout). */
        while (n == 0) {
            if (!SDL_WaitEventTimeout(&e, ms)) return 0;
            if (translate(&e, &out[n], &windows[n])) n++;
            if (ms >= 0) break;
        }
    }
    n = add_left(out, windows, n, max);
    while (n < max && SDL_PollEvent(&e)) {
        if (translate(&e, &out[n], &windows[n])) n++;
        n = add_left(out, windows, n, max);
    }
    return n;
}

static void wake(void *self) {
    (void)self;
    SDL_Event e;
    SDL_zero(e);
    e.type = sdl.wake_event;
    SDL_PushEvent(&e);
}

static double now(void *self) { (void)self; return SDL_GetTicksNS() / 1e9; }

static void set_cursor(void *self, BareCursor cursor) {
    (void)self;
    if (cursor == sdl.cursor || cursor < 0 || cursor > BARE_CURSOR_RESIZE_NESW || cursor == BARE_CURSOR_ARROW) return;
    static const SDL_SystemCursor map[] = {
        SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_POINTER, SDL_SYSTEM_CURSOR_TEXT, SDL_SYSTEM_CURSOR_MOVE,
        SDL_SYSTEM_CURSOR_EW_RESIZE, SDL_SYSTEM_CURSOR_NS_RESIZE, SDL_SYSTEM_CURSOR_NOT_ALLOWED, SDL_SYSTEM_CURSOR_DEFAULT,
        SDL_SYSTEM_CURSOR_CROSSHAIR, SDL_SYSTEM_CURSOR_NWSE_RESIZE, SDL_SYSTEM_CURSOR_NESW_RESIZE,
    };
    if (!sdl.cursors[cursor]) sdl.cursors[cursor] = SDL_CreateSystemCursor(map[cursor]);
    if (sdl.cursors[cursor]) SDL_SetCursor(sdl.cursors[cursor]);
    sdl.cursor = cursor;
}

static void set_title(void *self, const char *title) { SDL_SetWindowTitle(((SdlWindow *)self)->window, title); }

static const char *clipboard_get(void *self) {
    (void)self;
    SDL_free(sdl.clipboard);
    sdl.clipboard = SDL_GetClipboardText();
    return sdl.clipboard ? sdl.clipboard : "";
}

static void clipboard_set(void *self, const char *text) { (void)self; SDL_SetClipboardText(text); }

static void start_text_input(void *self, BareTextInputKind kind, BareRect caret) {
    SdlWindow *w = self;
    if (kind != w->text_kind) {
        if (w->text_kind) SDL_StopTextInput(w->window);
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_TYPE_NUMBER,
                              kind == BARE_TEXT_INPUT_PASSWORD ? SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN
                                                                : SDL_TEXTINPUT_TYPE_TEXT);
        SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN, kind == BARE_TEXT_INPUT_MULTILINE);
        SDL_StartTextInputWithProperties(w->window, props);
        SDL_DestroyProperties(props);
        w->text_kind = kind;
    }
    float k = to_logical(w);   /* logical -> window coordinates */
    SDL_Rect r = { (int)(caret.x / k), (int)(caret.y / k), (int)(caret.w / k) + 1, (int)(caret.h / k) + 1 };
    SDL_SetTextInputArea(w->window, &r, 0);
}

static void stop_text_input(void *self) {
    SdlWindow *w = self;
    if (w->text_kind) SDL_StopTextInput(w->window);
    w->text_kind = BARE_TEXT_INPUT_NONE;
}

static void *native(void *self, BareNativeKind what) {
    SdlWindow *w = self;
#ifdef _WIN32
    if (what == BARE_NATIVE_HWND)
        return w->window ? SDL_GetPointerProperty(SDL_GetWindowProperties(w->window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL)
                          : NULL;
#endif
    return what == BARE_NATIVE_SDL_WINDOW ? w->window : NULL;
}

static void minimize(void *self) { SdlWindow *w = self; SDL_MinimizeWindow(w->window); }

static bool maximized(void *self) {
    SdlWindow *w = self;
    return (SDL_GetWindowFlags(w->window) & SDL_WINDOW_MAXIMIZED) != 0;
}

static void set_size(void *self, int width, int height, bool max) {
    SDL_Window *window = ((SdlWindow *)self)->window;
    SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    float content = SDL_GetDisplayContentScale(display);
    if (content <= 0) content = 1;
    int w = (int)(width * content), h = (int)(height * content), ow = 0, oh = 0;
    fit(display, &w, &h);
    SDL_GetWindowSize(window, &ow, &oh);
    if (w != ow || h != oh) {
        SDL_SetWindowSize(window, w, h);
        SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    }
    if (max) SDL_MaximizeWindow(window);
    SDL_SyncWindow(window);
}

static void maximize(void *self) {
    SdlWindow *w = self;
    if (maximized(self)) SDL_RestoreWindow(w->window);
    else SDL_MaximizeWindow(w->window);
}

static void set_min_size(void *self, int width, int height) {
    SdlWindow *w = self;
    float k = to_logical(w);
    SDL_SetWindowMinimumSize(w->window, (int)(width / k), (int)(height / k));
}

/* SDL sends EXPOSED with data1 = 1 from a timer while Windows runs its modal
 * move/size loop (SDL_OnWindowLiveResizeUpdate); an event watch sees it at once. */
static bool SDLCALL live_watch(void *user, SDL_Event *e) {
    (void)user;
    if (!sdl.live) return true;
    SdlWindow *w = e->type >= SDL_EVENT_WINDOW_FIRST && e->type <= SDL_EVENT_WINDOW_LAST ? window_of(e->window.windowID) : NULL;
    if (!w) return true;
    BareEvent out;
    memset(&out, 0, sizeof out);
    if (e->type == SDL_EVENT_WINDOW_EXPOSED && e->window.data1 == 1) {
        out.kind = BARE_EVENT_EXPOSE;
        sdl.live(sdl.live_user, w, &out);
    } else if (e->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
        out.kind = BARE_EVENT_RESIZE;
        window_size(w, &out.as.size.w, &out.as.size.h, &out.as.size.scale);
        sdl.live(sdl.live_user, w, &out);
    }
    return true;
}

static void set_live(void (*live)(void *user, void *window, const BareEvent *e), void *user) {
    if (live && !sdl.live) SDL_AddEventWatch(live_watch, NULL);
    else if (!live && sdl.live) SDL_RemoveEventWatch(live_watch, NULL);
    sdl.live = live;
    sdl.live_user = user;
}

static void set_drag_query(void *self, int (*query)(void *user, float x, float y), void *user) {
    SdlWindow *w = self;
    w->drag_query = query;
    w->drag_user = user;
}

#ifdef _WIN32
static void backdrop_wake(void *user) { wake(user); }
#endif

static const void *backdrop(void *self, int *width, int *height) {
    SdlWindow *w = self;
#ifdef _WIN32
    if (w->backdrop_mode == 2) return NULL;   /* off */
    if (!w->backdrop && !w->backdrop_failed) {
        void *hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(w->window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
        w->backdrop = bare__backdrop_start(hwnd, backdrop_wake, w);
        w->backdrop_failed = !w->backdrop;
        bare__backdrop_live(w->backdrop, w->backdrop_mode == 1);
        bare__backdrop_refresh(w->backdrop, w->backdrop_refresh);
    }
    return bare__backdrop_take(w->backdrop, width, height);
#else
    (void)width; (void)height;
    return NULL;
#endif
}

static void backdrop_mode(void *self, int mode, int refresh_ms) {
    SdlWindow *w = self;
#ifdef _WIN32
    if (w->backdrop_mode == mode && w->backdrop_refresh == refresh_ms) return;
    w->backdrop_mode = mode;
    w->backdrop_refresh = refresh_ms;
    if (mode == 2) {   /* off: the thread goes and the window can be captured again; the next call starts over */
        bare__backdrop_stop(w->backdrop);
        w->backdrop = NULL;
        return;
    }
    bare__backdrop_live(w->backdrop, mode == 1);   /* a backdrop not started yet takes them when it starts */
    bare__backdrop_refresh(w->backdrop, refresh_ms);
#else
    (void)mode; (void)refresh_ms;
#endif
}

/* SDL may call back on another thread: the answer travels as an event. */
static void dialog_done(void *user, const char *const *files, int filter) {
    (void)filter;
    SDL_Event e;
    SDL_zero(e);
    e.type = sdl.file_event;
    e.user.data1 = user;   /* a DialogAsk */
    e.user.data2 = files && files[0] ? SDL_strdup(files[0]) : NULL;
    if (!SDL_PushEvent(&e)) {
        SDL_free(e.user.data1);
        SDL_free(e.user.data2);
    }
}

static void file_dialog(void *self, uint64_t request, int kind, const char *filters, const char *path) {
    SdlWindow *w = self;
    if (!sdl.file_event) sdl.file_event = SDL_RegisterEvents(1);
    DialogAsk *id = SDL_malloc(sizeof *id);
    if (!sdl.file_event || !id) { SDL_free(id); return; }
    *id = (DialogAsk){ request, w->id };
    /* "Name:ext;ext|Name:ext" -> SDL's filters, kept until the dialog closes */
    int n = 0;
    SDL_strlcpy(sdl.filter_text, filters ? filters : "", sizeof sdl.filter_text);
    for (char *s = sdl.filter_text; *s && n < 16;) {
        char *end = SDL_strchr(s, '|'), *colon;
        if (end) *end = 0;
        colon = SDL_strchr(s, ':');
        if (colon) {
            *colon = 0;
            sdl.filters[n].name = s;
            sdl.filters[n].pattern = colon + 1;
            n++;
        }
        if (!end) break;
        s = end + 1;
    }
    if (kind == 1) SDL_ShowSaveFileDialog(dialog_done, id, w->window, n ? sdl.filters : NULL, n, path);
    else if (kind == 2) SDL_ShowOpenFolderDialog(dialog_done, id, w->window, path, false);
    else SDL_ShowOpenFileDialog(dialog_done, id, w->window, n ? sdl.filters : NULL, n, path, false);
}

/* The same number for a display every time: its device path on Windows, else its name. */
static uint32_t monitor_id(SDL_DisplayID d) {
    const char *name = SDL_GetDisplayName(d);
#ifdef _WIN32
    HMONITOR mon = SDL_GetPointerProperty(SDL_GetDisplayProperties(d), SDL_PROP_DISPLAY_WINDOWS_HMONITOR_POINTER, NULL);
    MONITORINFOEXA info;
    DISPLAY_DEVICEA dev;
    memset(&info, 0, sizeof info);
    memset(&dev, 0, sizeof dev);
    info.cbSize = sizeof info;
    dev.cb = sizeof dev;
    if (mon && GetMonitorInfoA(mon, (MONITORINFO *)&info) &&
        EnumDisplayDevicesA(info.szDevice, 0, &dev, 1 /* EDD_GET_DEVICE_INTERFACE_NAME */) && dev.DeviceID[0])
        name = dev.DeviceID;
#endif
    uint32_t h = 2166136261u;
    for (const char *c = name ? name : ""; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    return h ? h : 1;
}

static int monitors(BareMonitorInfo *out, int max) {
    if (!start()) return 0;
    int count = 0, n = 0;
    SDL_DisplayID *ids = SDL_GetDisplays(&count), primary = SDL_GetPrimaryDisplay();
    for (int i = 0; ids && i < count && n < max; i++) {
        SDL_Rect r, u;
        if (!SDL_GetDisplayBounds(ids[i], &r)) continue;
        if (!SDL_GetDisplayUsableBounds(ids[i], &u)) u = r;
        const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(ids[i]);
        float scale = SDL_GetDisplayContentScale(ids[i]);
        out[n++] = (BareMonitorInfo){ monitor_id(ids[i]), r.x, r.y, r.w, r.h, u.x, u.y, u.w, u.h, scale > 0 ? scale : 1,
                                      mode ? mode->refresh_rate : 0, ids[i] == primary };
    }
    SDL_free(ids);
    return n;
}

static void window_rect(void *self, int *x, int *y, int *w, int *h) {
    SDL_GetWindowPosition(((SdlWindow *)self)->window, x, y);
    SDL_GetWindowSize(((SdlWindow *)self)->window, w, h);
}

static void set_window_rect(void *self, int x, int y, int w, int h) {
    SDL_Window *win = ((SdlWindow *)self)->window;
    int ox, oy, ow, oh;
    window_rect(self, &ox, &oy, &ow, &oh);
    if (x != ox || y != oy) SDL_SetWindowPosition(win, x, y);
    /* Moving to a display of another scale can resize the window, so the size comes second, and is asked for again. */
    SDL_GetWindowSize(win, &ow, &oh);
    if (w != ow || h != oh) SDL_SetWindowSize(win, w, h);
}

static void focus(void *self) {
    SdlWindow *w = self;
    if (!w->no_focus) SDL_RaiseWindow(w->window);
}

static void click_through(void *self, bool on) {
#ifdef _WIN32
    HWND hwnd = hwnd_of(self);
    if (!hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    bool layered = (ex & WS_EX_LAYERED) != 0;
    /* Only a layered window lets the mouse through to other programs. One that wasn't stays fully solid. */
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, on ? ex | WS_EX_TRANSPARENT | WS_EX_LAYERED : ex & ~(LONG_PTR)WS_EX_TRANSPARENT);
    if (on && !layered) SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
#else
    (void)self; (void)on;
#endif
}

#ifdef _WIN32
static bool blur(void *self, const BareBlurBox *boxes, int n) { return bare__window_blur(hwnd_of(self), boxes, n); }
#endif

static void pace(void) {
#ifdef _WIN32
    if (SUCCEEDED(DwmFlush())) return;
#endif
    SDL_Delay(8);
}

BarePlatform bare__sdl3_platform(void) {
    BarePlatform p = {
        .open_window = open_window,
        .show_window = show_window,
        .show_picture = show_picture,
        .picture_pane = picture_pane,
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
        .start_text_input = start_text_input,
        .stop_text_input = stop_text_input,
        .native = native,
        .file_dialog = file_dialog,
        .minimize = minimize,
        .maximize = maximize,
        .maximized = maximized,
        .set_size = set_size,
        .set_min_size = set_min_size,
        .set_drag_query = set_drag_query,
        .set_live = set_live,
        .set_parent = set_parent,
        .backdrop = backdrop,
        .backdrop_mode = backdrop_mode,
        .monitors = monitors,
        .rect = window_rect,
        .set_rect = set_window_rect,
        .focus = focus,
        .click_through = click_through,
        .pace = pace,
#ifdef _WIN32
        .blur = blur,
#endif
        .run = NULL,
    };
    return p;
}
