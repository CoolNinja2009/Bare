/* picture.c: see picture.h. */
#include "picture.h"
#include "paths.h"
#include "../backend/headless/headless.h"
#include <stdlib.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC   /* the app may have its own */
#define STBI_WRITE_NO_STDIO
#if defined(_MSC_VER)
#  pragma warning(push, 0)
#  pragma warning(disable : 4505)
#elif defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image_write.h"
#if defined(_MSC_VER)
#  pragma warning(pop)
#elif defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif

typedef struct Out { FILE *file; bool ok; } Out;

static void put_png(void *user, void *data, int size) {
    Out *o = user;
    if (fwrite(data, 1, (size_t)size, o->file) != (size_t)size) o->ok = false;
}

const char *bare__picture_mark(void) { return bare__headless_used_canvas() ? "   ! canvases are only marked in it without --gpu" : ""; }

const char *bare__picture_save(void *window, const char *path) {
    int w = 0, h = 0;
    const uint32_t *px = bare__headless_pixels(window, &w, &h);
    if (!px) {
        const char *broken = bare__headless_gpu_failure(window);
        return broken ? broken : "the window wasn't drawn";
    }
    size_t n = (size_t)w * (size_t)h;
    unsigned char *rgb = malloc(n * 3);
    if (!rgb) return "out of memory";
    for (size_t i = 0; i < n; i++)
        rgb[i * 3] = (unsigned char)(px[i] >> 16), rgb[i * 3 + 1] = (unsigned char)(px[i] >> 8), rgb[i * 3 + 2] = (unsigned char)px[i];
    bare__path_make_folders(path);
    Out o = { bare__path_open(path, "wb"), true };
    bool ok = o.file && stbi_write_png_to_func(put_png, &o, w, h, 3, rgb, w * 3) && o.ok;
    if (o.file && fclose(o.file)) ok = false;
    free(rgb);
    return ok ? NULL : "can't write";
}
