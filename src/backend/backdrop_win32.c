/* backdrop_win32.c: the live desktop behind the window (bare_window_backdrop).
 *
 * DWM can blur what's behind a window, but nothing can refract it: the pixels
 * never reach the app. So the window asks to be left out of screen capture
 * (WDA_EXCLUDEFROMCAPTURE, Windows 10 2004+), which makes DXGI desktop
 * duplication of its monitor show what's really under it, and a worker
 * thread copies the part under the client area out as RGBA. The app draws it
 * as the window's background and glass bends the real desktop.
 *
 * While the window moves the thread keeps the last whole desktop on the GPU, so moving it
 * over a still desktop only copies the new region; a live desktop (a video
 * wallpaper) gives new frames at up to MAX_FPS. Minimised or hidden windows
 * cost nothing.
 *
 * Screenshots: an excluded window is missing from them and from recordings
 * and screen shares. So the window is only excluded while it moves or resizes
 * (and when it first shows); SETTLE_MS after it comes to rest it becomes
 * capturable again and keeps the last picture, since the duplication would
 * now show the window itself, and the duplication and its memory go. The next
 * move excludes it again and starts the duplication over, so no frame with
 * the window in it is ever used.
 *
 * At rest, what's behind still changes: another window moves, opens, closes or
 * redraws its contents under this one. The worker watches other processes'
 * window events (SetWinEventHook, out of context, on its own thread) and when
 * one below it in the z-order touches the area under it, it takes one fresh
 * look the same way a move does (hidden from capture for LOOK_MS), then
 * settles again. Windows on top are ignored, so a screenshot tool's overlay
 * doesn't hide the window from the screenshot. A desktop that changes without
 * any window event (a video wallpaper) still updates only on the next event
 * or move.
 *
 * Live (bare_window_backdrop_live): the window stays excluded at rest too and
 * the duplication keeps running, so anything behind it (a video, a page
 * scrolling, a wallpaper slideshow) shows through without any window event.
 * A new desktop frame is only handed to the app when the pixels under the
 * window changed (a hash of the copy), so the window's own redraws, which
 * make desktop frames too, don't keep it drawing. The window is then missing
 * from screenshots and screen sharing the whole time.
 *
 * Refresh (bare__backdrop_refresh): at rest and capturable, every so often it
 * takes one quick look anyway (hidden from capture only until that one frame
 * is copied, tens of milliseconds), and the app hears of it only if the
 * pixels under the window changed. Screenshots keep working; changes behind
 * show up within the interval instead of at once. */
#ifdef _WIN32
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "backdrop.h"

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x11
#endif

#define MAX_FPS 60          /* a live desktop */
#define MOVING_FPS 120      /* while the window moves */
#define SETTLE_MS 300       /* at rest this long, the window can be captured again */
#define LOOK_MS 120         /* a change behind: hidden from capture this long, for one fresh look */
#define LIVE_FPS 30         /* live at rest: how often a changed desktop is checked */

#define SEEN 32             /* windows whose last place is remembered, to notice one leaving */

struct BareBackdrop {
    HWND hwnd;
    volatile LONG64 kicked;  /* GetTickCount64 of the last change seen behind the window */
    volatile LONG live;      /* BARE_BACKDROP_LIVE: excluded and watching at rest too */
    volatile LONG refresh_ms;/* resting: a quick look this often (0: only on window events) */
    uint64_t shown;          /* worker: hash of the last picture published */
    void (*wake)(void *user);
    void *user;
    HANDLE thread;
    volatile LONG stop;
    SRWLOCK lock;
    unsigned char *buf[3];   /* back (worker), ready, front (app) */
    int w[3], h[3];
    int fresh;               /* ready holds a picture the app hasn't taken */
    /* worker only */
    ID3D11Device *dev;
    ID3D11DeviceContext *dc;
    IDXGIOutputDuplication *dup;
    ID3D11Texture2D *full, *staging;
    RECT output;             /* the duplicated monitor, desktop pixels */
    int full_w, full_h, stage_w, stage_h;
    DXGI_FORMAT format;
    struct { HWND hwnd; RECT r; bool below; } seen[SEEN];
    int seen_next;
};

static void release(IUnknown *p) { if (p) p->lpVtbl->Release(p); }

static void drop_duplication(BareBackdrop *b) {
    release((IUnknown *)b->staging); b->staging = NULL;
    release((IUnknown *)b->full); b->full = NULL;
    release((IUnknown *)b->dup); b->dup = NULL;
    release((IUnknown *)b->dc); b->dc = NULL;
    release((IUnknown *)b->dev); b->dev = NULL;
    b->stage_w = b->stage_h = 0;
}

