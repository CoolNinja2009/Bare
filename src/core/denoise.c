/* denoise.c: bare_denoise, its per-call-site state, and Bare's own denoiser.
 *
 * bare_denoise finds the state of its call site (or .id), hands the guides to
 * the denoiser (Bare's own unless .denoiser says otherwise) and returns what
 * it made. States not used for a frame are freed at the end of it, like
 * nodes, so a denoiser can keep canvases without the app managing them.
 *
 * Bare's own denoiser is six fragment passes over its own canvases (the
 * shaders are in shaders/denoise/, docs/DENOISER.md has the reasoning):
 *
 *   prepass   fireflies clamped against their neighbours, a small blur sized by
 *             hit distance; the guides repacked (normal, depth, id) and the
 *             screen-space slope of 1/depth, which makes plane tests need no camera
 *   temporal  this frame joins each surface's history, found by the motion
 *             vectors; a fast history beside it cuts the slow one short where
 *             the lighting changed (anti-lag)
 *   fix       pixels with a few frames of history borrow from their surface
 *   blur      a rotated Poisson disk, radius from history length and hit distance;
 *   post-blur the same, half as wide: its result is next frame's history
 *   resolve   x albedo + emission, then temporal antialiasing (clamped history) */
#include "internal.h"
#include "denoise_shaders.h"
#include <string.h>

enum { DN_PREPASS, DN_TEMPORAL, DN_FIX, DN_BLUR, DN_RESOLVE, DN_SHADER_COUNT };

#define DN_MAX_HISTORY 64.0f   /* frames: more converges further, adapts slower */
#define DN_BLUR_RADIUS 22.0f   /* pixels, for one frame of history far from contacts */

typedef struct DnParams { float size[4], frame[4], pass[4]; } DnParams;   /* shaders/denoise/common.glsl */

typedef struct Builtin {
    int       width, height, cur;
    BareImage pre, grad, accum, fixed, blur;
    BareImage guide[2], fast[2], moments[2], history[2], taa[2];   /* [cur] this frame's, [1 - cur] last frame's */
} Builtin;

static void free_canvases(Builtin *b) {
    BareImage *all = &b->pre;
    BareImage *end = &b->taa[1] + 1;
    for (BareImage *i = all; i < end; i++)
        if (*i) bare_image_free(*i), *i = 0;
}

static void make_canvases(Builtin *b, int w, int h) {
    b->pre = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
    b->grad = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
    b->accum = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
    b->fixed = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
    b->blur = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
    for (int k = 0; k < 2; k++) {
        b->guide[k] = bare_canvas(.width = w, .height = h, .format = BARE_RGBA32F, .nearest = true);
        b->fast[k] = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
        b->moments[k] = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
        b->history[k] = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
        b->taa[k] = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F);   /* filtered: read between pixels */
    }
    b->width = w, b->height = h;
}

static bool load_shaders(BareContext *ctx) {
    static const BareShaderCode *const code[DN_SHADER_COUNT] = {
        &denoise_prepass_shader, &denoise_temporal_shader, &denoise_fix_shader, &denoise_blur_shader,
        &denoise_resolve_shader,
    };
    for (int i = 0; i < DN_SHADER_COUNT; i++) {
        if (ctx->denoise_shaders[i] && bare__shader(ctx, ctx->denoise_shaders[i])) continue;
        ctx->denoise_shaders[i] = bare_shader(code[i]);
        if (!ctx->denoise_shaders[i]) return false;
    }
    return true;
}

