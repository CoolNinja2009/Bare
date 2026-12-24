/* blur_win32.c: bare_window_blur on Windows 11, by the system's own compositor.
 *
 * A layered window can't blur what is behind it, so each blurred window gets a companion: a window without pixels of its
 * own, kept right behind it, whose Windows.UI.Composition visuals (one per box) show the host backdrop brush: the desktop
 * behind the companion, which Windows 11 has blurred already. Nothing is captured and no thread of ours runs.
 *
 * MinGW's headers miss half of these interfaces, so they are called by their place in the vtable. The numbers and IDs are
 * from the Windows SDK's windows.ui.composition.h and never change: a published interface is frozen. */
#include "blur_win32.h"

#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <unknwn.h>
#include <dwmapi.h>
#include <stdlib.h>
#include <string.h>

#ifndef WS_EX_NOREDIRECTIONBITMAP
#define WS_EX_NOREDIRECTIONBITMAP 0x00200000L
#endif
#define PROP  L"BareBlur"
#define CLASS L"BareBlur"

typedef struct Vec2 { float x, y; } Vec2;
typedef struct Vec3 { float x, y, z; } Vec3;
typedef void (*Slot)(void);
/* Method `n` of the COM object `o`, whose arguments after `this` have these types */
#define CALL(o, n, ...) ((HRESULT (WINAPI *)(void *, __VA_ARGS__))(*(Slot **)(o))[n])

enum {
    COMPOSITOR_CREATE_CONTAINER = 9, COMPOSITOR_CREATE_SPRITE = 22,
    COMPOSITOR3_HOST_BACKDROP = 6, COMPOSITOR7_CREATE_CLIP = 8,
    DESKTOP_CREATE_TARGET = 3, TARGET_PUT_ROOT = 7,
    CONTAINER_CHILDREN = 6, CHILDREN_INSERT_TOP = 9,
    SPRITE_PUT_BRUSH = 7,
    VISUAL_PUT_BORDER_MODE = 11, VISUAL_PUT_CLIP = 15, VISUAL_PUT_VISIBLE = 19, VISUAL_PUT_OFFSET = 21,
    VISUAL_PUT_OPACITY = 23, VISUAL_PUT_SIZE = 36,
    CLIP_BOTTOM = 7, CLIP_BOTTOM_LEFT = 9, CLIP_BOTTOM_RIGHT = 11, CLIP_RIGHT = 15, CLIP_TOP_LEFT = 19, CLIP_TOP_RIGHT = 21
};

static const GUID ID_COMPOSITOR = { 0xb403ca50, 0x7f8c, 0x4e83, { 0x98, 0x5f, 0xcc, 0x45, 0x06, 0x00, 0x36, 0xd8 } };
static const GUID ID_COMPOSITOR3 = { 0xc9dd8ef0, 0x6eb1, 0x4e3c, { 0xa6, 0x58, 0x67, 0x5d, 0x9c, 0x64, 0xd4, 0xab } };
static const GUID ID_COMPOSITOR7 = { 0xd3483fad, 0x9a12, 0x53ba, { 0xbf, 0xc8, 0x88, 0xb7, 0xff, 0x79, 0x77, 0xc6 } };
static const GUID ID_DESKTOP = { 0x29e691fa, 0x4567, 0x4dca, { 0xb3, 0x19, 0xd0, 0xf2, 0x07, 0xeb, 0x68, 0x07 } };
static const GUID ID_TARGET = { 0xa1bea8ba, 0xd726, 0x4663, { 0x81, 0x29, 0x6b, 0x5e, 0x79, 0x27, 0xff, 0xa6 } };
static const GUID ID_VISUAL = { 0x117e202d, 0xa859, 0x4c89, { 0x87, 0x3b, 0xc2, 0xaa, 0x56, 0x67, 0x88, 0xe3 } };
static const GUID ID_CLIP = { 0x1ccd2a52, 0xcfc7, 0x4ace, { 0x99, 0x83, 0x14, 0x6b, 0xb8, 0xeb, 0x6a, 0x3c } };
static const GUID ID_BRUSH = { 0xab0d7608, 0x30c0, 0x40e9, { 0xb5, 0x68, 0xb6, 0x0a, 0x6b, 0xd1, 0xfb, 0x46 } };

typedef struct Piece { void *visual, *clip; } Piece;   /* IVisual, IRectangleClip */