/* Duplicates the monitor the window is mostly on. */
static bool open_duplication(BareBackdrop *b) {
    drop_duplication(b);
    HMONITOR mon = MonitorFromWindow(b->hwnd, MONITOR_DEFAULTTONEAREST);
    IDXGIFactory1 *factory = NULL;
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory1, (void **)&factory))) return false;
    IDXGIAdapter1 *adapter = NULL;
    IDXGIOutput *output = NULL;
    for (UINT a = 0; !output && SUCCEEDED(IDXGIFactory1_EnumAdapters1(factory, a, &adapter)); a++) {
        IDXGIOutput *o = NULL;
        for (UINT i = 0; SUCCEEDED(IDXGIAdapter1_EnumOutputs(adapter, i, &o)); i++) {
            DXGI_OUTPUT_DESC desc;
            if (SUCCEEDED(IDXGIOutput_GetDesc(o, &desc)) && desc.Monitor == mon) {
                output = o;
                b->output = desc.DesktopCoordinates;
                break;
            }
            release((IUnknown *)o);
        }
        if (!output) { release((IUnknown *)adapter); adapter = NULL; }
    }
    release((IUnknown *)factory);
    if (!output) return false;
    D3D_FEATURE_LEVEL level;
    HRESULT hr = D3D11CreateDevice((IDXGIAdapter *)adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL, 0, NULL, 0,
                                   D3D11_SDK_VERSION, &b->dev, &level, &b->dc);
    release((IUnknown *)adapter);
    IDXGIOutput1 *output1 = NULL;
    if (SUCCEEDED(hr)) hr = IDXGIOutput_QueryInterface(output, &IID_IDXGIOutput1, (void **)&output1);
    release((IUnknown *)output);
    if (SUCCEEDED(hr)) hr = IDXGIOutput1_DuplicateOutput(output1, (IUnknown *)b->dev, &b->dup);
    release((IUnknown *)output1);
    if (FAILED(hr)) { drop_duplication(b); return false; }
    return true;
}

/* Takes the newest desktop frame into b->full (false: none, or lost). */
static bool next_frame(BareBackdrop *b, UINT wait_ms, bool *lost) {
    DXGI_OUTDUPL_FRAME_INFO info;
    IDXGIResource *res = NULL;
    HRESULT hr = IDXGIOutputDuplication_AcquireNextFrame(b->dup, wait_ms, &info, &res);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) return false;
    if (FAILED(hr)) { *lost = true; return false; }
    bool got = false;
    ID3D11Texture2D *tex = NULL;
    if (info.LastPresentTime.QuadPart != 0 &&
        SUCCEEDED(IDXGIResource_QueryInterface(res, &IID_ID3D11Texture2D, (void **)&tex))) {
        D3D11_TEXTURE2D_DESC d;
        ID3D11Texture2D_GetDesc(tex, &d);
        if (!b->full || (int)d.Width != b->full_w || (int)d.Height != b->full_h || d.Format != b->format) {
            release((IUnknown *)b->full); b->full = NULL;
            release((IUnknown *)b->staging); b->staging = NULL;
            b->stage_w = b->stage_h = 0;
            D3D11_TEXTURE2D_DESC f = d;
            f.Usage = D3D11_USAGE_DEFAULT;
            f.BindFlags = 0;
            f.CPUAccessFlags = 0;
            f.MiscFlags = 0;
            f.MipLevels = f.ArraySize = 1;
            if (SUCCEEDED(ID3D11Device_CreateTexture2D(b->dev, &f, NULL, &b->full))) {
                b->full_w = (int)d.Width, b->full_h = (int)d.Height, b->format = d.Format;
            }
        }
        if (b->full) {
            ID3D11DeviceContext_CopyResource(b->dc, (ID3D11Resource *)b->full, (ID3D11Resource *)tex);
            got = true;
        }
        release((IUnknown *)tex);
    }
    release((IUnknown *)res);
    IDXGIOutputDuplication_ReleaseFrame(b->dup);
    return got;
}

