/* see_through_win32.c: see-through windows on Windows, as layered windows with alpha per pixel (see_through.h). */
#include "see_through.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

struct BareLayered {
    HWND    hwnd;
    HDC     dc;
    HBITMAP bitmap;
    HGDIOBJ old;
    void   *bits;
    int     w, h;
};

BareLayered *bare__layered_open(SDL_Window *window) {
    HWND hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
    if (!hwnd) return NULL;
    BareLayered *l = SDL_calloc(1, sizeof *l);
    if (!l) return NULL;
    l->hwnd = hwnd;
    l->dc = CreateCompatibleDC(NULL);
    if (!l->dc) { SDL_free(l); return NULL; }
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
    return l;
}

static bool fit(BareLayered *l, int w, int h) {
    if (l->bitmap && l->w == w && l->h == h) return true;
    if (l->bitmap) {
        SelectObject(l->dc, l->old);
        DeleteObject(l->bitmap);
        l->bitmap = NULL;
    }
    BITMAPINFO info;
    memset(&info, 0, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;   /* top row first */
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    l->bitmap = CreateDIBSection(l->dc, &info, DIB_RGB_COLORS, &l->bits, NULL, 0);
    if (!l->bitmap) return false;
    l->old = SelectObject(l->dc, l->bitmap);
    l->w = w, l->h = h;
    return true;
}

bool bare__layered_show(BareLayered *l, const void *pixels, int width, int height, int pitch, bool bgra) {
    if (!l || width <= 0 || height <= 0 || !fit(l, width, height)) return false;
    GdiFlush();
    size_t row = (size_t)width * 4;
    for (int y = 0; y < height; y++) {
        const unsigned char *s = (const unsigned char *)pixels + (size_t)y * (size_t)pitch;
        unsigned char *d = (unsigned char *)l->bits + (size_t)y * row;
        if (bgra) { memcpy(d, s, row); continue; }
        for (size_t i = 0; i < row; i += 4) d[i] = s[i + 2], d[i + 1] = s[i + 1], d[i + 2] = s[i], d[i + 3] = s[i + 3];
    }
    SIZE size = { width, height };
    POINT from = { 0, 0 };
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    /* No position: a frame must never move a window that is being dragged. */
    return UpdateLayeredWindow(l->hwnd, NULL, NULL, &size, l->dc, &from, 0, &blend, ULW_ALPHA) != 0;
}

void bare__layered_close(BareLayered *l) {
    if (!l) return;
    if (l->bitmap) {
        SelectObject(l->dc, l->old);
        DeleteObject(l->bitmap);
    }
    DeleteDC(l->dc);
    SDL_free(l);
}
#else
BareLayered *bare__layered_open(SDL_Window *window) { (void)window; return NULL; }
bool bare__layered_show(BareLayered *l, const void *pixels, int width, int height, int pitch, bool bgra) {
    (void)l; (void)pixels; (void)width; (void)height; (void)pitch; (void)bgra;
    return false;
}
void bare__layered_close(BareLayered *l) { (void)l; }
#endif
