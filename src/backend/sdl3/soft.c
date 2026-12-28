/* soft.c: draw lists on the CPU, for the first frames of a window.
 *
 * A graphics driver can need 200 ms before it draws anything. Until then these functions draw the same frames as
 * shaders/bare.glsl and shaders/glass.glsl, and the platform shows them as a picture (BarePlatform.show_picture).
 * renderer_sdl3gpu.c changes to the GPU when the device is there: this file keeps all resources of the frames before that,
 * so the GPU can get them (bare__soft_replay).
 *
 * The picture is BGRA, opaque, 8 bits. Each thread takes the next few rows and draws all commands in them, until no rows are left. A glass
 * command reads what is around it, so the threads wait for each other before and after its copy of the background.
 * Canvases (passes, compute) stay empty here: only the GPU can run their shaders.
 *
 * The CPU can also draw a window for a long time (bare_window_cpu). Then a frame that is like the last one costs little: the picture has
 * parts of BAND rows, and a part is drawn only when a command in it changed. */
#include "soft.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define SSE 1
#else
#define SSE 0
#endif

#define MAX_THREADS 8
#define MAX_CLIPS 64
#define LEVELS 8
#define LOG_LIMIT (64u << 20)

#define BAND 32

typedef struct Tex { int w, h, bpp; bool canvas, nearest, uploaded; uint8_t *px; bool image; BareGpuImage desc; uint32_t version; } Tex;
typedef struct Area { int x0, y0, x1, y1; } Area;
typedef struct Blur { uint64_t key; int w, h, m; uint8_t *px; } Blur;

typedef struct Level { int w, h; uint32_t *px; } Level;

struct BareSoft {
    uint32_t *fb;
    int       w, h;
    Tex      *tex;
    uint32_t  tex_cap;
    BareGpuOp *ops;
    int        op_count, op_cap;
    size_t     op_bytes;
    bool       rest;             /* bare__soft_rest: ops has the shaders only */
    bool       mark;             /* bare__soft_mark_canvases */
    uint32_t   versions;         /* counts new pictures */
    uint64_t  *band;             /* for each part of the picture: what was drawn there */
    int        bands;
    bool      *draw;             /* ... and if this frame draws it */
    BareTextureUpload *uploads;
    Blur      *blurs;            /* shadows of glyphs, by glyph: open addressing */
    uint32_t   blur_cap, blur_count;
    Level      level[LEVELS];    /* the background of glass, with smaller copies */
    /* the threads */
    int            threads;
    SDL_Thread    *thread[MAX_THREADS];
    SDL_Semaphore *go[MAX_THREADS], *done;
    bool           quit;
    void         (*job)(struct BareSoft *, int y0, int y1);
    SDL_AtomicInt  next;         /* the next row of the job */
    int            end, chunk;
    int            making;       /* the level that make_level makes */
    Area           part;         /* ... and its pixels */
    bool           flat;         /* the levels start from the picture itself: nothing reads level 0 */
    const BareDrawList *list;
    int            from, to;     /* the commands of this job */
    Area           clips[MAX_CLIPS];
    int            depth;        /* the clips at `from` */
    const BareGlassCmd *glass;
    Area           glass_area;
    float         *grid;         /* the blurred background, each GRID pixels */
    int            grid_w, grid_h, grid_cap;
};

/* ---- resources ------------------------------------------------------------------------------------------ */

static Tex *tex_slot(BareSoft *s, uint32_t id) {
    if (id >= s->tex_cap) {
        uint32_t n = s->tex_cap ? s->tex_cap : 64;
        while (n <= id) n *= 2;
        Tex *t = SDL_realloc(s->tex, n * sizeof *t);
        if (!t) return NULL;
        memset(t + s->tex_cap, 0, (n - s->tex_cap) * sizeof *t);
        s->tex = t;
        s->tex_cap = n;
    }
    return &s->tex[id];
}

static void tex_free(Tex *t) {
    SDL_free(t->px);
    memset(t, 0, sizeof *t);
}

static const void *keep(BareSoft *s, const void *p, size_t n) {
    if (!p || !n) return NULL;
    void *c = SDL_malloc(n);
    if (c) memcpy(c, p, n);
    s->op_bytes += n;
    return c;
}

static void op_free(BareGpuOp *op) {
    switch (op->kind) {
    case BARE_GPU_IMAGE_UPLOAD: SDL_free((void *)op->as.image.pixels); break;
    case BARE_GPU_PASS: case BARE_GPU_DRAW:
        SDL_free((void *)op->as.pass.params);
        SDL_free((void *)op->as.pass.vertices);
        SDL_free((void *)op->as.pass.instances);
        break;
    case BARE_GPU_BUFFER_CREATE: case BARE_GPU_BUFFER_UPDATE: SDL_free((void *)op->as.buffer.data); break;
    case BARE_GPU_COMPUTE: SDL_free((void *)op->as.compute.params); break;
    default: break;
    }
}

bool bare__soft_can(const BareSoft *s, const BareDrawList *list) {
    if (s->op_bytes > LOG_LIMIT || list->width <= 0 || list->height <= 0) return false;
    for (int i = 0; i < list->op_count; i++) {
        BareGpuOpKind k = list->ops[i].kind;
        if (k == BARE_GPU_READ || k == BARE_GPU_SCENE_CREATE || k == BARE_GPU_SCENE_MOVE || k == BARE_GPU_SCENE_DESTROY) return false;
    }
    return true;
}

bool bare__soft_wants_gpu(const BareDrawList *list) {
    for (int i = 0; i < list->op_count; i++)
        switch (list->ops[i].kind) {
        case BARE_GPU_IMAGE_CREATE: case BARE_GPU_IMAGE_UPLOAD: case BARE_GPU_IMAGE_DESTROY: case BARE_GPU_SHADER_CREATE:
        case BARE_GPU_SHADER_DESTROY: break;
        default: return true;
        }
    return false;
}

static BareGpuOp *new_op(BareSoft *s) {
    if (s->op_count == s->op_cap) {
        int n = s->op_cap * 2 + 64;
        BareGpuOp *o = SDL_realloc(s->ops, (size_t)n * sizeof *o);
        if (!o) return NULL;
        s->ops = o;
        s->op_cap = n;
    }
    memset(&s->ops[s->op_count], 0, sizeof *s->ops);
    return &s->ops[s->op_count++];
}

static void drop_shader(BareSoft *s, uint32_t id) {
    int n = 0;
    for (int i = 0; i < s->op_count; i++) if (s->ops[i].as.shader.id != id) s->ops[n++] = s->ops[i];
    s->op_count = n;
}

void bare__soft_rest(BareSoft *s, bool on) {
    if (on == s->rest) return;
    s->rest = on;
    if (on) {   /* the shaders stay */
        int n = 0;
        for (int i = 0; i < s->op_count; i++) {
            BareGpuOp op = s->ops[i];
            if (op.kind == BARE_GPU_SHADER_CREATE) s->ops[n++] = op;
            else if (op.kind == BARE_GPU_SHADER_DESTROY) { int all = s->op_count; s->op_count = n; drop_shader(s, op.as.shader.id); n = s->op_count; s->op_count = all; }
            else op_free(&s->ops[i]);
        }
        s->op_count = n;
        s->op_bytes = 0;
        return;
    }
    for (uint32_t i = 0; i < s->tex_cap; i++) {
        const Tex *t = &s->tex[i];
        if (!t->image) continue;
        BareGpuOp *op = new_op(s);
        if (!op) return;
        op->kind = BARE_GPU_IMAGE_CREATE;
        op->as.image = t->desc;
        if (!t->px || !(op = new_op(s))) continue;
        op->kind = BARE_GPU_IMAGE_UPLOAD;
        op->as.image = t->desc;
        op->as.image.pixels = keep(s, t->px, (size_t)t->w * (size_t)t->h * 4);
    }
    s->op_bytes = 0;    /* the limit is for what comes from now on */
}

void bare__soft_mark_canvases(BareSoft *s) { s->mark = true; }

bool bare__soft_adopt(BareSoft *s, uint32_t id, const BareGpuImage *image, int w, int h, int bpp, void *px) {
    Tex *t = tex_slot(s, id);
    if (!t) { SDL_free(px); return false; }
    tex_free(t);
    t->w = w, t->h = h, t->bpp = bpp, t->px = px;
    t->version = ++s->versions;
    t->uploaded = !image;
    if (!image) return true;
    t->image = true;
    t->desc = *image;
    t->desc.pixels = NULL;
    t->canvas = image->renderable || image->storage || image->format != BARE_RGBA8;
    t->nearest = image->nearest;
    return true;
}

bool bare__soft_adopt_shader(BareSoft *s, uint32_t id, const BareShaderCode *code) {
    BareGpuOp *op = new_op(s);
    if (!op) return false;
    op->kind = BARE_GPU_SHADER_CREATE;
    op->as.shader.id = id;
    op->as.shader.code = code;
    return true;
}