typedef struct Blur {   /* one per blurred window; its PROP, freed with it */
    HWND         owner, hwnd;
    WNDPROC      old_proc;
    void        *target, *children;
    Piece       *pieces;
    BareBlurBox *boxes;   /* what the pieces show */
    int          made, cap, n;
} Blur;

/* Made once and kept until the process ends: the thread's dispatcher queue can't be made twice. */
static struct { bool tried; void *compositor, *compositor3, *compositor7, *desktop; } com;

static void *query(void *object, const GUID *id) {
    void *out = NULL;
    return object && SUCCEEDED(IUnknown_QueryInterface((IUnknown *)object, id, &out)) ? out : NULL;
}

static void drop(void *object) { if (object) IUnknown_Release((IUnknown *)object); }

static bool cloaked(HWND hwnd) {   /* by the shell: on another virtual desktop */
    DWORD why = 0;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, 14 /* DWMWA_CLOAKED */, &why, sizeof why)) && why;
}

/* The companion right behind its window, over the same content, and shown only while it is. */
static void follow(Blur *b) {
    bool show = b->n > 0 && IsWindowVisible(b->owner) && !cloaked(b->owner), shown = IsWindowVisible(b->hwnd) != 0;
    if (!show) {
        if (shown) ShowWindow(b->hwnd, SW_HIDE);
        return;
    }
    RECT want, is;
    GetClientRect(b->owner, &want);
    MapWindowPoints(b->owner, NULL, (POINT *)&want, 2);
    GetWindowRect(b->hwnd, &is);
    if (shown && EqualRect(&want, &is) && GetWindow(b->owner, GW_HWNDNEXT) == b->hwnd) return;
    SetWindowPos(b->hwnd, b->owner, want.left, want.top, want.right - want.left, want.bottom - want.top,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
}

static LRESULT CALLBACK owner_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Blur *b = (Blur *)GetPropW(hwnd, PROP);
    if (!b) return DefWindowProcW(hwnd, msg, wp, lp);
    WNDPROC old = b->old_proc;
    LRESULT result = CallWindowProcW(old, hwnd, msg, wp, lp);
    if (msg == WM_WINDOWPOSCHANGED) follow(b);   /* moved, sized, shown, hidden or raised */
    if (msg == WM_NCDESTROY) {
        RemovePropW(hwnd, PROP);
        for (int i = 0; i < b->made; i++) drop(b->pieces[i].visual), drop(b->pieces[i].clip);
        drop(b->children);
        drop(b->target);
        if (b->hwnd) DestroyWindow(b->hwnd);
        free(b->pieces);
        free(b->boxes);
        free(b);
    }
    return result;
}

static void CALLBACK cloak_changed(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG object, LONG child, DWORD thread, DWORD time) {
    (void)hook; (void)event; (void)child; (void)thread; (void)time;
    Blur *b = hwnd && object == OBJID_WINDOW ? (Blur *)GetPropW(hwnd, PROP) : NULL;
    if (b) follow(b);
}

