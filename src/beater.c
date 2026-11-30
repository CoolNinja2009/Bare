/* beater.c: the Beater, Bare's instant start.
 *
 * The window's first real frame waits for the GPU device (~200 ms on Windows, mostly the driver). The Beater doesn't
 * wait: when the app quits, its last frame is saved; at the next start the window opens at once showing that
 * picture through the platform's software surface, and the live UI replaces it as soon as the GPU is up. Phones
 * start apps the same way. This file only finds, writes and reads the snapshot; src/bare.c decides when. */
#include "beater.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0755)
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#define MAGIC   0x54414542u   /* "BEAT" */
#define VERSION 1u
#define MAX_SIDE 16384

typedef struct Header {
    uint32_t magic, version;
    int32_t  width, height;
    uint32_t bgra;
} Header;

static void exe_path(char *out, size_t cap) {
    out[0] = 0;
#if defined(_WIN32)
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    if (n >= cap) out[0] = 0;
#elif defined(__APPLE__)
    uint32_t size = (uint32_t)cap;
    if (_NSGetExecutablePath(out, &size) != 0) out[0] = 0;
#elif defined(__linux__)
    ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    out[n > 0 ? n : 0] = 0;
#endif
}

static uint64_t fnv1a(uint64_t h, const char *s) {
    for (; s && *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ull;
    return h;
}

/* The cache folder, made if missing: Windows %LOCALAPPDATA%\Bare, macOS ~/Library/Caches/Bare, elsewhere
 * $XDG_CACHE_HOME/bare or ~/.cache/bare. Never a roaming folder: this is a few MB that can always be thrown away. */
static bool cache_dir(char *out, size_t cap) {
#if defined(_WIN32)
    const char *base = getenv("LOCALAPPDATA");
    if (!base || !*base) return false;
    if ((size_t)snprintf(out, cap, "%s\\Bare", base) >= cap) return false;
#elif defined(__APPLE__)
    const char *home = getenv("HOME");
    if (!home || !*home) return false;
    if ((size_t)snprintf(out, cap, "%s/Library/Caches/Bare", home) >= cap) return false;
#else
    const char *xdg = getenv("XDG_CACHE_HOME"), *home = getenv("HOME");
    if (xdg && *xdg) {
        if ((size_t)snprintf(out, cap, "%s/bare", xdg) >= cap) return false;
    } else if (home && *home) {
        char dot[1024];
        if ((size_t)snprintf(dot, sizeof dot, "%s/.cache", home) >= sizeof dot) return false;
        make_dir(dot);
        if ((size_t)snprintf(out, cap, "%s/bare", dot) >= cap) return false;
    } else {
        return false;
    }
#endif
    make_dir(out);   /* fails harmlessly when it exists */
    return true;
}

bool bare__beater_path(const char *title, char *out, size_t cap) {
    char dir[1024], exe[1024];
    if (!out || cap == 0 || !cache_dir(dir, sizeof dir)) return false;
    exe_path(exe, sizeof exe);
    uint64_t h = fnv1a(fnv1a(14695981039346656037ull, exe), "\n");
    h = fnv1a(h, title ? title : "");
#ifdef _WIN32
    const char sep = '\\';
#else
    const char sep = '/';
#endif
    return (size_t)snprintf(out, cap, "%s%cstart-%016llx.beat", dir, sep, (unsigned long long)h) < cap;
}

void *bare__beater_load(const char *path, int *width, int *height, bool *bgra) {
    if (!path) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    Header h;
    void *pixels = NULL;
    if (fread(&h, sizeof h, 1, f) == 1 && h.magic == MAGIC && h.version == VERSION && h.width > 0 &&
        h.height > 0 && h.width <= MAX_SIDE && h.height <= MAX_SIDE) {
        size_t size = (size_t)h.width * (size_t)h.height * 4;
        pixels = malloc(size);
        if (pixels && fread(pixels, 1, size, f) != size) {
            free(pixels);
            pixels = NULL;
        }
    }
    fclose(f);
    if (pixels) {
        if (width) *width = h.width;
        if (height) *height = h.height;
        if (bgra) *bgra = h.bgra != 0;
    }
    return pixels;
}

bool bare__beater_save(const char *path, const void *pixels, int width, int height, int pitch, bool bgra) {
    if (!path || !pixels || width <= 0 || height <= 0 || width > MAX_SIDE || height > MAX_SIDE || pitch < width * 4)
        return false;
    char tmp[1100];
    if ((size_t)snprintf(tmp, sizeof tmp, "%s.tmp", path) >= sizeof tmp) return false;
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    Header h = { MAGIC, VERSION, width, height, bgra ? 1u : 0u };
    bool ok = fwrite(&h, sizeof h, 1, f) == 1;
    for (int y = 0; ok && y < height; y++)
        ok = fwrite((const unsigned char *)pixels + (size_t)y * (size_t)pitch, (size_t)width * 4, 1, f) == 1;
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(path);   /* Windows' rename won't replace */
        ok = rename(tmp, path) == 0;
    }
    if (!ok) remove(tmp);
    return ok;
}