static bool take_ops(BareSoft *s, const BareDrawList *list) {
    if (s->op_count + list->op_count > s->op_cap) {
        int n = (s->op_count + list->op_count) * 2 + 64;
        BareGpuOp *o = SDL_realloc(s->ops, (size_t)n * sizeof *o);
        if (!o) return false;
        s->ops = o;
        s->op_cap = n;
    }
    for (int i = 0; i < list->op_count; i++) {
        BareGpuOp op = list->ops[i];
        if (s->rest && op.kind >= BARE_GPU_PASS && op.kind != BARE_GPU_SHADER_CREATE && op.kind != BARE_GPU_SHADER_DESTROY) continue;
        switch (op.kind) {
        case BARE_GPU_IMAGE_CREATE: {
            Tex *t = tex_slot(s, op.as.image.id);
            if (!t) return false;
            tex_free(t);
            t->w = op.as.image.width, t->h = op.as.image.height, t->bpp = 4;
            t->canvas = op.as.image.renderable || op.as.image.storage || op.as.image.format != BARE_RGBA8;
            t->nearest = op.as.image.nearest;
            t->image = true;
            t->desc = op.as.image;
            t->desc.pixels = NULL;
            t->version = ++s->versions;
            break;
        }
        case BARE_GPU_IMAGE_UPLOAD: {
            size_t n = (size_t)op.as.image.width * (size_t)op.as.image.height * 4;
            if (!s->rest) op.as.image.pixels = keep(s, op.as.image.pixels, n);
            Tex *t = tex_slot(s, op.as.image.id);
            if (!t) return false;
            if (t->canvas || !op.as.image.pixels || t->w != op.as.image.width || t->h != op.as.image.height) break;
            if (!t->px) t->px = SDL_malloc(n);
            if (t->px) memcpy(t->px, op.as.image.pixels, n);
            t->version = ++s->versions;
            break;
        }
        case BARE_GPU_IMAGE_DESTROY: {
            Tex *t = tex_slot(s, op.as.image.id);
            if (t) tex_free(t);
            break;
        }
        case BARE_GPU_PASS: case BARE_GPU_DRAW: {
            BareGpuPass *p = &op.as.pass;
            p->params = keep(s, p->params, (size_t)SDL_max(p->params_size, 0));
            p->vertices = keep(s, p->vertices, (size_t)SDL_max(p->vertex_size, 0) * (size_t)SDL_max(p->vertex_count, 0));
            p->instances = keep(s, p->instances, (size_t)SDL_max(p->instance_size, 0) * (size_t)SDL_max(p->instance_count, 0));
            break;
        }
        case BARE_GPU_BUFFER_CREATE: case BARE_GPU_BUFFER_UPDATE:
            op.as.buffer.data = keep(s, op.as.buffer.data, (size_t)SDL_max(op.as.buffer.size, 0));
            break;
        case BARE_GPU_COMPUTE: op.as.compute.params = keep(s, op.as.compute.params, (size_t)SDL_max(op.as.compute.params_size, 0)); break;
        default: break;
        }
        if (s->rest && op.kind == BARE_GPU_SHADER_DESTROY) drop_shader(s, op.as.shader.id);
        if (s->rest && op.kind != BARE_GPU_SHADER_CREATE) continue;     /* a pass at rest comes only without a GPU: it draws nothing */
        s->ops[s->op_count++] = op;
    }
    return true;
}

static void forget_blurs(BareSoft *s) {
    for (uint32_t i = 0; i < s->blur_cap; i++) SDL_free(s->blurs[i].px);
    if (s->blurs) memset(s->blurs, 0, s->blur_cap * sizeof *s->blurs);
    s->blur_count = 0;
}

static bool take_uploads(BareSoft *s, const BareDrawList *list) {
    for (int i = 0; i < list->upload_count; i++) {
        const BareTextureUpload *u = &list->uploads[i];
        Tex *t = tex_slot(s, u->texture);
        if (!t) return false;
        if (u->destroy) { tex_free(t); forget_blurs(s); continue; }
        int bpp = u->format == BARE_TEX_R8 ? 1 : 4;
        if (!t->px || t->w != u->width || t->h != u->height || t->bpp != bpp) {
            tex_free(t);
            t->px = SDL_calloc((size_t)u->width * (size_t)u->height, (size_t)bpp);
            if (!t->px) return false;
            t->w = u->width, t->h = u->height, t->bpp = bpp;
            forget_blurs(s);        /* the glyphs have new places */
            t->version = ++s->versions;
        }
        if (u->w == t->w && u->h == t->h) t->version = ++s->versions, forget_blurs(s);     /* all of it is new. Else only empty places got glyphs */
        t->uploaded = true;
        if (!u->pixels || u->x < 0 || u->y < 0 || u->x + u->w > t->w || u->y + u->h > t->h) continue;
        for (int y = 0; y < u->h; y++)
            memcpy(t->px + ((size_t)(u->y + y) * (size_t)t->w + (size_t)u->x) * (size_t)bpp,
                   (const uint8_t *)u->pixels + (size_t)y * (size_t)u->stride, (size_t)u->w * (size_t)bpp);
    }
    return true;
}

BareDrawList bare__soft_replay(BareSoft *s) {
    BareDrawList l;
    memset(&l, 0, sizeof l);
    l.ops = s->ops;
    l.op_count = s->op_count;
    SDL_free(s->uploads);
    s->uploads = SDL_calloc(s->tex_cap ? s->tex_cap : 1, sizeof *s->uploads);
    for (uint32_t i = 0; s->uploads && i < s->tex_cap; i++) {
        const Tex *t = &s->tex[i];
        if (!t->uploaded || !t->px) continue;
        s->uploads[l.upload_count++] = (BareTextureUpload){ .texture = i, .width = t->w, .height = t->h,
            .format = t->bpp == 1 ? BARE_TEX_R8 : BARE_TEX_RGBA8, .w = t->w, .h = t->h, .pixels = t->px, .stride = t->w * t->bpp };
    }
    l.uploads = s->uploads;
    return l;
}

/* ---- pixels --------------------------------------------------------------------------------------------- */

typedef struct Col { float r, g, b, a; } Col;   /* premultiplied, 0..1 */

static Col premul(BareColorF c) { return (Col){ c.r * c.a, c.g * c.a, c.b * c.a, c.a }; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static uint32_t pack(Col c) {
    uint32_t r = (uint32_t)(clamp01(c.r) * 255 + 0.5f), g = (uint32_t)(clamp01(c.g) * 255 + 0.5f), b = (uint32_t)(clamp01(c.b) * 255 + 0.5f);
    return 0xFF000000u | r << 16 | g << 8 | b;
}

static void blend1(uint32_t *d, Col c) {
    float k = (1 - c.a) / 255.0f;
    uint32_t v = *d;
    *d = pack((Col){ c.r + (float)(v >> 16 & 255) * k, c.g + (float)(v >> 8 & 255) * k, c.b + (float)(v & 255) * k, 1 });
}

/* n pixels with one colour */
static void fill_span(uint32_t *d, int n, Col c) {
    if (n <= 0 || c.a <= 0) return;
    int i = 0;
    if (c.a >= 0.9999f) {
        uint32_t v = pack(c);
#if SSE
        __m128i q = _mm_set1_epi32((int)v);
        for (; i + 4 <= n; i += 4) _mm_storeu_si128((__m128i *)(d + i), q);
#endif
        for (; i < n; i++) d[i] = v;
        return;
    }
#if SSE
    /* 16-bit fractions: dst * (1 - a) + src, then back to 8 bits with rounding */
    short ia = (short)(int)((1 - c.a) * 65535.0f + 0.5f);
    __m128i k = _mm_set1_epi16(ia);
    __m128i src = _mm_set1_epi64x((long long)((uint64_t)65535 << 48 | (uint64_t)(clamp01(c.r) * 65535.0f + 0.5f) << 32 |
                                              (uint64_t)(clamp01(c.g) * 65535.0f + 0.5f) << 16 | (uint64_t)(clamp01(c.b) * 65535.0f + 0.5f)));
    __m128i half = _mm_set1_epi16(128), opaque = _mm_set1_epi32((int)0xFF000000);
    for (; i + 4 <= n; i += 4) {
        __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
        __m128i lo = _mm_adds_epu16(_mm_mulhi_epu16(_mm_unpacklo_epi8(v, v), k), src);
        __m128i hi = _mm_adds_epu16(_mm_mulhi_epu16(_mm_unpackhi_epi8(v, v), k), src);
        lo = _mm_srli_epi16(_mm_adds_epu16(_mm_sub_epi16(lo, _mm_srli_epi16(lo, 8)), half), 8);
        hi = _mm_srli_epi16(_mm_adds_epu16(_mm_sub_epi16(hi, _mm_srli_epi16(hi, 8)), half), 8);
        _mm_storeu_si128((__m128i *)(d + i), _mm_or_si128(_mm_packus_epi16(lo, hi), opaque));
    }
#endif
    for (; i < n; i++) blend1(d + i, c);
}

#if SSE
typedef __m128 V;
static V vset(float f) { return _mm_set1_ps(f); }
static V vsel(V mask, V a, V b) { return _mm_or_ps(_mm_and_ps(mask, a), _mm_andnot_ps(mask, b)); }
static V vclamp01(V v) { return _mm_min_ps(_mm_max_ps(v, _mm_setzero_ps()), vset(1)); }
static V vabs(V v) { return _mm_andnot_ps(vset(-0.0f), v); }

/* sd_round_box for four pixels of a row. rl, rr: the radius on the left and on the right in this half of the box */
static V vbox(V px, float py, float hw, float hh, float rl, float rr) {
    V r = vsel(_mm_cmpgt_ps(px, _mm_setzero_ps()), vset(rr), vset(rl));
    V qx = _mm_add_ps(_mm_sub_ps(vabs(px), vset(hw)), r), qy = _mm_add_ps(vset(fabsf(py) - hh), r), z = _mm_setzero_ps();
    V ox = _mm_max_ps(qx, z), oy = _mm_max_ps(qy, z);
    V len = _mm_sqrt_ps(_mm_add_ps(_mm_mul_ps(ox, ox), _mm_mul_ps(oy, oy)));
    return _mm_sub_ps(_mm_add_ps(_mm_min_ps(_mm_max_ps(qx, qy), z), len), r);
}

/* 0.5 - 0.5 * erf(x) */
static V vfall(V x) {
    V a = vabs(x), sign = _mm_and_ps(x, vset(-0.0f));
    V t = _mm_add_ps(vset(1), _mm_mul_ps(a, _mm_add_ps(vset(0.278393f), _mm_mul_ps(a, _mm_add_ps(vset(0.230389f), _mm_mul_ps(vset(0.078108f), _mm_mul_ps(a, a)))))));
    t = _mm_mul_ps(t, t);
    V e = _mm_sub_ps(vset(1), _mm_div_ps(vset(1), _mm_mul_ps(t, t)));
    return _mm_sub_ps(vset(0.5f), _mm_mul_ps(vset(0.5f), _mm_or_ps(e, sign)));
}

/* Four premultiplied colours over four pixels */
static void vblend(uint32_t *d, V r, V g, V b, V a) {
    __m128i v = _mm_loadu_si128((const __m128i *)d), low = _mm_set1_epi32(255);
    V k = _mm_sub_ps(vset(1), a), s = vset(255);
    V dr = _mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(v, 16), low)), dg = _mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(v, 8), low)),
      db = _mm_cvtepi32_ps(_mm_and_si128(v, low));
    __m128i ir = _mm_cvtps_epi32(_mm_min_ps(_mm_add_ps(_mm_mul_ps(r, s), _mm_mul_ps(dr, k)), s));
    __m128i ig = _mm_cvtps_epi32(_mm_min_ps(_mm_add_ps(_mm_mul_ps(g, s), _mm_mul_ps(dg, k)), s));
    __m128i ib = _mm_cvtps_epi32(_mm_min_ps(_mm_add_ps(_mm_mul_ps(b, s), _mm_mul_ps(db, k)), s));
    _mm_storeu_si128((__m128i *)d, _mm_or_si128(_mm_or_si128(_mm_set1_epi32((int)0xFF000000), _mm_slli_epi32(ir, 16)), _mm_or_si128(_mm_slli_epi32(ig, 8), ib)));
}
#endif