static BareImage builtin_run(void *user, void **state, const BareDenoiseInput *in) {
    (void)user;
    BareContext *ctx = bare_ctx_current();
    if (!ctx || !load_shaders(ctx)) return 0;
    Builtin *b = *state;
    if (!b) {
        b = bare__alloc(&ctx->alloc, sizeof *b);
        if (!b) return 0;
        memset(b, 0, sizeof *b);
        *state = b;
    }
    bool reset = in->reset || in->frame == 0;
    if (b->width != in->width || b->height != in->height) {
        free_canvases(b);
        make_canvases(b, in->width, in->height);
        reset = true;
    }
    const BareShader *sh = ctx->denoise_shaders;
    const BareDenoiseGuides *g = &in->guides;
    BareImage blue = bare_blue_noise();
    int k = b->cur, p = 1 - k;
    float w = (float)in->width, h = (float)in->height;
    DnParams pr = { { w, h, 1 / w, 1 / h },
                    { (float)(in->frame & 0xffffff), in->strength, reset ? 1.f : 0.f, (float)in->view },
                    { 0, DN_MAX_HISTORY, 0, 0 } };

    bare_pass(.target = b->pre, .extra_targets = { b->guide[k], b->grad }, .shader = sh[DN_PREPASS],
              .inputs = { g->diffuse, g->surface, g->depth_motion, blue }, BARE_PARAMS(pr));
    bare_pass(.target = b->accum, .extra_targets = { b->fast[k], b->moments[k] }, .shader = sh[DN_TEMPORAL],
              .inputs = { b->pre, b->guide[k], g->depth_motion, b->history[p], b->fast[p], b->moments[p],
                          b->guide[p], b->grad },
              BARE_PARAMS(pr));
    bare_pass(.target = b->fixed, .shader = sh[DN_FIX], .inputs = { b->accum, b->guide[k], b->grad, b->moments[k], blue },
              BARE_PARAMS(pr));
    pr.pass[0] = DN_BLUR_RADIUS * in->strength;
    bare_pass(.target = b->blur, .shader = sh[DN_BLUR], .inputs = { b->fixed, b->guide[k], b->grad, b->moments[k], blue },
              BARE_PARAMS(pr));
    pr.pass[0] *= 0.5f, pr.pass[2] = 1;   /* the post-blur: half as wide, rotated differently */
    bare_pass(.target = b->history[k], .shader = sh[DN_BLUR],
              .inputs = { b->blur, b->guide[k], b->grad, b->moments[k], blue }, BARE_PARAMS(pr));
    bare_pass(.target = b->taa[k], .shader = sh[DN_RESOLVE],
              .inputs = { b->history[k], g->albedo, g->emission, b->guide[k], g->depth_motion, b->taa[p], b->guide[p],
                          g->diffuse, b->moments[k] },
              BARE_PARAMS(pr));
    b->cur = p;
    return b->taa[k];
}

static void builtin_free(void *user, void *state) {
    (void)user;
    BareContext *ctx = bare_ctx_current();
    Builtin *b = state;
    if (!ctx || !b) return;
    free_canvases(b);
    bare__free(&ctx->alloc, b, sizeof *b);
}

static const BareDenoiser builtin = { "bare", NULL, builtin_run, builtin_free };

/* ---- the call ------------------------------------------------------------ */

void bare_denoise_guides(BareDenoiseGuides *g, int width, int height) {
    if (!g) return;
    BareImage *all = &g->diffuse;
    for (int i = 0; i < 5; i++)
        if (all[i]) bare_image_free(all[i]), all[i] = 0;
    if (width <= 0 || height <= 0) return;
    g->diffuse = bare_canvas(.width = width, .height = height, .format = BARE_RGBA16F, .nearest = true);
    g->surface = bare_canvas(.width = width, .height = height, .format = BARE_RGBA16F, .nearest = true);
    g->depth_motion = bare_canvas(.width = width, .height = height, .format = BARE_RGBA32F, .nearest = true);
    g->albedo = bare_canvas(.width = width, .height = height, .format = BARE_RGBA16F, .nearest = true);
    g->emission = bare_canvas(.width = width, .height = height, .format = BARE_RGBA16F, .nearest = true);
}

static void free_slot(BareDenoiseSlot *s) {
    if (s->state && s->denoiser && s->denoiser->free_state) s->denoiser->free_state(s->denoiser->user, s->state);
    s->state = NULL;
}