/* Loaded by hand, so older Windows starts too. */
static bool start(void) {
    if (com.tried) return com.compositor != NULL;
    com.tried = true;
    typedef LONG (WINAPI *Version)(OSVERSIONINFOW *);
    OSVERSIONINFOW os = { .dwOSVersionInfoSize = sizeof os };
    Version version = (Version)(Slot)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (!version || version(&os) != 0 || os.dwBuildNumber < 22000) return false;   /* before 11 the backdrop isn't blurred */

    typedef struct { DWORD size; int thread, apartment; } QueueOptions;
    typedef HRESULT (WINAPI *MakeQueue)(QueueOptions, void **);
    typedef HRESULT (WINAPI *Init)(int);
    typedef HRESULT (WINAPI *MakeString)(const WCHAR *, UINT32, void **);
    typedef HRESULT (WINAPI *FreeString)(void *);
    typedef HRESULT (WINAPI *Activate)(void *, void **);
    HMODULE base = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE messaging = LoadLibraryExW(L"CoreMessaging.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!base || !messaging) return false;
    MakeQueue make_queue = (MakeQueue)(Slot)GetProcAddress(messaging, "CreateDispatcherQueueController");
    Init init = (Init)(Slot)GetProcAddress(base, "RoInitialize");
    MakeString make_string = (MakeString)(Slot)GetProcAddress(base, "WindowsCreateString");
    FreeString free_string = (FreeString)(Slot)GetProcAddress(base, "WindowsDeleteString");
    Activate activate = (Activate)(Slot)GetProcAddress(base, "RoActivateInstance");
    if (!make_queue || !init || !make_string || !free_string || !activate) return false;

    init(0 /* single threaded */);   /* fails if the thread is in COM's other kind already, which works as well */
    void *queue = NULL, *name = NULL, *object = NULL;
    make_queue((QueueOptions){ sizeof(QueueOptions), 2 /* this thread */, 0 }, &queue);   /* fails if the app has one: fine */
    static const WCHAR class_name[] = L"Windows.UI.Composition.Compositor";
    if (FAILED(make_string(class_name, (UINT32)(sizeof class_name / sizeof *class_name - 1), &name))) return false;
    HRESULT hr = activate(name, &object);
    free_string(name);
    if (FAILED(hr)) return false;
    com.compositor3 = query(object, &ID_COMPOSITOR3);
    com.compositor7 = query(object, &ID_COMPOSITOR7);
    com.desktop = query(object, &ID_DESKTOP);
    WNDCLASSW wc = { .lpfnWndProc = DefWindowProcW, .hInstance = GetModuleHandleW(NULL), .lpszClassName = CLASS };
    if (com.compositor3 && com.compositor7 && com.desktop && RegisterClassW(&wc)) com.compositor = query(object, &ID_COMPOSITOR);
    drop(object);
    /* Nothing is sent to a window that goes to another virtual desktop. This is, only for our own windows. */
    if (com.compositor)
        SetWinEventHook(0x8017 /* EVENT_OBJECT_CLOAKED */, 0x8018 /* UNCLOAKED */, NULL, cloak_changed, GetCurrentProcessId(), 0,
                        WINEVENT_OUTOFCONTEXT);
    return com.compositor != NULL;
}

/* The companion's window and the root of its visuals. */
static bool open_companion(Blur *b) {
    /* Layered and transparent: the mouse goes through it to other programs. */
    DWORD ex = WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
               ((DWORD)GetWindowLongPtrW(b->owner, GWL_EXSTYLE) & WS_EX_TOPMOST);
    b->hwnd = CreateWindowExW(ex, CLASS, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!b->hwnd) return false;
    BOOL on = TRUE;
    int square = 1;
    DwmSetWindowAttribute(b->hwnd, 3 /* DWMWA_TRANSITIONS_FORCEDISABLED */, &on, sizeof on);
    DwmSetWindowAttribute(b->hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &square, sizeof square);
    if (FAILED(DwmSetWindowAttribute(b->hwnd, 17 /* DWMWA_USE_HOSTBACKDROPBRUSH */, &on, sizeof on))) return false;

    void *root = NULL, *visual = NULL, *target = NULL;
    bool ok = SUCCEEDED(CALL(com.desktop, DESKTOP_CREATE_TARGET, HWND, BOOL, void **)(com.desktop, b->hwnd, FALSE, &b->target)) &&
              (target = query(b->target, &ID_TARGET)) != NULL &&
              SUCCEEDED(CALL(com.compositor, COMPOSITOR_CREATE_CONTAINER, void **)(com.compositor, &root)) &&
              (visual = query(root, &ID_VISUAL)) != NULL &&
              SUCCEEDED(CALL(target, TARGET_PUT_ROOT, void *)(target, visual)) &&
              SUCCEEDED(CALL(root, CONTAINER_CHILDREN, void **)(root, &b->children));
    drop(target), drop(visual), drop(root);
    return ok;
}

static bool add_piece(Blur *b) {
    void *sprite = NULL, *backdrop = NULL, *brush = NULL, *clip = NULL;
    Piece p = { 0 };
    bool ok = SUCCEEDED(CALL(com.compositor, COMPOSITOR_CREATE_SPRITE, void **)(com.compositor, &sprite)) &&
              SUCCEEDED(CALL(com.compositor3, COMPOSITOR3_HOST_BACKDROP, void **)(com.compositor3, &backdrop)) &&
              SUCCEEDED(CALL(com.compositor7, COMPOSITOR7_CREATE_CLIP, void **)(com.compositor7, &p.clip)) &&
              (brush = query(backdrop, &ID_BRUSH)) != NULL && (clip = query(p.clip, &ID_CLIP)) != NULL &&
              (p.visual = query(sprite, &ID_VISUAL)) != NULL &&
              SUCCEEDED(CALL(sprite, SPRITE_PUT_BRUSH, void *)(sprite, brush)) &&
              SUCCEEDED(CALL(p.visual, VISUAL_PUT_CLIP, void *)(p.visual, clip)) &&
              SUCCEEDED(CALL(p.visual, VISUAL_PUT_BORDER_MODE, int)(p.visual, 1 /* soft */)) &&
              SUCCEEDED(CALL(b->children, CHILDREN_INSERT_TOP, void *)(b->children, p.visual));
    drop(sprite), drop(backdrop), drop(brush), drop(clip);
    if (ok) b->pieces[b->made++] = p;
    else drop(p.visual), drop(p.clip);
    return ok;
}

static void put_box(const Piece *p, const BareBlurBox *box) {
    void *v = p->visual, *c = p->clip;
    float w = box->rect.w > 0 ? box->rect.w : 0, h = box->rect.h > 0 ? box->rect.h : 0, r = box->radius > 0 ? box->radius : 0;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    CALL(v, VISUAL_PUT_OFFSET, Vec3)(v, (Vec3){ box->rect.x, box->rect.y, 0 });
    CALL(v, VISUAL_PUT_SIZE, Vec2)(v, (Vec2){ w, h });
    CALL(v, VISUAL_PUT_OPACITY, float)(v, box->opacity < 0 ? 0 : box->opacity > 1 ? 1 : box->opacity);
    CALL(c, CLIP_RIGHT, float)(c, w);
    CALL(c, CLIP_BOTTOM, float)(c, h);
    static const int corners[4] = { CLIP_TOP_LEFT, CLIP_TOP_RIGHT, CLIP_BOTTOM_LEFT, CLIP_BOTTOM_RIGHT };
    for (int i = 0; i < 4; i++) CALL(c, corners[i], Vec2)(c, (Vec2){ r, r });
}

static bool grow(Blur *b, int n) {
    if (n <= b->cap) return true;
    int cap = n > 8 ? n * 2 : 8;
    Piece *pieces = realloc(b->pieces, (size_t)cap * sizeof *pieces);
    if (pieces) b->pieces = pieces;
    BareBlurBox *boxes = realloc(b->boxes, (size_t)cap * sizeof *boxes);
    if (boxes) b->boxes = boxes;
    if (!pieces || !boxes) return false;
    b->cap = cap;
    return true;
}

static Blur *open_blur(HWND owner) {
    if (GetWindowLongPtrW(owner, GWL_STYLE) & WS_CHILD) return NULL;   /* inside another program's window: nothing goes behind it */
    Blur *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->owner = owner;
    if (!open_companion(b) || !SetPropW(owner, PROP, (HANDLE)b)) {
        drop(b->children), drop(b->target);
        if (b->hwnd) DestroyWindow(b->hwnd);
        free(b);
        return NULL;
    }
    b->old_proc = (WNDPROC)SetWindowLongPtrW(owner, GWLP_WNDPROC, (LONG_PTR)owner_proc);
    return b;
}

bool bare__window_blur(void *hwnd, const BareBlurBox *boxes, int n) {
    if (!hwnd) return false;
    Blur *b = (Blur *)GetPropW((HWND)hwnd, PROP);
    if (!b && (!start() || !(b = open_blur((HWND)hwnd)))) return false;
    if (n < 0) n = 0;
    if (!grow(b, n)) return false;
    int had = b->n;
    for (int i = 0; i < n; i++) {
        bool fresh = i >= had;
        if (i >= b->made && !add_piece(b)) { n = i; break; }
        if (fresh || memcmp(&boxes[i], &b->boxes[i], sizeof *boxes)) {
            put_box(&b->pieces[i], &boxes[i]);
            b->boxes[i] = boxes[i];
        }
        if (fresh) CALL(b->pieces[i].visual, VISUAL_PUT_VISIBLE, unsigned char)(b->pieces[i].visual, 1);
    }
    for (int i = n; i < had; i++) CALL(b->pieces[i].visual, VISUAL_PUT_VISIBLE, unsigned char)(b->pieces[i].visual, 0);
    b->n = n;
    if (!n != !had) follow(b);
    return true;
}
