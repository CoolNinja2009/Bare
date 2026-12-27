/* renderer_headless.c: the CPU renderer (sdl3/soft.c) behind the headless platform, or with the option gpu SDL's GPU renderer. Pictures
 * stay in memory, one per window.
 *
 * Most frames of a test are never looked at, so a frame only brings its images and letters, and is drawn when somebody
 * asked for a picture (bare__headless_draw_next) or for all of them (draw_always). It never waits: time isn't real here. */
#include "headless.h"
#include "../sdl3/soft.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

BareRenderer bare__sdl3gpu_renderer(void);
bool         bare__sdl3gpu_has_device(void);
const char  *bare__sdl3gpu_failure(void);   /* why the last offscreen frame isn't what the app drew, or NULL */

typedef struct Picture {   /* a window's part of the renderer */
    struct Picture *next;
    void     *window;
    uint32_t *px;          /* its last drawn frame; soft.c has one picture for all windows */
    int       w, h;
    void     *target;      /* the option gpu: its part of that renderer */
    char      failure[300]; /* the option gpu: why it has no picture */
    unsigned  drawn;       /* `asked` when it was last drawn: a new window has its first frame drawn */
} Picture;

static struct {
    BareSoft   *soft;      /* images and letters are the app's, not a window's */
    Picture    *pictures;
    unsigned    asked;     /* counts bare__headless_draw_next */
    const char *needs_gpu;
    bool        used_canvas, reads;
    BareRenderer gpu;      /* the option gpu */
    char        refusal[512];
} r;

void bare__headless_draw_next(void) { r.asked++; }
const char *bare__headless_needs_gpu(void) { return r.needs_gpu; }
bool bare__headless_used_canvas(void) { return r.used_canvas; }
bool bare__headless_reads(void) { return r.reads; }

const char *bare__headless_refusal(void) { return *r.refusal ? r.refusal : NULL; }

bool bare__headless_drawn(void *window) {
    const Picture *p = r.pictures;
    while (p && p->window != window) p = p->next;
    return p && p->px && p->drawn == r.asked;
}

const char *bare__headless_gpu_failure(void *window) {
    const Picture *p = r.pictures;
    while (p && p->window != window) p = p->next;
    return p && *p->failure ? p->failure : NULL;
}

const uint32_t *bare__headless_pixels(void *window, int *w, int *h) {
    const Picture *p = r.pictures;
    while (p && p->window != window) p = p->next;
    if (w) *w = p ? p->w : 0;
    if (h) *h = p ? p->h : 0;
    return p ? p->px : NULL;
}

static void *add_window(const BarePlatform *platform) {
    Picture *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->window = platform->self;
    p->next = r.pictures;
    r.pictures = p;
    return p;
}

static void remove_window(void *self) {
    Picture *p = self;
    for (Picture **at = &r.pictures; *at; at = &(*at)->next)
        if (*at == p) { *at = p->next; break; }
    free(p->px);
    free(p);
}

static void *init(const BarePlatform *platform) {
    r.needs_gpu = NULL;
    r.used_canvas = r.reads = false;
    r.soft = bare__soft_new();
    if (!r.soft) return NULL;
    bare__soft_rest(r.soft, true);   /* no GPU comes later, so it keeps no log of what was uploaded */
    bare__soft_mark_canvases(r.soft);
    return add_window(platform);
}

static void shutdown_renderer(void *self) {
    (void)self;
    while (r.pictures) remove_window(r.pictures);
    bare__soft_free(r.soft);
    r.soft = NULL;
    r.asked = 0;
}

static void look_at_ops(const BareDrawList *list) {
    for (int i = 0; i < list->op_count; i++) {
        const BareGpuOp *op = &list->ops[i];
        switch (op->kind) {
        case BARE_GPU_IMAGE_CREATE: r.used_canvas |= op->as.image.renderable; break;
        case BARE_GPU_PASS: case BARE_GPU_DRAW: case BARE_GPU_COMPUTE: r.used_canvas = true; break;
        case BARE_GPU_READ: r.reads = true, r.needs_gpu = "it reads a canvas back (bare_canvas_read)"; break;
        case BARE_GPU_SCENE_CREATE: case BARE_GPU_SCENE_MOVE: case BARE_GPU_SCENE_DESTROY:
            if (!r.needs_gpu) r.needs_gpu = "it traces rays (bare_scene)";
            break;
        default: break;
        }
    }
}

static void keep(Picture *p, const uint32_t *px, int w, int h) {
    size_t n = (size_t)w * (size_t)h * sizeof *px;
    if (p->w != w || p->h != h) {
        free(p->px);
        p->px = malloc(n);
        p->w = p->px ? w : 0, p->h = p->px ? h : 0;
    }
    if (p->px) memcpy(p->px, px, n);
}