static float sd_box(float px, float py, float hw, float hh, const float r[4]) {   /* tl, tr, br, bl */
    float rr = px > 0 ? (py > 0 ? r[2] : r[1]) : (py > 0 ? r[3] : r[0]);
    float qx = fabsf(px) - hw + rr, qy = fabsf(py) - hh + rr;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
    return (in < 0 ? in : 0) + sqrtf(ox * ox + oy * oy) - rr;
}

static float fall(float x) {    /* 0.5 - 0.5 * erf(x) */
    float a = fabsf(x), t = 1 + (0.278393f + (0.230389f + 0.078108f * (a * a)) * a) * a;
    t *= t;
    float e = 1 - 1 / (t * t);
    return 0.5f - 0.5f * (x < 0 ? -e : x > 0 ? e : 0);
}

/* ---- boxes ---------------------------------------------------------------------------------------------- */

typedef struct Box {
    float cx, cy, hw, hh, r[4], bw, ir[4];
    Col   fill, border;
    bool  shadow;
    float sx, sy, sk, sa, shw, shh, sr[4];   /* sk: 1 / (sigma * sqrt 2) */
    BareColorF sc;
} Box;

/* The pixels x0..x1 of row y, each with the full formula of the shader. */
static void box_row(uint32_t *row, int x0, int x1, int y, const Box *b) {
    float py = (float)y + 0.5f - b->cy;
    int x = x0;
#if SSE
    bool low = py > 0, slow = py - b->sy > 0;
    float rl = low ? b->r[3] : b->r[0], rr = low ? b->r[2] : b->r[1], il = low ? b->ir[3] : b->ir[0], irr = low ? b->ir[2] : b->ir[1];
    float sl = slow ? b->sr[3] : b->sr[0], sr = slow ? b->sr[2] : b->sr[1];
    V one = vset(1), half = vset(0.5f);
    for (; x + 4 <= x1; x += 4) {
        V px = _mm_sub_ps(_mm_add_ps(vset((float)x + 0.5f), _mm_setr_ps(0, 1, 2, 3)), vset(b->cx));
        V outer = vclamp01(_mm_sub_ps(half, vbox(px, py, b->hw, b->hh, rl, rr)));
        V r = vset(b->fill.r), g = vset(b->fill.g), bl = vset(b->fill.b), a = vset(b->fill.a);
        if (b->bw > 0) {
            V k = vclamp01(_mm_sub_ps(half, vbox(px, py, SDL_max(b->hw - b->bw, 0), SDL_max(b->hh - b->bw, 0), il, irr))), n = _mm_sub_ps(one, k);
            r = _mm_add_ps(_mm_mul_ps(r, k), _mm_mul_ps(vset(b->border.r), n));
            g = _mm_add_ps(_mm_mul_ps(g, k), _mm_mul_ps(vset(b->border.g), n));
            bl = _mm_add_ps(_mm_mul_ps(bl, k), _mm_mul_ps(vset(b->border.b), n));
            a = _mm_add_ps(_mm_mul_ps(a, k), _mm_mul_ps(vset(b->border.a), n));
        }
        r = _mm_mul_ps(r, outer), g = _mm_mul_ps(g, outer), bl = _mm_mul_ps(bl, outer), a = _mm_mul_ps(a, outer);
        if (b->shadow) {
            V sd = vbox(_mm_sub_ps(px, vset(b->sx)), py - b->sy, b->shw, b->shh, sl, sr);
            V sa = _mm_mul_ps(_mm_mul_ps(vset(b->sa), vfall(_mm_mul_ps(sd, vset(b->sk)))), _mm_mul_ps(_mm_sub_ps(one, outer), _mm_sub_ps(one, a)));
            r = _mm_add_ps(r, _mm_mul_ps(vset(b->sc.r), sa));
            g = _mm_add_ps(g, _mm_mul_ps(vset(b->sc.g), sa));
            bl = _mm_add_ps(bl, _mm_mul_ps(vset(b->sc.b), sa));
            a = _mm_add_ps(a, sa);
        }
        if (_mm_movemask_ps(_mm_cmpgt_ps(a, _mm_setzero_ps()))) vblend(row + x, r, g, bl, a);
    }
#endif
    for (; x < x1; x++) {
        float px = (float)x + 0.5f - b->cx, outer = clamp01(0.5f - sd_box(px, py, b->hw, b->hh, b->r));
        Col c = b->fill;
        if (b->bw > 0) {
            float k = clamp01(0.5f - sd_box(px, py, SDL_max(b->hw - b->bw, 0), SDL_max(b->hh - b->bw, 0), b->ir)), n = 1 - k;
            c = (Col){ c.r * k + b->border.r * n, c.g * k + b->border.g * n, c.b * k + b->border.b * n, c.a * k + b->border.a * n };
        }
        c.r *= outer, c.g *= outer, c.b *= outer, c.a *= outer;
        if (b->shadow) {
            float a = b->sa * fall(sd_box(px - b->sx, py - b->sy, b->shw, b->shh, b->sr) * b->sk) * (1 - outer) * (1 - c.a);
            c.r += b->sc.r * a, c.g += b->sc.g * a, c.b += b->sc.b * a, c.a += a;
        }
        if (c.a > 0) blend1(row + x, c);
    }
}

static void draw_rect(BareSoft *s, const BareRectCmd *r, Area c) {
    Box b;
    memset(&b, 0, sizeof b);
    b.hw = r->rect.w * 0.5f, b.hh = r->rect.h * 0.5f;
    b.cx = r->rect.x + b.hw, b.cy = r->rect.y + b.hh;
    b.fill = premul(r->fill), b.border = premul(r->border_color), b.bw = r->border;
    float rmax = 0, margin = 1;
    for (int i = 0; i < 4; i++) {
        b.r[i] = r->radius[i];
        b.ir[i] = SDL_max(r->radius[i] - r->border, 0);
        b.sr[i] = SDL_max(r->radius[i] + r->shadow[3], 0);
        rmax = SDL_max(rmax, r->radius[i]);
    }
    b.shadow = r->shadow_color.a > 0;
    if (b.shadow) {
        float sigma = r->shadow[2] * 0.5f;
        margin = SDL_max(margin, r->shadow[3] + 3 * sigma + SDL_max(fabsf(r->shadow[0]), fabsf(r->shadow[1])) + 1);
        b.sx = r->shadow[0], b.sy = r->shadow[1], b.sa = r->shadow_color.a, b.sc = r->shadow_color;
        b.sk = 1 / (SDL_max(sigma, 0.5f) * 1.41421356f);
        b.shw = SDL_max(b.hw + r->shadow[3], 0), b.shh = SDL_max(b.hh + r->shadow[3], 0);
    }
    if (!b.shadow && b.fill.a <= 0 && (b.bw <= 0 || b.border.a <= 0)) return;
    int x0 = SDL_max(c.x0, (int)floorf(r->rect.x - margin)), x1 = SDL_min(c.x1, (int)ceilf(r->rect.x + r->rect.w + margin));
    int y0 = SDL_max(c.y0, (int)floorf(r->rect.y - margin)), y1 = SDL_min(c.y1, (int)ceilf(r->rect.y + r->rect.h + margin));
    if (x0 >= x1) return;
    /* In a row between the corners all pixels inside of the border have the fill. In a row through the corners, the pixels between them. */
    float edge = b.bw + 1;
    int fy0 = (int)ceilf(r->rect.y + edge), fy1 = (int)floorf(r->rect.y + r->rect.h - edge);
    int cy0 = (int)ceilf(r->rect.y + SDL_max(rmax, edge)), cy1 = (int)floorf(r->rect.y + r->rect.h - SDL_max(rmax, edge));
    for (int y = y0; y < y1; y++) {
        uint32_t *row = s->fb + (size_t)y * (size_t)s->w;
        if (y < fy0 || y >= fy1) { box_row(row, x0, x1, y, &b); continue; }
        float in = y >= cy0 && y < cy1 ? edge : SDL_max(rmax, edge);
        int f0 = (int)ceilf(r->rect.x + in), f1 = (int)floorf(r->rect.x + r->rect.w - in);
        f0 = SDL_clamp(f0, x0, x1), f1 = SDL_clamp(f1, f0, x1);
        box_row(row, x0, f0, y, &b);
        fill_span(row + f0, f1 - f0, b.fill);
        box_row(row, f1, x1, y, &b);
    }
}