/* Copies the client area's part of the desktop into the back buffer as RGBA. */
static bool copy_region(BareBackdrop *b, RECT client) {
    int w = client.right - client.left, h = client.bottom - client.top;
    if (w <= 0 || h <= 0 || !b->full) return false;
    if (w > 16384 || h > 16384) return false;
    if (!b->staging || w != b->stage_w || h != b->stage_h) {
        release((IUnknown *)b->staging); b->staging = NULL;
        D3D11_TEXTURE2D_DESC s = { 0 };
        s.Width = (UINT)w; s.Height = (UINT)h; s.MipLevels = 1; s.ArraySize = 1; s.Format = b->format;
        s.SampleDesc.Count = 1; s.Usage = D3D11_USAGE_STAGING; s.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(ID3D11Device_CreateTexture2D(b->dev, &s, NULL, &b->staging))) return false;
        b->stage_w = w, b->stage_h = h;
    }
    /* the window in the monitor's pixels, clipped to it */
    int x0 = client.left - b->output.left, y0 = client.top - b->output.top;
    int sx0 = x0 < 0 ? 0 : x0, sy0 = y0 < 0 ? 0 : y0;
    int sx1 = x0 + w > b->full_w ? b->full_w : x0 + w, sy1 = y0 + h > b->full_h ? b->full_h : y0 + h;
    if (sx1 > sx0 && sy1 > sy0) {
        D3D11_BOX box = { (UINT)sx0, (UINT)sy0, 0, (UINT)sx1, (UINT)sy1, 1 };
        ID3D11DeviceContext_CopySubresourceRegion(b->dc, (ID3D11Resource *)b->staging, 0, (UINT)(sx0 - x0),
                                                  (UINT)(sy0 - y0), 0, (ID3D11Resource *)b->full, 0, &box);
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ID3D11DeviceContext_Map(b->dc, (ID3D11Resource *)b->staging, 0, D3D11_MAP_READ, 0, &m))) return false;
    size_t bytes = (size_t)w * (size_t)h * 4;
    if (!b->buf[0] || b->w[0] * b->h[0] < w * h) {
        free(b->buf[0]);
        b->buf[0] = malloc(bytes);
    }
    bool ok = b->buf[0] != NULL;
    if (ok) {
        bool bgra = b->format == DXGI_FORMAT_B8G8R8A8_UNORM || b->format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        for (int y = 0; y < h; y++) {
            const uint32_t *src = (const uint32_t *)((const unsigned char *)m.pData + (size_t)y * m.RowPitch);
            uint32_t *dst = (uint32_t *)(b->buf[0] + (size_t)y * w * 4);
            bool inside = y + y0 >= sy0 && y + y0 < sy1;
            for (int x = 0; x < w; x++) {
                if (!inside || x + x0 < sx0 || x + x0 >= sx1) { dst[x] = 0xff000000u; continue; }
                uint32_t v = src[x];
                dst[x] = bgra ? ((v & 0x0000ff00u) | ((v >> 16) & 0xffu) | ((v & 0xffu) << 16) | 0xff000000u)
                              : (v | 0xff000000u);
            }
        }
        b->w[0] = w, b->h[0] = h;
    }
    ID3D11DeviceContext_Unmap(b->dc, (ID3D11Resource *)b->staging, 0);
    return ok;
}

static void publish(BareBackdrop *b) {
    AcquireSRWLockExclusive(&b->lock);
    unsigned char *p = b->buf[1]; int w = b->w[1], h = b->h[1];
    b->buf[1] = b->buf[0], b->w[1] = b->w[0], b->h[1] = b->h[0];
    b->buf[0] = p, b->w[0] = w, b->h[0] = h;
    b->fresh = 1;
    ReleaseSRWLockExclusive(&b->lock);
    if (b->wake) b->wake(b->user);
}

/* A hash of the back buffer, to tell a desktop frame that changed what's under the window from one that
 * didn't (the window's own redraws, a change elsewhere on the monitor). */