static bool is_drawn(const Picture *p, const BareDrawList *list, unsigned flags) {
    return !(flags & BARE_RENDER_RESOURCES) && list->width > 0 && list->height > 0 &&
           (bare__headless_asked()->draw_always || bare__headless_asked()->timed || p->drawn != r.asked);
}

static bool render(void *self, const BareDrawList *list, unsigned flags) {
    Picture *p = self;
    look_at_ops(list);
    bool draw = is_drawn(p, list, flags);
    BareDrawList l = *list;
    if (!draw) l.cmd_count = 0;
    if (l.width < 1 || l.height < 1) l.width = l.height = 1;
    const uint32_t *px = bare__soft_frame(r.soft, &l);
    if (draw) {
        p->drawn = r.asked;
        if (px && !bare__headless_asked()->timed) keep(p, px, l.width, l.height);
    }
    for (int i = 0; i < list->op_count; i++)   /* an app may wait for its answer */
        if (list->ops[i].kind == BARE_GPU_READ) list->ops[i].as.read.done(list->ops[i].as.read.user, &(BarePixels){ 0 });
    return true;
}

/* ---- the option gpu ------------------------------------------------------------ */

static void *gpu_picture(const BarePlatform *platform, void *target) {
    Picture *p = target ? add_window(platform) : NULL;
    if (p) p->target = target;
    return p;
}

static void *gpu_add_window(const BarePlatform *platform) { return gpu_picture(platform, r.gpu.add_window(platform)); }

static void gpu_remove_window(void *self) {
    r.gpu.remove_window(((Picture *)self)->target);
    remove_window(self);
}

static void *gpu_init(const BarePlatform *platform) {
    *r.refusal = 0;
    bool sdl = bare__offscreen_start();
    void *target = sdl ? r.gpu.init(platform) : NULL;
    if (target) return gpu_picture(platform, target);
#ifdef __APPLE__
    if (sdl && !bare__sdl3gpu_has_device()) {   /* SDL makes a Metal device only with a video driver that has Metal views */
        snprintf(r.refusal, sizeof r.refusal, "--gpu is not supported on macOS yet");
        return NULL;
    }
#endif
    snprintf(r.refusal, sizeof r.refusal, "%s: %s", sdl && !bare__sdl3gpu_has_device() ? "there is no GPU for --gpu" : "--gpu couldn't start",
             bare__offscreen_error());
    return NULL;
}

static void gpu_shutdown(void *self) {
    (void)self;
    r.gpu.shutdown(NULL);   /* with every window's part of it */
    while (r.pictures) remove_window(r.pictures);
    r.asked = 0;
}

static void take_frame(void *user, const void *pixels, int w, int h, int pitch, bool bgra) {
    (void)pitch, (void)bgra;   /* w * 4, and always BGRA: renderer_sdl3gpu.c's format without a swap chain */
    Picture *p = user;
    keep(p, pixels, w, h);
    p->drawn = r.asked;
    *p->failure = 0;
}

/* The app's shaders run in every frame, but its boxes are drawn only for a picture, as on the CPU. */
static bool gpu_render(void *self, const BareDrawList *list, unsigned flags) {
    Picture *p = self;
    bool draw = is_drawn(p, list, flags);
    r.gpu.render(p->target, list, draw ? 0 : BARE_RENDER_RESOURCES);
    if (!draw) return true;
    const char *why = bare__sdl3gpu_failure();
    snprintf(p->failure, sizeof p->failure, "the GPU failed: %s", why ? why : "");
    if (!why && bare__headless_asked()->timed) { *p->failure = 0; return true; }   /* it is finished: offscreen, render waits for the GPU */
    if (!why) r.gpu.last_frame(p->target, take_frame, p);   /* it empties `failure`, unless it fails too */
    if (!*p->failure) return true;
    if (!why) snprintf(p->failure, sizeof p->failure, "the GPU failed: %s", bare__offscreen_error());
    free(p->px);   /* an older frame's must not pass for this one's */
    p->px = NULL, p->w = p->h = 0;
    return true;
}

BareRenderer bare__headless_renderer(void) {
    if (bare__headless_asked()->gpu) {
        r.needs_gpu = NULL;
        r.used_canvas = r.reads = false;
        r.gpu = bare__sdl3gpu_renderer();
        return (BareRenderer){ .init = gpu_init, .render = gpu_render, .shutdown = gpu_shutdown, .add_window = gpu_add_window,
                               .remove_window = gpu_remove_window };
    }
    BareRenderer it = { .init = init, .render = render, .shutdown = shutdown_renderer, .add_window = add_window,
                        .remove_window = remove_window };
    return it;
}