/* ---- text ----------------------------------------------------------------------------------------------- */

/* A row of coverage (0..255) with one colour */
static void cover_row(uint32_t *d, const uint8_t *cov, int n, Col c) {
    int x = 0;
#if SSE
    V r = vset(c.r / 255), g = vset(c.g / 255), b = vset(c.b / 255), a = vset(c.a / 255);
    __m128i z = _mm_setzero_si128();
    for (; x + 4 <= n; x += 4) {
        int32_t four;
        memcpy(&four, cov + x, 4);
        if (!four) continue;
        V k = _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128(four), z), z));
        vblend(d + x, _mm_mul_ps(r, k), _mm_mul_ps(g, k), _mm_mul_ps(b, k), _mm_mul_ps(a, k));
    }
#endif
    for (; x < n; x++) {
        if (!cov[x]) continue;
        float k = (float)cov[x] / 255;
        blend1(d + x, (Col){ c.r * k, c.g * k, c.b * k, c.a * k });
    }
}

static float texel(const Tex *t, int x, int y, int x0, int y0, int x1, int y1) {
    return x < x0 || y < y0 || x >= x1 || y >= y1 ? 0.0f : (float)t->px[(size_t)y * (size_t)t->w + (size_t)x];
}

/* The coverage of a glyph, blurred as the shader does it: 7 x 7 samples of a Gaussian, which are 7 across and then 7 down. */
static bool make_blur(const Tex *t, int gx, int gy, int gw, int gh, float blur, Blur *out) {
    int m = (int)ceilf(1.5f * blur + 2), w = gw + 2 * m, h = gh + 2 * m;
    float *mid = SDL_calloc((size_t)w * (size_t)gh, sizeof *mid);
    uint8_t *px = SDL_calloc((size_t)w, (size_t)h);
    if (!mid || !px) { SDL_free(mid); SDL_free(px); return false; }
    float sigma = blur * 0.5f, weight[7], off[7], sum = 0;
    for (int i = 0; i < 7; i++) {
        off[i] = (float)(i - 3) * sigma * 0.75f;
        weight[i] = expf(-off[i] * off[i] / (2 * sigma * sigma));
        sum += weight[i];
    }
    for (int y = 0; y < gh; y++)
        for (int x = 0; x < w; x++) {
            float v = 0;
            for (int i = 0; i < 7; i++) {
                float q = (float)(x - m) + 0.5f + off[i];
                if (q < 0 || q > (float)gw) continue;
                float f = floorf(q - 0.5f), k = q - 0.5f - f;
                v += weight[i] * (texel(t, gx + (int)f, gy + y, gx, gy, gx + gw, gy + gh) * (1 - k) +
                                  texel(t, gx + (int)f + 1, gy + y, gx, gy, gx + gw, gy + gh) * k);
            }
            mid[(size_t)y * (size_t)w + (size_t)x] = v / sum;
        }
    for (int y = 0; y < h; y++)
        for (int i = 0; i < 7; i++) {
            float q = (float)(y - m) + 0.5f + off[i];
            if (q < 0 || q > (float)gh) weight[i] = -fabsf(weight[i]);   /* this sample is outside of the glyph */
            else weight[i] = fabsf(weight[i]);
            if (i < 6) continue;
            for (int x = 0; x < w; x++) {
                float v = 0;
                for (int j = 0; j < 7; j++) {
                    if (weight[j] < 0) continue;
                    float p = (float)(y - m) + off[j], f = floorf(p), k = p - f;
                    int r = (int)f;
                    if (r >= 0 && r < gh) v += weight[j] * mid[(size_t)r * (size_t)w + (size_t)x] * (1 - k);
                    if (r + 1 >= 0 && r + 1 < gh) v += weight[j] * mid[(size_t)(r + 1) * (size_t)w + (size_t)x] * k;
                }
                px[(size_t)y * (size_t)w + (size_t)x] = (uint8_t)SDL_clamp(v / sum + 0.5f, 0.0f, 255.0f);
            }
        }
    SDL_free(mid);
    out->w = w, out->h = h, out->m = m, out->px = px;
    return true;
}

static uint64_t blur_key(uint32_t atlas, int x, int y, float blur) {
    uint64_t k = ((uint64_t)atlas << 48) ^ ((uint64_t)(uint32_t)x << 32) ^ ((uint64_t)(uint32_t)y << 16) ^ (uint64_t)(uint32_t)(blur * 16);
    k = (k ^ (k >> 31)) * 0x9E3779B97F4A7C15ull;
    return k ? k : 1;
}

static Blur *blur_slot(BareSoft *s, uint64_t key) {
    if (!s->blur_cap) return NULL;
    uint32_t i = (uint32_t)(key >> 20) & (s->blur_cap - 1);
    while (s->blurs[i].key && s->blurs[i].key != key) i = (i + 1) & (s->blur_cap - 1);
    return &s->blurs[i];
}

/* Before the threads start: the shadows of all glyphs of the frame, so the threads only read. */
static void find_blurs(BareSoft *s, const BareDrawList *list) {
    for (int i = 0; i < list->cmd_count; i++) {
        if (list->cmds[i].kind != BARE_CMD_TEXT || !(list->cmds[i].as.text.blur > 0)) continue;
        const BareTextCmd *t = &list->cmds[i].as.text;
        if (t->atlas >= s->tex_cap || !s->tex[t->atlas].px || s->tex[t->atlas].bpp != 1) continue;
        const Tex *a = &s->tex[t->atlas];
        for (int g = 0; g < t->count; g++) {
            const BareGlyph *gl = &t->glyphs[g];
            if ((s->blur_count + 1) * 2 > s->blur_cap) {
                Blur *old = s->blurs;
                uint32_t cap = s->blur_cap, n = cap ? cap * 2 : 512;
                Blur *v = SDL_calloc(n, sizeof *v);
                if (!v) return;
                s->blurs = v;
                s->blur_cap = n;
                for (uint32_t k = 0; k < cap; k++) if (old[k].key) *blur_slot(s, old[k].key) = old[k];
                SDL_free(old);
            }
            int x = (int)(gl->uv.x * (float)a->w + 0.5f), y = (int)(gl->uv.y * (float)a->h + 0.5f);
            uint64_t key = blur_key(t->atlas, x, y, t->blur);
            Blur *b = blur_slot(s, key);
            if (b->key) continue;
            int w = (int)(gl->uv.w * (float)a->w + 0.5f), h = (int)(gl->uv.h * (float)a->h + 0.5f);
            if (w <= 0 || h <= 0 || x + w > a->w || y + h > a->h || !make_blur(a, x, y, w, h, t->blur, b)) continue;
            b->key = key;
            s->blur_count++;
        }
    }
}

static float bilinear1(const Tex *t, float u, float v) {
    float x = u * (float)t->w - 0.5f, y = v * (float)t->h - 0.5f, fx = floorf(x), fy = floorf(y), kx = x - fx, ky = y - fy;
    int x0 = SDL_clamp((int)fx, 0, t->w - 1), x1 = SDL_clamp((int)fx + 1, 0, t->w - 1), y0 = SDL_clamp((int)fy, 0, t->h - 1), y1 = SDL_clamp((int)fy + 1, 0, t->h - 1);
    const uint8_t *a = t->px + (size_t)y0 * (size_t)t->w, *b = t->px + (size_t)y1 * (size_t)t->w;
    return ((float)a[x0] * (1 - kx) + (float)a[x1] * kx) * (1 - ky) + ((float)b[x0] * (1 - kx) + (float)b[x1] * kx) * ky;
}

static void draw_text(BareSoft *s, const BareTextCmd *t, Area c) {
    if (t->atlas >= s->tex_cap || !s->tex[t->atlas].px || s->tex[t->atlas].bpp != 1) return;
    const Tex *a = &s->tex[t->atlas];
    Col col = premul(t->color);
    if (col.a <= 0) return;
    for (int g = 0; g < t->count; g++) {
        const BareGlyph *gl = &t->glyphs[g];
        if (gl->dst.y > (float)c.y1 + 64 || gl->dst.y + gl->dst.h < (float)c.y0 - 64) continue;
        int x = (int)floorf(gl->dst.x + 0.5f), y = (int)floorf(gl->dst.y + 0.5f), w = (int)(gl->dst.w + 0.5f), h = (int)(gl->dst.h + 0.5f);
        int u = (int)(gl->uv.x * (float)a->w + 0.5f), v = (int)(gl->uv.y * (float)a->h + 0.5f), stride = a->w;
        const uint8_t *src;
        if (t->blur > 0) {
            const Blur *b = blur_slot(s, blur_key(t->atlas, u, v, t->blur));
            if (!b || !b->key) continue;
            x -= b->m, y -= b->m, w = stride = b->w, h = b->h;
            src = b->px;
        } else {
            int uw = (int)(gl->uv.w * (float)a->w + 0.5f), uh = (int)(gl->uv.h * (float)a->h + 0.5f);
            if (uw != w || uh != h || fabsf(gl->dst.x - (float)x) > 0.01f || fabsf(gl->dst.y - (float)y) > 0.01f) {   /* a scaled or moving glyph */
                int x0 = SDL_max(c.x0, (int)floorf(gl->dst.x)), x1 = SDL_min(c.x1, (int)ceilf(gl->dst.x + gl->dst.w));
                int y0 = SDL_max(c.y0, (int)floorf(gl->dst.y)), y1 = SDL_min(c.y1, (int)ceilf(gl->dst.y + gl->dst.h));
                for (int yy = y0; yy < y1; yy++)
                    for (int xx = x0; xx < x1; xx++) {
                        float px = (float)xx + 0.5f - gl->dst.x, py = (float)yy + 0.5f - gl->dst.y;
                        if (px < 0 || py < 0 || px >= gl->dst.w || py >= gl->dst.h) continue;
                        float k = bilinear1(a, gl->uv.x + gl->uv.w * px / gl->dst.w, gl->uv.y + gl->uv.h * py / gl->dst.h) / 255;
                        if (k > 0) blend1(s->fb + (size_t)yy * (size_t)s->w + (size_t)xx, (Col){ col.r * k, col.g * k, col.b * k, col.a * k });
                    }
                continue;
            }
            if (u + w > a->w || v + h > a->h) continue;
            src = a->px + (size_t)v * (size_t)a->w + (size_t)u;
        }
        int x0 = SDL_max(x, c.x0), x1 = SDL_min(x + w, c.x1), y0 = SDL_max(y, c.y0), y1 = SDL_min(y + h, c.y1);
        for (int yy = y0; yy < y1; yy++)
            if (x0 < x1) cover_row(s->fb + (size_t)yy * (size_t)s->w + (size_t)x0, src + (size_t)(yy - y) * (size_t)stride + (size_t)(x0 - x), x1 - x0, col);
    }
}