static uint64_t picture_hash(const BareBackdrop *b) {
    const uint64_t *p = (const uint64_t *)b->buf[0];
    size_t n = (size_t)b->w[0] * (size_t)b->h[0] / 2;
    uint64_t h = 0xcbf29ce484222325ull ^ ((uint64_t)b->w[0] << 32 | (uint64_t)b->h[0]);
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

void bare__backdrop_refresh(BareBackdrop *b, int ms) {
    if (b) InterlockedExchange(&b->refresh_ms, ms > 0 ? ms : 0);
}

void bare__backdrop_live(BareBackdrop *b, bool on) {
    if (!b) return;
    InterlockedExchange(&b->live, on ? 1 : 0);
    InterlockedExchange64(&b->kicked, (LONG64)GetTickCount64());   /* the worker looks again either way */
}

/* At rest the app has its picture: the duplication, its D3D11 device and the spare buffers go, so a still
 * window holds no second copy of the desktop. A move opens them again. */
static void rest(BareBackdrop *b) {
    drop_duplication(b);
    free(b->buf[0]);
    b->buf[0] = NULL, b->w[0] = b->h[0] = 0;
    AcquireSRWLockExclusive(&b->lock);
    if (!b->fresh) {
        free(b->buf[1]);
        b->buf[1] = NULL, b->w[1] = b->h[1] = 0;
    }
    ReleaseSRWLockExclusive(&b->lock);
}

static void exclude(BareBackdrop *b, bool on) {
    SetWindowDisplayAffinity(b->hwnd, on ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
    DwmFlush();   /* composed that way before the next desktop frame is taken */
}

/* ---- changes behind the window ---- */

static __declspec(thread) BareBackdrop *hook_owner;   /* the worker whose thread receives the events */

static bool overlaps(const RECT *a, const RECT *b) {
    return a->left < b->right && b->left < a->right && a->top < b->bottom && b->top < a->bottom;
}

/* Whether w is under the window in the z-order. Only what's under it shows through: a window on top (a
 * screenshot tool's overlay, a menu) changes nothing behind, and must not hide the window from capture. */
static bool is_below(HWND ours, HWND w) {
    int n = 0;
    for (HWND z = GetWindow(ours, GW_HWNDNEXT); z && n < 4096; z = GetWindow(z, GW_HWNDNEXT), n++)
        if (z == w) return true;
    return false;
}

/* The window's place and z-order when last seen, swapped for now's (empty when gone or hidden). */
static void swap_seen(BareBackdrop *b, HWND w, RECT now, bool below, RECT *was, bool *was_below) {
    for (int i = 0; i < SEEN; i++)
        if (b->seen[i].hwnd == w) {
            *was = b->seen[i].r, *was_below = b->seen[i].below;
            b->seen[i].r = now, b->seen[i].below = below;
            return;
        }
    *was = (RECT){ 0 }, *was_below = false;
    b->seen[b->seen_next].hwnd = w;
    b->seen[b->seen_next].r = now;
    b->seen[b->seen_next].below = below;
    b->seen_next = (b->seen_next + 1) % SEEN;
}

static void CALLBACK on_event(HWINEVENTHOOK hook, DWORD event, HWND w, LONG obj, LONG child, DWORD thread, DWORD time) {
    (void)hook; (void)child; (void)thread; (void)time;
    BareBackdrop *b = hook_owner;
    if (!b || !w || obj == OBJID_CURSOR || obj == OBJID_CARET) return;
    if (event == EVENT_OBJECT_LOCATIONCHANGE && obj != OBJID_WINDOW) return;   /* scroll thumbs and the like */
    HWND root = GetAncestor(w, GA_ROOT);
    if (!root) root = w;
    if (root == b->hwnd) return;
    RECT ours, now = { 0 };
    if (!GetWindowRect(b->hwnd, &ours)) return;
    bool gone = event == EVENT_OBJECT_DESTROY && w == root;
    if (!gone && IsWindowVisible(root) && !IsIconic(root)) GetWindowRect(root, &now);
    bool below = !gone && is_below(b->hwnd, root), was_below;
    RECT was;
    swap_seen(b, root, now, below, &was, &was_below);   /* a window moving away or raised uncovers what it hid */
    if ((below && overlaps(&now, &ours)) || (was_below && overlaps(&was, &ours)))
        InterlockedExchange64(&b->kicked, (LONG64)GetTickCount64());
}

/* Lets the events in: the hook only runs while this thread reads its messages. */
static void pump(void) {
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
}

/* Sleeps up to ms, waking early for an event. */
static void wait_events(DWORD ms) {
    MsgWaitForMultipleObjects(0, NULL, FALSE, ms, QS_ALLINPUT);
    pump();
}

static DWORD WINAPI worker(void *arg) {
    BareBackdrop *b = arg;
    hook_owner = b;
    const DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    HWINEVENTHOOK hooks[2] = {
        /* foreground, minimise and restore */
        SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZEEND, NULL, on_event, 0, 0, flags),
        /* windows and their contents appearing, going, moving, renamed, redrawn */
        SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_VALUECHANGE, NULL, on_event, 0, 0, flags),
    };
    RECT last = { 0 };
    HMONITOR last_mon = NULL;
    ULONGLONG last_publish = 0, moved_at = GetTickCount64();
    bool dirty = true, excluded = true, away = false;
    ULONGLONG seen_kick = 0, kicked_at = 0, rested_at = 0;
    bool peeking = false;    /* a timed look: capturable again as soon as its one frame is copied */
    while (!b->stop) {
        pump();
        if (!IsWindowVisible(b->hwnd) || IsIconic(b->hwnd)) { wait_events(100); away = true; continue; }
        RECT client;
        GetClientRect(b->hwnd, &client);
        MapWindowPoints(b->hwnd, NULL, (POINT *)&client, 2);
        ULONGLONG now = GetTickCount64();
        if (away || memcmp(&client, &last, sizeof client)) { away = false; dirty = true; moved_at = now; }
        ULONGLONG kick = (ULONGLONG)InterlockedCompareExchange64(&b->kicked, 0, 0);
        if (kick != seen_kick) { seen_kick = kick; dirty = true; kicked_at = now; }   /* something changed behind */
        bool moving = now - moved_at < SETTLE_MS || now - kicked_at < LOOK_MS;
        bool live = InterlockedCompareExchange(&b->live, 0, 0) != 0;
        if (!excluded) {
            LONG every = InterlockedCompareExchange(&b->refresh_ms, 0, 0);
            bool due = every > 0 && now - rested_at >= (ULONGLONG)every;
            if (!moving && !live && !due) { wait_events(8); continue; }   /* at rest and capturable: the app keeps the last picture */
            if (!moving && !live) peeking = dirty = true;   /* the timed look */
            exclude(b, true);   /* it moves again: a new look without the window */
            excluded = true;
            last_mon = NULL;
        }
        if (!moving && !dirty && !live) {
            exclude(b, false);
            excluded = peeking = false;
            rest(b);
            rested_at = GetTickCount64();
            continue;
        }
        HMONITOR mon = MonitorFromWindow(b->hwnd, MONITOR_DEFAULTTONEAREST);
        if (!b->dup || mon != last_mon) {
            if (!open_duplication(b)) { Sleep(500); continue; }   /* lock screen, UAC, a mode change */
            last_mon = mon;
            dirty = true;
        }
        bool lost = false;
        if (next_frame(b, dirty && b->full ? 0 : moving ? 1 : 15, &lost)) dirty = true;
        if (lost) { drop_duplication(b); last_mon = NULL; Sleep(50); continue; }
        if (!dirty || !b->full) continue;
        now = GetTickCount64();
        ULONGLONG gap = 1000 / (moving ? MOVING_FPS : live ? LIVE_FPS : MAX_FPS);
        if (!peeking && now - last_publish < gap) Sleep((DWORD)(gap - (now - last_publish)));   /* a peek doesn't wait: it's hidden meanwhile */
        if (copy_region(b, client)) {
            uint64_t hash = picture_hash(b);
            /* live at rest or a timed look: only a change under the window is news (its own redraws make desktop
             * frames too, and a look usually finds nothing new) */
            if (((live || peeking) && !moving) ? hash != b->shown : true) publish(b);
            b->shown = hash;
            peeking = false;
            last = client;
            last_publish = GetTickCount64();
            dirty = false;
        }
    }
    for (int i = 0; i < 2; i++) if (hooks[i]) UnhookWinEvent(hooks[i]);
    hook_owner = NULL;
    drop_duplication(b);
    return 0;
}

