/* renderer_headless.c: the CPU renderer (sdl3/soft.c) behind the headless platform. Pictures stay in memory, one per window.
 *
 * Most frames of a test are never looked at, so a frame only brings its images and letters, and is drawn when somebody
 * asked for a picture (bare__headless_draw_next) or for all of them (draw_always). It never waits: time isn't real here. */
#include "headless.h"
#include "../sdl3/soft.h"
#include <stdlib.h>
#include <string.h>

typedef struct Picture {   /* a window's part of the renderer */
    struct Picture *next;
    void     *window;
    uint32_t *px;          /* its last drawn frame; soft.c has one picture for all windows */
    int       w, h;
    unsigned  drawn;       /* `asked` when it was last drawn: a new window has its first frame drawn */
} Picture;

static struct {
    BareSoft   *soft;      /* images and letters are the app's, not a window's */
    Picture    *pictures;
    unsigned    asked;     /* counts bare__headless_draw_next */
    const char *needs_gpu;
    bool        used_canvas;
} r;

void bare__headless_draw_next(void) { r.asked++; }
const char *bare__headless_needs_gpu(void) { return r.needs_gpu; }
bool bare__headless_used_canvas(void) { return r.used_canvas; }

bool bare__headless_drawn(void *window) {
    const Picture *p = r.pictures;
    while (p && p->window != window) p = p->next;
    return p && p->px && p->drawn == r.asked;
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
    r.used_canvas = false;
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
        case BARE_GPU_READ: r.needs_gpu = "it reads a canvas back (bare_canvas_read)"; break;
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

static bool render(void *self, const BareDrawList *list, unsigned flags) {
    Picture *p = self;
    look_at_ops(list);
    bool draw = !(flags & BARE_RENDER_RESOURCES) && list->width > 0 && list->height > 0 &&
                (bare__headless_asked()->draw_always || p->drawn != r.asked);
    BareDrawList l = *list;
    if (!draw) l.cmd_count = 0;
    if (l.width < 1 || l.height < 1) l.width = l.height = 1;
    const uint32_t *px = bare__soft_frame(r.soft, &l);
    if (draw) {
        p->drawn = r.asked;
        if (px) keep(p, px, l.width, l.height);
    }
    for (int i = 0; i < list->op_count; i++)   /* an app may wait for its answer */
        if (list->ops[i].kind == BARE_GPU_READ) list->ops[i].as.read.done(list->ops[i].as.read.user, &(BarePixels){ 0 });
    return true;
}

BareRenderer bare__headless_renderer(void) {
    BareRenderer it = { .init = init, .render = render, .shutdown = shutdown_renderer, .add_window = add_window,
                        .remove_window = remove_window };
    return it;
}