/* ---- images --------------------------------------------------------------------------------------------- */

static Col rgba_at(const Tex *t, int x, int y) {
    const uint8_t *p = t->px + ((size_t)SDL_clamp(y, 0, t->h - 1) * (size_t)t->w + (size_t)SDL_clamp(x, 0, t->w - 1)) * 4;
    return (Col){ p[0], p[1], p[2], p[3] };
}

static void draw_image(BareSoft *s, const BareImageCmd *im, Area c) {
    if (im->texture >= s->tex_cap || im->tint.a <= 0) return;
    const Tex *t = &s->tex[im->texture];
    bool mark = s->mark && t->canvas && !t->px;
    if (!mark && (!t->px || t->bpp != 4)) return;
    float hw = im->rect.w * 0.5f, hh = im->rect.h * 0.5f, cx = im->rect.x + hw, cy = im->rect.y + hh;
    int x0 = SDL_max(c.x0, (int)floorf(im->rect.x - 1)), x1 = SDL_min(c.x1, (int)ceilf(im->rect.x + im->rect.w + 1));
    int y0 = SDL_max(c.y0, (int)floorf(im->rect.y - 1)), y1 = SDL_min(c.y1, (int)ceilf(im->rect.y + im->rect.h + 1));
    float ku = im->uv.w * (float)t->w / SDL_max(im->rect.w, 1), kv = im->uv.h * (float)t->h / SDL_max(im->rect.h, 1);
    /* Pixel for pixel, as most pictures that an app draws itself: the same result as below, without sampling. */
    int left = (int)im->rect.x, top = (int)im->rect.y;
    float su = im->uv.x * (float)t->w, sv = im->uv.y * (float)t->h;
    int us = (int)(su + 0.5f), vs = (int)(sv + 0.5f), iw = (int)im->rect.w, ih = (int)im->rect.h;
    bool square = im->radius[0] <= 0 && im->radius[1] <= 0 && im->radius[2] <= 0 && im->radius[3] <= 0;
    if (!mark && square && (float)left == im->rect.x && (float)top == im->rect.y && (float)iw == im->rect.w && (float)ih == im->rect.h &&
        fabsf(ku - 1) < 1e-5f && fabsf(kv - 1) < 1e-5f && fabsf(su - (float)us) < 1e-3f && fabsf(sv - (float)vs) < 1e-3f &&
        us >= 0 && vs >= 0 && us + iw <= t->w && vs + ih <= t->h && im->tint.r == 1 && im->tint.g == 1 && im->tint.b == 1 && im->tint.a == 1) {
        x0 = SDL_max(c.x0, left), x1 = SDL_min(c.x1, left + iw);
        y0 = SDL_max(c.y0, top), y1 = SDL_min(c.y1, top + ih);
        for (int y = y0; y < y1; y++) {
            const uint8_t *p = t->px + ((size_t)(vs + y - top) * (size_t)t->w + (size_t)(us + x0 - left)) * 4;
            uint32_t *row = s->fb + (size_t)y * (size_t)s->w;
            for (int x = x0; x < x1; x++, p += 4) {
                if (p[3] == 255) row[x] = 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
                else if (p[3]) {
                    float al = (float)p[3] / 255, m = al / 255;
                    blend1(row + x, (Col){ (float)p[0] * m, (float)p[1] * m, (float)p[2] * m, al });
                }
            }
        }
        return;
    }
    for (int y = y0; y < y1; y++) {
        float v = im->uv.y * (float)t->h + ((float)y + 0.5f - im->rect.y) * kv - 0.5f, fv = floorf(v), b = v - fv;
        uint32_t *row = s->fb + (size_t)y * (size_t)s->w;
        for (int x = x0; x < x1; x++) {
            float k = clamp01(0.5f - sd_box((float)x + 0.5f - cx, (float)y + 0.5f - cy, hw, hh, im->radius));
            if (k <= 0) continue;
            float u = im->uv.x * (float)t->w + ((float)x + 0.5f - im->rect.x) * ku - 0.5f, fu = floorf(u), a = u - fu;
            Col p;
            if (mark) {
                bool odd = (((int)((float)x - im->rect.x) >> 3) + ((int)((float)y - im->rect.y) >> 3)) & 1;
                p = odd ? (Col){ 150, 150, 150, 255 } : (Col){ 100, 100, 100, 255 };
            } else if (t->nearest) {
                p = rgba_at(t, (int)floorf(u + 0.5f), (int)floorf(v + 0.5f));
            } else {
                Col q0 = rgba_at(t, (int)fu, (int)fv), q1 = rgba_at(t, (int)fu + 1, (int)fv), q2 = rgba_at(t, (int)fu, (int)fv + 1), q3 = rgba_at(t, (int)fu + 1, (int)fv + 1);
                float w0 = (1 - a) * (1 - b), w1 = a * (1 - b), w2 = (1 - a) * b, w3 = a * b;
                p = (Col){ q0.r * w0 + q1.r * w1 + q2.r * w2 + q3.r * w3, q0.g * w0 + q1.g * w1 + q2.g * w2 + q3.g * w3,
                           q0.b * w0 + q1.b * w1 + q2.b * w2 + q3.b * w3, q0.a * w0 + q1.a * w1 + q2.a * w2 + q3.a * w3 };
            }
            float al = p.a / 255 * im->tint.a * k, m = al / 255;
            if (al > 0) blend1(row + x, (Col){ p.r * im->tint.r * m, p.g * im->tint.g * m, p.b * im->tint.b * m, al });
        }
    }
}

/* ---- glass ---------------------------------------------------------------------------------------------- */

#define GRID 4      /* the flat part of frosted glass changes slowly: its background is sampled each 4 pixels */

typedef struct Rgb { float r, g, b; } Rgb;

static void run(BareSoft *s, void (*job)(BareSoft *, int, int), int y0, int y1, int chunk);

static void copy_level(BareSoft *s, int y0, int y1) {
    for (int y = y0; y < y1; y++) {
        size_t at = (size_t)y * (size_t)s->w + (size_t)s->part.x0;
        memcpy(s->level[0].px + at, s->fb + at, (size_t)(s->part.x1 - s->part.x0) * 4);
    }
}

/* Each pixel is the average of four of the level before. */
static void make_level(BareSoft *s, int y0, int y1) {
    const Level *f = &s->level[s->making - 1];
    Level *t = &s->level[s->making];
    const uint32_t *from = s->making == 1 && s->flat ? s->fb : f->px;
    for (int y = y0; y < y1; y++) {
        const uint32_t *p = from + (size_t)SDL_min(2 * y, f->h - 1) * (size_t)f->w, *q = from + (size_t)SDL_min(2 * y + 1, f->h - 1) * (size_t)f->w;
        uint32_t *d = t->px + (size_t)y * (size_t)t->w;
        int x = s->part.x0;
#if SSE
        const __m128i z = _mm_setzero_si128(), two = _mm_set1_epi16(2);
        for (; x + 2 <= s->part.x1 && 2 * x + 4 <= f->w; x += 2) {
            __m128i a = _mm_loadu_si128((const __m128i *)(p + 2 * x)), b = _mm_loadu_si128((const __m128i *)(q + 2 * x));
            __m128i lo = _mm_add_epi16(_mm_unpacklo_epi8(a, z), _mm_unpacklo_epi8(b, z)), hi = _mm_add_epi16(_mm_unpackhi_epi8(a, z), _mm_unpackhi_epi8(b, z));
            __m128i sum = _mm_add_epi16(_mm_unpacklo_epi64(lo, hi), _mm_unpackhi_epi64(lo, hi));
            _mm_storel_epi64((__m128i *)(d + x), _mm_packus_epi16(_mm_srli_epi16(_mm_add_epi16(sum, two), 2), z));
        }
#endif
        for (; x < s->part.x1; x++) {
            int m = SDL_min(2 * x + 1, f->w - 1), k = SDL_min(2 * x, f->w - 1);
            uint32_t rb = (p[k] & 0xFF00FF) + (p[m] & 0xFF00FF) + (q[k] & 0xFF00FF) + (q[m] & 0xFF00FF) + 0x20002;
            uint32_t g = (p[k] >> 8 & 0xFF) + (p[m] >> 8 & 0xFF) + (q[k] >> 8 & 0xFF) + (q[m] >> 8 & 0xFF) + 2;
            d[x] = 0xFF000000u | (rb >> 2 & 0xFF00FF) | (g >> 2) << 8;
        }
    }
}