static BareDenoiseSlot *find_slot(BareContext *ctx, uint64_t key) {
    for (int i = 0; i < ctx->denoise_count; i++)
        if (ctx->denoise[i].key == key) return &ctx->denoise[i];
    if (ctx->denoise_count == ctx->denoise_cap) {
        int cap = ctx->denoise_cap ? ctx->denoise_cap * 2 : 4;
        BareDenoiseSlot *n = bare__realloc(&ctx->alloc, ctx->denoise, (size_t)ctx->denoise_cap * sizeof *n,
                                           (size_t)cap * sizeof *n);
        if (!n) return NULL;
        ctx->denoise = n, ctx->denoise_cap = cap;
    }
    BareDenoiseSlot *s = &ctx->denoise[ctx->denoise_count++];
    memset(s, 0, sizeof *s);
    s->key = key;
    s->used = UINT64_MAX;
    return s;
}

static bool check_guides(BareContext *ctx, const BareDenoiseGuides *g, const char *file, int line, int *w, int *h) {
    static const char *const names[5] = { "diffuse", "surface", "depth_motion", "albedo", "emission" };
    const BareImage *all = &g->diffuse;
    for (int i = 0; i < 5; i++) {
        const BareImageRec *r = bare__image(ctx, all[i]);
        if (!r || !r->canvas || r->format == BARE_DEPTH) {
            bare__log(ctx, "bare_denoise at %s:%d: .guides.%s must be a live colour canvas (bare_denoise_guides "
                      "makes all five)", file, line, names[i]);
            return false;
        }
        if (i == 0) *w = r->width, *h = r->height;
        else if (r->width != *w || r->height != *h) {
            bare__log(ctx, "bare_denoise at %s:%d: .guides.%s is %dx%d, .guides.diffuse is %dx%d; they must match",
                      file, line, names[i], r->width, r->height, *w, *h);
            return false;
        }
    }
    return true;
}

BareImage bare_denoise_(const BareDenoise *d, const char *file, int line) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) {
        bare__log(NULL, "bare_denoise called before bare_window");
        return 0;
    }
    int w = 0, h = 0;
    if (!check_guides(ctx, &d->guides, file, line, &w, &h)) return 0;
    const BareDenoiser *den = d->denoiser ? d->denoiser : &builtin;
    if (!den->run) {
        bare__log(ctx, "bare_denoise at %s:%d: .denoiser has no run function", file, line);
        return 0;
    }
    if (!(d->strength >= 0) || (unsigned)d->view > BARE_DENOISE_MOTION) {
        bare__log(ctx, "bare_denoise at %s:%d: .strength must be positive (0 = 1) and .view a BareDenoiseView",
                  file, line);
        return 0;
    }
    uint64_t key = d->id ? d->id : bare__hash_u64(bare__hash_str(BARE__FNV_OFFSET ^ 0xde, file), (uint64_t)line);
    BareDenoiseSlot *s = find_slot(ctx, key);
    if (!s) return 0;
    if (s->used == ctx->frame_index) {
        bare__log(ctx, "bare_denoise at %s:%d: called twice in a frame for the same picture; give each an .id",
                  file, line);
        return s->last;
    }
    if (s->denoiser != den) {   /* another denoiser here now: the old state means nothing to it */
        free_slot(s);
        s->denoiser = den, s->frame = 0;
    }
    s->used = ctx->frame_index;
    BareDenoiseInput in = { d->guides, w, h, d->reset, d->strength > 0 ? d->strength : 1.0f, d->view, s->frame++ };
    s->last = den->run(den->user, &s->state, &in);
    return s->last;
}

void bare__denoise_evict(BareContext *ctx) {
    for (int i = 0; i < ctx->denoise_count;) {
        if (ctx->denoise[i].used == ctx->frame_index) {
            i++;
            continue;
        }
        free_slot(&ctx->denoise[i]);
        ctx->denoise[i] = ctx->denoise[--ctx->denoise_count];
    }
}

void bare__denoise_free(BareContext *ctx) {
    for (int i = 0; i < ctx->denoise_count; i++) free_slot(&ctx->denoise[i]);
    bare__free(&ctx->alloc, ctx->denoise, (size_t)ctx->denoise_cap * sizeof *ctx->denoise);
    ctx->denoise = NULL, ctx->denoise_count = ctx->denoise_cap = 0;
}