BareBackdrop *bare__backdrop_start(void *hwnd, void (*wake)(void *user), void *user) {
    if (!hwnd) return NULL;
    /* Without the exclusion the window would capture itself, glass in glass. */
    if (!SetWindowDisplayAffinity((HWND)hwnd, WDA_EXCLUDEFROMCAPTURE)) return NULL;
    BareBackdrop *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->hwnd = (HWND)hwnd;
    b->wake = wake;
    b->user = user;
    InitializeSRWLock(&b->lock);
    b->thread = CreateThread(NULL, 0, worker, b, 0, NULL);
    if (!b->thread) {
        SetWindowDisplayAffinity((HWND)hwnd, WDA_NONE);
        free(b);
        return NULL;
    }
    return b;
}

const void *bare__backdrop_take(BareBackdrop *b, int *width, int *height) {
    if (!b) return NULL;
    const void *out = NULL;
    AcquireSRWLockExclusive(&b->lock);
    if (b->fresh) {
        unsigned char *p = b->buf[2]; int w = b->w[2], h = b->h[2];
        b->buf[2] = b->buf[1], b->w[2] = b->w[1], b->h[2] = b->h[1];
        b->buf[1] = p, b->w[1] = w, b->h[1] = h;
        b->fresh = 0;
        out = b->buf[2];
        *width = b->w[2], *height = b->h[2];
    }
    ReleaseSRWLockExclusive(&b->lock);
    return out;
}

void bare__backdrop_stop(BareBackdrop *b) {
    if (!b) return;
    InterlockedExchange(&b->stop, 1);
    WaitForSingleObject(b->thread, 2000);
    CloseHandle(b->thread);
    if (IsWindow(b->hwnd)) SetWindowDisplayAffinity(b->hwnd, WDA_NONE);
    for (int i = 0; i < 3; i++) free(b->buf[i]);
    free(b);
}
#endif