/* The scene around the glass, and smaller copies of it. */
static bool glass_levels(BareSoft *s, Area a, float blur, float reach) {
    int w = s->w, h = s->h, n = blur < 0.5f ? 1 : SDL_min(LEVELS, (int)ceilf(log2f(SDL_max(blur, 1))) + 1);
    float pad = reach + blur * 1.1f + (float)(2 << n);
    a.x0 = SDL_max((int)((float)a.x0 - pad), 0), a.y0 = SDL_max((int)((float)a.y0 - pad), 0);
    a.x1 = SDL_min((int)((float)a.x1 + pad), w), a.y1 = SDL_min((int)((float)a.y1 + pad), h);
    s->flat = blur >= 4.6f;         /* behind_at reads from level log2(blur) - 1.2 */
    for (int i = 0; i < LEVELS; i++) {
        Level *l = &s->level[i];
        int lw = SDL_max(w >> i, 1), lh = SDL_max(h >> i, 1);
        if (i == 0 && s->flat && (l->w != lw || l->h != lh)) { SDL_free(l->px); l->px = NULL; }
        if (l->w == lw && l->h == lh && (l->px || (i == 0 && s->flat))) continue;
        l->w = lw, l->h = lh;
        if (i == 0 && s->flat) continue;
        SDL_free(l->px);
        l->px = SDL_calloc((size_t)lw * (size_t)lh, 4);
        if (!l->px) { l->w = 0; return false; }
    }
    s->part = a;
    if (a.x1 <= a.x0) return true;
    if (!s->flat) run(s, copy_level, a.y0, a.y1, 64);
    for (int i = 1; i < n; i++) {
        const Level *t = &s->level[i];
        a.x0 >>= 1, a.y0 >>= 1, a.x1 = SDL_min((a.x1 + 1) >> 1, t->w), a.y1 = SDL_min((a.y1 + 1) >> 1, t->h);
        s->part = a;
        s->making = i;
        run(s, make_level, a.y0, a.y1, i < 3 ? 32 : 1 << 20);
    }
    return true;
}

static Rgb level_at(const Level *l, float u, float v) {     /* u, v: 0..1 */
    float x = SDL_clamp(u * (float)l->w - 0.5f, 0.0f, (float)(l->w - 1)), y = SDL_clamp(v * (float)l->h - 0.5f, 0.0f, (float)(l->h - 1));
    int x0 = (int)x, y0 = (int)y, x1 = SDL_min(x0 + 1, l->w - 1), y1 = SDL_min(y0 + 1, l->h - 1);
    float kx = x - (float)x0, ky = y - (float)y0;
    uint32_t a = l->px[(size_t)y0 * (size_t)l->w + (size_t)x0], b = l->px[(size_t)y0 * (size_t)l->w + (size_t)x1],
             c = l->px[(size_t)y1 * (size_t)l->w + (size_t)x0], d = l->px[(size_t)y1 * (size_t)l->w + (size_t)x1];
#if SSE
    __m128i z = _mm_setzero_si128();
#define UP(v) _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)(v)), z), z))
    V t = _mm_add_ps(_mm_mul_ps(UP(a), vset((1 - kx) * (1 - ky))), _mm_mul_ps(UP(b), vset(kx * (1 - ky))));
    t = _mm_add_ps(t, _mm_add_ps(_mm_mul_ps(UP(c), vset((1 - kx) * ky)), _mm_mul_ps(UP(d), vset(kx * ky))));
#undef UP
    float o[4];
    _mm_storeu_ps(o, _mm_mul_ps(t, vset(1 / 255.0f)));
    return (Rgb){ o[2], o[1], o[0] };
#else
    float wa = (1 - kx) * (1 - ky) / 255, wb = kx * (1 - ky) / 255, wc = (1 - kx) * ky / 255, wd = kx * ky / 255;
#define PART(sh) ((float)(a >> sh & 255) * wa + (float)(b >> sh & 255) * wb + (float)(c >> sh & 255) * wc + (float)(d >> sh & 255) * wd)
    return (Rgb){ PART(16), PART(8), PART(0) };
#undef PART
#endif
}

static Rgb lod_at(const BareSoft *s, float x, float y, float lod) {
    float u = x / (float)s->w, v = y / (float)s->h;
    int i = SDL_min((int)lod, LEVELS - 1);
    float k = lod - (float)i;
    Rgb a = level_at(&s->level[i], u, v);
    if (k <= 0.01f || i + 1 >= LEVELS) return a;
    Rgb b = level_at(&s->level[i + 1], u, v);
    return (Rgb){ a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k };
}

static float disc[12][2];     /* the golden-angle disc of the shader: cos and sin (bare__soft_new) */

static Rgb behind_at(const BareSoft *s, float x, float y, float blur, int taps) {
    if (blur < 0.5f) return level_at(&s->level[0], x / (float)s->w, y / (float)s->h);
    float lod = SDL_max(log2f(blur) - (taps > 6 ? 1.2f : 0.6f), 0);
    Rgb sum = { 0, 0, 0 };
    for (int i = 0; i < taps; i++) {
        float r = sqrtf(((float)i + 0.5f) / (float)taps) * blur;
        Rgb c = lod_at(s, x + r * disc[i][0], y + r * disc[i][1], lod);
        sum.r += c.r, sum.g += c.g, sum.b += c.b;
    }
    float k = 1 / (float)taps;
    return (Rgb){ sum.r * k, sum.g * k, sum.b * k };
}

static float field(const BareGlassCmd *g, float x, float y, float grow) {
    float d = 1e6f;
    for (int i = 0; i < SDL_min(g->count, BARE_GLASS_MAX_SHAPES); i++) {
        BareRect r = g->shapes[i].rect;
        float hw = r.w * 0.5f, hh = r.h * 0.5f, rad = SDL_max(SDL_min(g->shapes[i].radius, SDL_min(hw, hh)) + grow, 0);
        float all[4] = { rad, rad, rad, rad };
        float e = sd_box(x - r.x - hw, y - r.y - hh, SDL_max(hw + grow, 0), SDL_max(hh + grow, 0), all);
        if (g->merge > 0) {
            float h = SDL_max(g->merge - fabsf(d - e), 0) / g->merge;
            d = SDL_min(d, e) - h * h * g->merge * 0.25f;
        } else d = SDL_min(d, e);
    }
    return d;
}

static float smooth(float a, float b, float x) { float t = clamp01((x - a) / (b - a)); return t * t * (3 - 2 * t); }
static float mixf(float a, float b, float k) { return a + (b - a) * k; }
static Rgb mix3(Rgb a, Rgb b, float k) { return (Rgb){ mixf(a.r, b.r, k), mixf(a.g, b.g, k), mixf(a.b, b.b, k) }; }

static float lens(float t) {
    float x = 1 - t, x4 = x * x * x * x, h = sqrtf(sqrtf(SDL_max(1 - x4, 0)));
    float slope = x * x * x / SDL_max(h * h * h, 0.02f), s1 = slope / sqrtf(1 + slope * slope), s2 = s1 / 1.5f;
    return tanf(asinf(SDL_min(s1, 0.9999f)) - asinf(s2)) * (h * 0.75f + 0.25f);
}

static Rgb filled(const BareGlassCmd *g, Rgb col, float x, float y, float inside) {
    BareRect s = g->shapes[0].rect;
    float u = clamp01((x - s.x) / s.w), pi = 3.14159265f;
    float wall = y <= s.y + s.h - 12 ? SDL_min(5.0f, s.h * 0.06f) * expf(-SDL_max(inside, 0) / 5) : 0;
    float level = s.y + s.h * (1 - g->level);
    if (y < level - 40 - fabsf(g->slosh) - fabsf(g->ripple)) return col;   /* above the surface nothing changes */
    float wave = g->slosh * cosf(pi * u) + g->ripple * cosf(2 * pi * u);
    float near_ = level - wave - wall, far_ = level + wave * 0.6f - wall * 0.6f - SDL_min(SDL_min(s.w * 0.03f, 8.0f), s.h * 0.08f) * sinf(pi * u);
    float top = SDL_min(near_, far_), under = smooth(-0.8f, 0.8f, y - near_), sheet = smooth(-0.8f, 0.8f, y - top) * (1 - under);
    float down = SDL_max(y - near_, 0), la = g->liquid.a, a = la * (0.34f + 0.66f * expf(-down / 110)), glow = la * 0.22f * expf(-down / 16);
    Rgb liq = { g->liquid.r, g->liquid.g, g->liquid.b }, lit = mix3(liq, (Rgb){ 1, 1, 1 }, 0.35f), body = mix3(col, liq, a);
    body.r += liq.r * glow, body.g += liq.g * glow, body.b += liq.b * glow;
    col = mix3(mix3(col, body, under), lit, sheet * la * 0.9f);
    float f = (y - near_) / 0.9f, b = (y - far_) / 0.8f;
    if (fabsf(f) > 4 && fabsf(b) > 4) return col;
    return mix3(col, lit, clamp01((expf(-f * f) * 0.75f + expf(-b * b) * 0.28f) * SDL_min(g->shine, 1.0f)));
}

static void glass_grid(BareSoft *s, int y0, int y1) {       /* y: rows of the grid */
    for (int y = y0; y < SDL_min(y1, s->grid_h); y++)
        for (int x = 0; x < s->grid_w; x++) {
            Rgb c = behind_at(s, (float)(s->glass_area.x0 + x * GRID), (float)(s->glass_area.y0 + y * GRID), s->glass->blur, 12);
            memcpy(s->grid + ((size_t)y * (size_t)s->grid_w + (size_t)x) * 3, &c, sizeof c);
        }
}

static void glass_band(BareSoft *s, int y0, int y1) {
    const BareGlassCmd *g = s->glass;
    Area a = s->glass_area;
    y0 = SDL_max(y0, a.y0), y1 = SDL_min(y1, a.y1);
    int n = SDL_min(g->count, BARE_GLASS_MAX_SHAPES);
    float depth = SDL_max(g->depth, 1), zoom = SDL_max(g->zoom > 0 ? g->zoom : 1, 0.01f), spread = 0.09f * g->dispersion;
    float ca = cosf(g->light), sa = sinf(g->light), ln = sqrtf(0.55f * 0.55f + 0.85f * 0.85f), lx0 = -0.55f / ln, ly0 = -0.85f / ln;
    float lx = lx0 * ca - ly0 * sa, ly = lx0 * sa + ly0 * ca, sat = 1.12f + 0.25f * smooth(4, 24, g->blur);
    float sigma = SDL_max(g->shadow[2] * 0.5f, 0.5f);
    bool grid = s->grid_w > 0;
    for (int yi = y0; yi < y1; yi++) {
        uint32_t *row = s->fb + (size_t)yi * (size_t)s->w;
        float y = (float)yi + 0.5f;
        for (int xi = a.x0; xi < a.x1; xi++) {
            float x = (float)xi + 0.5f, d = field(g, x, y, 0), cover = clamp01(0.5f - d);
            Col sh = { 0, 0, 0, 0 };
            if (g->shadow_color.a > 0 && cover < 1) {
                float k = g->shadow_color.a * fall(field(g, x - g->shadow[0], y - g->shadow[1], g->shadow[3]) / (sigma * 1.41421356f));
                sh = (Col){ g->shadow_color.r * k, g->shadow_color.g * k, g->shadow_color.b * k, k };
            } else if (g->shadow_color.a > 0 && (g->amount < 1 || g->fade > 0)) {   /* it shows through glass that fades */
                float k = g->shadow_color.a;
                sh = (Col){ g->shadow_color.r * k, g->shadow_color.g * k, g->shadow_color.b * k, k };
            }
            if (cover <= 0) {
                if (sh.a > 0.001f) blend1(row + xi, (Col){ sh.r * g->opacity, sh.g * g->opacity, sh.b * g->opacity, sh.a * g->opacity });
                continue;
            }
            float t = clamp01(-d / depth), nx = 0, ny = 0;
            bool rim = t < 1 || d > -2;
            if (rim) {
                float gx = field(g, x + 0.75f, y, 0) - field(g, x - 0.75f, y, 0), gy = field(g, x, y + 0.75f, 0) - field(g, x, y - 0.75f, 0), l = gx * gx + gy * gy;
                if (l > 1e-8f) l = 1 / sqrtf(l), nx = gx * l, ny = gy * l;
            }
            float bend = t < 1 ? g->refraction * depth * lens(t) : 0, qx = x, qy = y;
            if (zoom != 1) {
                float best = 1e6f, cx = x, cy = y;
                for (int i = 0; i < n; i++) {
                    BareRect r = g->shapes[i].rect;
                    BareGlassCmd one = *g;
                    one.shapes = &g->shapes[i], one.count = 1, one.merge = 0;
                    float e = field(&one, x, y, 0);
                    if (e < best) best = e, cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
                }
                qx = cx + (x - cx) / zoom, qy = cy + (y - cy) / zoom;
            }
            Rgb col;
            if (bend * spread > 0.35f) {
                col.r = behind_at(s, qx - nx * bend * (1 + spread), qy - ny * bend * (1 + spread), g->blur, 6).r;
                col.g = behind_at(s, qx - nx * bend, qy - ny * bend, g->blur, 6).g;
                col.b = behind_at(s, qx - nx * bend * (1 - spread), qy - ny * bend * (1 - spread), g->blur, 6).b;
            } else if (grid && zoom == 1 && bend < 0.05f) {
                float u = (x - (float)a.x0) / GRID, v = (y - (float)a.y0) / GRID;
                int ui = (int)u, vi = (int)v;
                float ku = u - (float)ui, kv = v - (float)vi;
                const float *p = s->grid + ((size_t)vi * (size_t)s->grid_w + (size_t)ui) * 3, *q = p + (size_t)s->grid_w * 3;
                float w0 = (1 - ku) * (1 - kv), w1 = ku * (1 - kv), w2 = (1 - ku) * kv, w3 = ku * kv;
                col = (Rgb){ p[0] * w0 + p[3] * w1 + q[0] * w2 + q[3] * w3, p[1] * w0 + p[4] * w1 + q[1] * w2 + q[4] * w3, p[2] * w0 + p[5] * w1 + q[2] * w2 + q[5] * w3 };
            } else col = behind_at(s, qx - nx * bend, qy - ny * bend, g->blur, 12);

            float luma = col.r * 0.2126f + col.g * 0.7152f + col.b * 0.0722f;
            col = mix3((Rgb){ luma, luma, luma }, col, sat);
            col = (Rgb){ SDL_max(col.r, 0), SDL_max(col.g, 0), SDL_max(col.b, 0) };
            Rgb behind = col;
            col = mix3(col, (Rgb){ g->tint.r, g->tint.g, g->tint.b }, g->tint.a);
            if (g->level > 0) col = filled(g, col, x, y, -d);
            if (rim) {
                float along = nx * lx + ny * ly, facing = along > 0 ? along * along : 0, away = along < 0 ? -along * along * along : 0;
                float spec = smooth(1.7f, 0.3f, -d) * (0.07f + 0.42f * facing + 0.24f * away) +
                             expf(d / SDL_max(depth * 0.22f, 1)) * (0.045f * facing + 0.03f * away);
                Rgb glow = mix3((Rgb){ 1, 1, 1 }, (Rgb){ clamp01(behind.r * 1.6f + 0.25f), clamp01(behind.g * 1.6f + 0.25f), clamp01(behind.b * 1.6f + 0.25f) }, 0.3f);
                col = mix3(col, glow, clamp01(g->shine * spec));
                float e = 1 - t, dark = 1 - 0.07f * SDL_min(g->refraction, 1.5f) * e * e * e * e * (1 - facing);
                col.r *= dark, col.g *= dark, col.b *= dark;
            }
            float f = x * 0.06711056f + y * 0.00583715f;
            f = 52.9829189f * (f - floorf(f));
            f = (f - floorf(f) - 0.5f) / 255;
            float amount = g->amount;
            if (g->fade > 0) {
                float k = clamp01((g->shapes[0].rect.y + g->shapes[0].rect.h - y) / g->fade);
                amount *= k * k * (3 - 2 * k);
            }
            float ga = cover * amount, m = 1 - ga, o = g->opacity;
            blend1(row + xi, (Col){ (clamp01(col.r + f) * ga + sh.r * m) * o, (clamp01(col.g + f) * ga + sh.g * m) * o,
                                    (clamp01(col.b + f) * ga + sh.b * m) * o, (ga + sh.a * m) * o });
        }
    }
}

/* ---- threads -------------------------------------------------------------------------------------------- */

static void take_rows(BareSoft *s) {
    for (;;) {
        int y = SDL_AddAtomicInt(&s->next, s->chunk);
        if (y >= s->end) return;
        s->job(s, y, SDL_min(y + s->chunk, s->end));
    }
}

typedef struct Start { BareSoft *s; int i; } Start;

static int SDLCALL worker(void *arg) {
    Start a = *(Start *)arg;
    SDL_free(arg);
    for (;;) {
        SDL_WaitSemaphore(a.s->go[a.i]);
        if (a.s->quit) return 0;
        take_rows(a.s);
        SDL_SignalSemaphore(a.s->done);
    }
}

static void run(BareSoft *s, void (*job)(BareSoft *, int, int), int y0, int y1, int chunk) {
    s->job = job;
    s->end = y1;
    s->chunk = chunk;
    SDL_SetAtomicInt(&s->next, y0);
    int help = SDL_min(s->threads, (y1 - y0 + chunk - 1) / chunk);     /* not more threads than parts */
    for (int i = 1; i < help; i++) SDL_SignalSemaphore(s->go[i]);
    take_rows(s);
    for (int i = 1; i < help; i++) SDL_WaitSemaphore(s->done);
}

static Area meet(Area a, Area b) {
    Area r = { SDL_max(a.x0, b.x0), SDL_max(a.y0, b.y0), SDL_min(a.x1, b.x1), SDL_min(a.y1, b.y1) };
    if (r.x1 < r.x0) r.x1 = r.x0;
    if (r.y1 < r.y0) r.y1 = r.y0;
    return r;
}

static void clip_step(const BareDrawCmd *c, Area *clips, int *depth, int w, int h) {
    if (c->kind == BARE_CMD_CLIP_PUSH && *depth + 1 < MAX_CLIPS) {
        BareRect r = c->as.clip.rect;
        clips[++*depth] = meet((Area){ (int)r.x, (int)r.y, (int)(r.x + r.w), (int)(r.y + r.h) }, (Area){ 0, 0, w, h });
    } else if (c->kind == BARE_CMD_CLIP_POP && *depth > 0) --*depth;
}

/* ---- the parts that stay ---------------------------------------------------------------------------------- */

static uint64_t mix_bytes(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (; n >= 8; b += 8, n -= 8) {
        uint64_t v;
        memcpy(&v, b, 8);
        h = (h ^ v) * 0x9E3779B97F4A7C15ull;
        h ^= h >> 32;
    }
    uint64_t v = n;
    memcpy(&v, b, n);
    h = (h ^ v ^ (uint64_t)n << 56) * 0x9E3779B97F4A7C15ull;
    return h ^ h >> 32;
}

static void mix_area(uint64_t *band, int bands, Area a, uint64_t h) {
    if (a.x0 >= a.x1 || a.y0 >= a.y1) return;
    int b1 = SDL_min((a.y1 - 1) / BAND, bands - 1);
    for (int b = SDL_max(a.y0, 0) / BAND; b <= b1; b++) band[b] = mix_bytes(band[b], &h, sizeof h);
}

/* Which parts of the picture are different from the last frame. Without glass only: glass reads what is around it. */
static void find_bands(BareSoft *s, const BareDrawList *list, bool fresh) {
    int n = (s->h + BAND - 1) / BAND;
    if (n != s->bands) {
        SDL_free(s->band), SDL_free(s->draw);
        s->band = SDL_calloc((size_t)n * 2, sizeof *s->band);
        s->draw = SDL_calloc((size_t)n, sizeof *s->draw);
        s->bands = s->band && s->draw ? n : 0;
        fresh = true;
    }
    if (!s->bands) return;
    uint64_t *now = s->band + n;
    Area clips[MAX_CLIPS] = { { 0, 0, s->w, s->h } };
    int depth = 0;
    bool glass = false;
    for (int i = 0; i < n; i++) now[i] = mix_bytes(1, &list->clear, sizeof list->clear);
    for (int i = 0; i < list->cmd_count && !glass; i++) {
        const BareDrawCmd *c = &list->cmds[i];
        Area a = clips[depth];
        uint64_t h = mix_bytes((uint64_t)c->kind + 2, &a, sizeof a);
        switch (c->kind) {
        case BARE_CMD_RECT: {
            const BareRectCmd *r = &c->as.rect;
            float by = 2 + (r->shadow_color.a > 0 ? r->shadow[2] * 1.5f + SDL_max(r->shadow[3], 0) + fabsf(r->shadow[1]) : 0);
            h = mix_bytes(h, r, sizeof *r);
            mix_area(now, n, meet(a, (Area){ 0, (int)floorf(r->rect.y - by), s->w, (int)ceilf(r->rect.y + r->rect.h + by) }), h);
            break;
        }
        case BARE_CMD_IMAGE: {
            const BareImageCmd *m = &c->as.image;
            uint32_t v = m->texture < s->tex_cap ? s->tex[m->texture].version : 0;
            h = mix_bytes(mix_bytes(h, m, sizeof *m), &v, sizeof v);
            mix_area(now, n, meet(a, (Area){ 0, (int)floorf(m->rect.y - 1), s->w, (int)ceilf(m->rect.y + m->rect.h + 1) }), h);
            break;
        }
        case BARE_CMD_TEXT: {
            const BareTextCmd *t = &c->as.text;
            float y0 = 1e9f, y1 = -1e9f, by = 2 + t->blur * 1.5f;
            for (int k = 0; k < t->count; k++) y0 = SDL_min(y0, t->glyphs[k].dst.y), y1 = SDL_max(y1, t->glyphs[k].dst.y + t->glyphs[k].dst.h);
            uint32_t v = t->atlas < s->tex_cap ? s->tex[t->atlas].version : 0;
            h = mix_bytes(mix_bytes(h, &t->color, sizeof t->color), &t->blur, sizeof t->blur);
            h = mix_bytes(mix_bytes(h, t->glyphs, (size_t)t->count * sizeof *t->glyphs), &v, sizeof v);
            if (t->count > 0) mix_area(now, n, meet(a, (Area){ 0, (int)floorf(y0 - by), s->w, (int)ceilf(y1 + by) }), h);
            break;
        }
        case BARE_CMD_GLASS: glass = true; break;
        default: clip_step(c, clips, &depth, s->w, s->h); break;
        }
    }
    for (int i = 0; i < n; i++) {
        s->draw[i] = fresh || glass || now[i] != s->band[i];
        s->band[i] = glass ? 0 : now[i];
    }
}

static void draw_band(BareSoft *s, int y0, int y1) {
    if (s->bands && !s->draw[y0 / BAND]) return;
    Area clips[MAX_CLIPS], band = { 0, y0, s->w, y1 };
    int depth = s->depth;
    memcpy(clips, s->clips, (size_t)(depth + 1) * sizeof *clips);
    if (s->from == 0) {
        uint32_t v = pack(premul(s->list->clear));
        for (size_t i = (size_t)y0 * (size_t)s->w; i < (size_t)y1 * (size_t)s->w; i++) s->fb[i] = v;
    }
    for (int i = s->from; i < s->to; i++) {
        const BareDrawCmd *c = &s->list->cmds[i];
        Area a = meet(clips[depth], band);
        bool any = a.x0 < a.x1 && a.y0 < a.y1;
        switch (c->kind) {
        case BARE_CMD_RECT: if (any) draw_rect(s, &c->as.rect, a); break;
        case BARE_CMD_TEXT: if (any) draw_text(s, &c->as.text, a); break;
        case BARE_CMD_IMAGE: if (any) draw_image(s, &c->as.image, a); break;
        default: clip_step(c, clips, &depth, s->w, s->h); break;
        }
    }
}

static void draw_glass(BareSoft *s, const BareGlassCmd *g) {
    if (g->count <= 0) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, margin = 2 + g->merge * 0.5f;
    for (int i = 0; i < SDL_min(g->count, BARE_GLASS_MAX_SHAPES); i++) {
        BareRect r = g->shapes[i].rect;
        x0 = SDL_min(x0, r.x), y0 = SDL_min(y0, r.y), x1 = SDL_max(x1, r.x + r.w), y1 = SDL_max(y1, r.y + r.h);
    }
    if (g->shadow_color.a > 0) margin += g->shadow[3] + g->shadow[2] * 1.5f + SDL_max(fabsf(g->shadow[0]), fabsf(g->shadow[1]));
    Area a = { (int)floorf(x0 - margin), (int)floorf(y0 - margin), (int)ceilf(x1 + margin), (int)ceilf(y1 + margin) };
    a = meet(a, s->clips[s->depth]);
    if (a.x0 >= a.x1 || a.y0 >= a.y1 || !glass_levels(s, a, g->blur, g->refraction * SDL_max(g->depth, 1) * 1.5f)) return;
    s->glass = g;
    s->glass_area = a;
    s->grid_w = s->grid_h = 0;
    if (g->blur >= 6) {
        int w = (a.x1 - a.x0) / GRID + 2, h = (a.y1 - a.y0) / GRID + 2;
        if (w * h > s->grid_cap) {
            SDL_free(s->grid);
            s->grid = SDL_malloc((size_t)w * (size_t)h * 3 * sizeof(float));
            s->grid_cap = s->grid ? w * h : 0;
        }
        if (s->grid) {
            s->grid_w = w, s->grid_h = h;
            run(s, glass_grid, 0, h, 4);
        }
    }
    run(s, glass_band, a.y0, a.y1, 8);
}

/* ---- the frame ------------------------------------------------------------------------------------------ */

BareSoft *bare__soft_new(void) {
    BareSoft *s = SDL_calloc(1, sizeof *s);
    if (!s) return NULL;
    for (int i = 0; i < 12; i++) disc[i][0] = cosf((float)i * 2.39996323f), disc[i][1] = sinf((float)i * 2.39996323f);
    s->threads = 1;
    s->done = SDL_CreateSemaphore(0);
    int n = SDL_clamp(SDL_GetNumLogicalCPUCores() / 2, 1, MAX_THREADS);
    for (int i = 1; i < n && s->done; i++) {
        Start *a = SDL_malloc(sizeof *a);
        s->go[i] = SDL_CreateSemaphore(0);
        if (!a || !s->go[i]) { SDL_free(a); break; }
        *a = (Start){ s, i };
        s->thread[i] = SDL_CreateThread(worker, "bare soft", a);
        if (!s->thread[i]) { SDL_free(a); break; }
        s->threads = i + 1;
    }
    return s;
}

const uint32_t *bare__soft_frame(BareSoft *s, const BareDrawList *list) {
    if (!take_ops(s, list) || !take_uploads(s, list)) return NULL;
    bool fresh = false;
    if (s->w != list->width || s->h != list->height || !s->fb) {
        SDL_free(s->fb);
        s->fb = SDL_malloc((size_t)list->width * (size_t)list->height * 4);
        s->w = list->width, s->h = list->height;
        if (!s->fb) return NULL;
        fresh = true;
    }
    find_bands(s, list, fresh);
    find_blurs(s, list);
    s->list = list;
    s->depth = 0;
    s->clips[0] = (Area){ 0, 0, s->w, s->h };
    for (s->from = 0;; s->from = s->to + 1) {
        s->to = s->from;
        while (s->to < list->cmd_count && list->cmds[s->to].kind != BARE_CMD_GLASS) s->to++;
        run(s, draw_band, 0, s->h, BAND);
        for (int i = s->from; i < s->to; i++) clip_step(&list->cmds[i], s->clips, &s->depth, s->w, s->h);
        if (s->to >= list->cmd_count) break;
        draw_glass(s, &list->cmds[s->to].as.glass);
    }
    s->list = NULL;
    return s->fb;
}

void bare__soft_forget(BareSoft *s) {
    if (s->rest) return;
    for (int i = 0; i < s->op_count; i++) op_free(&s->ops[i]);
    s->op_count = 0;
    s->op_bytes = 0;
}

void bare__soft_free(BareSoft *s) {
    if (!s) return;
    s->quit = true;
    for (int i = 1; i < s->threads; i++) SDL_SignalSemaphore(s->go[i]);
    for (int i = 1; i < s->threads; i++) SDL_WaitThread(s->thread[i], NULL);
    for (int i = 0; i < MAX_THREADS; i++) if (s->go[i]) SDL_DestroySemaphore(s->go[i]);
    if (s->done) SDL_DestroySemaphore(s->done);
    for (uint32_t i = 0; i < s->tex_cap; i++) SDL_free(s->tex[i].px);
    for (int i = 0; i < s->op_count; i++) op_free(&s->ops[i]);
    for (int i = 0; i < LEVELS; i++) SDL_free(s->level[i].px);
    forget_blurs(s);
    SDL_free(s->blurs);
    SDL_free(s->tex);
    SDL_free(s->ops);
    SDL_free(s->uploads);
    SDL_free(s->grid);
    SDL_free(s->band);
    SDL_free(s->draw);
    SDL_free(s->fb);
    SDL_free(s);
}
