/* The CPU renderer of the first frames (soft.c): known pixels, and the same picture from its threads each time. No window or GPU. */
#include "bare_test.h"
#include "backend/sdl3/soft.h"
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

static BareDrawCmd rect(float x, float y, float w, float h, BareColorF c) {
    BareDrawCmd d;
    memset(&d, 0, sizeof d);
    d.kind = BARE_CMD_RECT;
    d.as.rect.rect = (BareRect){ x, y, w, h };
    d.as.rect.fill = c;
    return d;
}

static BareDrawCmd glass(const BareGlassShape *s, int n, float blur) {
    BareDrawCmd d;
    memset(&d, 0, sizeof d);
    d.kind = BARE_CMD_GLASS;
    d.as.glass.shapes = s, d.as.glass.count = n;
    d.as.glass.refraction = 20, d.as.glass.depth = 13, d.as.glass.blur = blur, d.as.glass.dispersion = 0.9f;
    d.as.glass.zoom = 1, d.as.glass.amount = 1, d.as.glass.opacity = 1;
    return d;
}

static BareDrawList list(const BareDrawCmd *c, int n, int w, int h) {
    BareDrawList l;
    memset(&l, 0, sizeof l);
    l.cmds = c, l.cmd_count = n, l.width = w, l.height = h, l.scale = 1;
    l.clear = (BareColorF){ 0, 0, 0, 1 };
    return l;
}

static int channel(uint32_t p, int shift) { return (int)(p >> shift & 255); }
static bool near_to(uint32_t p, int r, int g, int b, int by) {
    return abs(channel(p, 16) - r) <= by && abs(channel(p, 8) - g) <= by && abs(channel(p, 0) - b) <= by;
}

TEST(rects_have_their_pixels) {
    BareSoft *s = bare__soft_new();
    CHECK(s);
    BareDrawCmd c[2] = { rect(10, 20, 50, 40, (BareColorF){ 1, 0, 0, 1 }), rect(30, 30, 50, 60, (BareColorF){ 0, 0, 1, 0.5f }) };
    BareDrawList l = list(c, 2, 101, 97);       /* no multiple of the parts of a thread */
    const uint32_t *p = bare__soft_frame(s, &l);
    CHECK(p);
    CHECK(near_to(p[0], 0, 0, 0, 0));
    CHECK(near_to(p[25 * 101 + 15], 255, 0, 0, 1));
    CHECK(near_to(p[96 * 101 + 100], 0, 0, 0, 0));
    CHECK(near_to(p[40 * 101 + 40], 128, 0, 128, 2));
    CHECK(near_to(p[80 * 101 + 70], 0, 0, 128, 2));
    CHECK(near_to(p[19 * 101 + 15], 0, 0, 0, 0) && near_to(p[60 * 101 + 15], 0, 0, 0, 0));      /* above and below the first */
    bare__soft_free(s);
}

/* Glass over one colour, for each blur, so with and without a copy of the full picture. A level with wrong pixels would show as another
 * colour. */
TEST(glass_changes_only_its_own_area) {
    static const float blurs[] = { 0, 1, 4.5f, 4.6f, 5, 18, 44 };
    BareSoft *s = bare__soft_new();
    CHECK(s);
    for (int i = 0; i < 7; i++) {
        int w = 333 + i * 7, h = 211 - i * 5;   /* another size each time: all levels are made again */
        BareGlassShape shape = { { -10, 30, (float)w + 20, 90 }, 12 };      /* past both sides */
        BareDrawCmd c[2] = { rect(0, 0, (float)w, (float)h, (BareColorF){ 0.2f, 0.4f, 0.6f, 1 }), glass(&shape, 1, blurs[i]) };
        BareDrawList l = list(c, 2, w, h);
        const uint32_t *p = bare__soft_frame(s, &l);
        CHECK(p);
        /* away from the edge: only the stronger colour of glass.glsl */
        float t = SDL_clamp((blurs[i] - 4) / 20, 0, 1), more = 1.12f + 0.25f * t * t * (3 - 2 * t);
        float grey = 0.2126f * 51 + 0.7152f * 102 + 0.0722f * 153;
        int r = (int)(grey + (51 - grey) * more + 0.5f), g = (int)(grey + (102 - grey) * more + 0.5f), b = (int)(grey + (153 - grey) * more + 0.5f);
        for (int k = 0; k < w * h; k++) {
            int y = k / w;
            if (y < 30 || y >= 120) CHECK(near_to(p[k], 51, 102, 153, 0));
            if (y >= 45 && y < 105) CHECK(near_to(p[k], r, g, b, 1));
        }
    }
    bare__soft_free(s);
}

TEST(threads_make_the_same_picture_each_time) {
    enum { W = 640, H = 423, N = 60 };
    BareDrawCmd c[N + 4];
    unsigned seed = 3;
    int n = 0;
    BareGlassShape big = { { 0, 0, W, H }, 0 }, bar = { { 40, 300, 500, 56 }, 28 }, two[2] = { { { 50, 20, 90, 60 }, 20 }, { { 150, 30, 90, 60 }, 20 } };
    for (int i = 0; i < N; i++) {
        float v[7];
        for (int k = 0; k < 7; k++) seed = seed * 1103515245u + 12345u, v[k] = (float)(seed >> 16 & 1023) / 1023.0f;
        c[n++] = rect(v[0] * W, v[1] * H, v[2] * 200, v[3] * 90, (BareColorF){ v[4], v[5], v[6], 0.3f + v[0] * 0.7f });
        if (i == 20) c[n++] = glass(&big, 1, 44);
        if (i == 40) c[n++] = glass(&bar, 1, 5), c[n++] = glass(two, 2, 1);
    }
    BareDrawList l = list(c, n, W, H);
    uint32_t *first = malloc(W * H * 4);
    BareSoft *s = bare__soft_new();
    CHECK(s && first);
    for (int i = 0; i < 60; i++) {
        const uint32_t *p = bare__soft_frame(s, &l);
        CHECK(p);
        if (!i) memcpy(first, p, W * H * 4);
        CHECK(!memcmp(first, p, W * H * 4));
    }
    bare__soft_free(s);
    free(first);
}

/* A frame that is like the last one is drawn in parts only (bare_window_cpu). Each picture must be the same as a full draw of it. */
TEST(changed_parts_give_the_same_picture_as_a_full_draw) {
    enum { W = 501, H = 333, N = 24 };
    BareSoft *s = bare__soft_new();
    CHECK(s);
    BareDrawCmd c[N + 2];
    unsigned seed = 11;
    for (int i = 0; i < N; i++) {
        float v[7];
        for (int k = 0; k < 7; k++) seed = seed * 1103515245u + 12345u, v[k] = (float)(seed >> 16 & 1023) / 1023.0f;
        c[i + (i >= 8)] = rect(v[0] * W, v[1] * H, 10 + v[2] * 150, 5 + v[3] * 50, (BareColorF){ v[4], v[5], v[6], 0.4f });
        if (i % 5 == 0) c[i + (i >= 8)].as.rect.shadow[1] = 9, c[i + (i >= 8)].as.rect.shadow[2] = 14, c[i + (i >= 8)].as.rect.shadow_color = (BareColorF){ 0, 1, 0, 0.8f };
    }
    memset(&c[8], 0, sizeof c[8]);
    c[8].kind = BARE_CMD_CLIP_PUSH;
    memset(&c[N + 1], 0, sizeof c[0]);
    c[N + 1].kind = BARE_CMD_CLIP_POP;
    for (int i = 0; i < 80; i++) {
        c[8].as.clip.rect = (BareRect){ 20, 10 + (float)(i / 9) * 7, 400, 220 };        /* a clip that moves sometimes */
        int k = 1 + i * 7 % N;
        if (k != 8 && i % 4) c[k].as.rect.rect.y += (float)(i % 11) * 5.3f - 20;
        if (i % 13 == 0) c[0].as.rect.fill.r = (float)(i % 3) * 0.5f;
        BareDrawList l = list(c, i % 17 == 16 ? 8 : N + 2, W, H);                       /* and frames without the last commands */
        if (i > 60) l.clear.b = 0.5f;
        BareSoft *full = bare__soft_new();
        CHECK(full);
        const uint32_t *p = bare__soft_frame(s, &l), *q = bare__soft_frame(full, &l);
        CHECK(p && q && !memcmp(p, q, W * H * 4));
        bare__soft_free(full);
    }
    bare__soft_free(s);
}

static BareDrawCmd image(uint32_t texture, float x, float y, float w, float h) {
    BareDrawCmd d;
    memset(&d, 0, sizeof d);
    d.kind = BARE_CMD_IMAGE;
    d.as.image.texture = texture;
    d.as.image.rect = (BareRect){ x, y, w, h };
    d.as.image.uv = (BareRect){ 0, 0, 1, 1 };
    d.as.image.tint = (BareColorF){ 1, 1, 1, 1 };
    return d;
}

static BareGpuOp image_op(BareGpuOpKind kind, uint32_t id, const void *pixels) {
    BareGpuOp op;
    memset(&op, 0, sizeof op);
    op.kind = kind;
    op.as.image = (BareGpuImage){ .id = id, .width = 4, .height = 4, .format = BARE_RGBA8, .nearest = true, .pixels = pixels };
    return op;
}

/* At rest the renderer keeps no log. When the GPU starts, it gets each picture that is still there, and each shader. */
TEST(rest_keeps_the_pictures_and_the_shaders) {
    static const BareShaderCode code = { 0 };
    uint32_t red[16], blue[16];
    for (int i = 0; i < 16; i++) red[i] = 0xff0000ffu, blue[i] = 0xffff0000u;           /* RGBA in memory */
    BareSoft *s = bare__soft_new();
    CHECK(s);
    bare__soft_rest(s, true);
    BareGpuOp ops[7] = { image_op(BARE_GPU_IMAGE_CREATE, 5, NULL), image_op(BARE_GPU_IMAGE_UPLOAD, 5, red),
                         image_op(BARE_GPU_IMAGE_CREATE, 6, NULL), image_op(BARE_GPU_IMAGE_UPLOAD, 6, red), image_op(BARE_GPU_IMAGE_DESTROY, 6, NULL) };
    memset(&ops[5], 0, 2 * sizeof ops[5]);
    ops[5].kind = ops[6].kind = BARE_GPU_SHADER_CREATE;
    ops[5].as.shader.id = 1, ops[6].as.shader.id = 2;
    ops[5].as.shader.code = ops[6].as.shader.code = &code;
    BareDrawCmd c[1] = { image(5, 40, 40, 20, 20) };
    BareDrawList l = list(c, 1, 100, 100);
    l.ops = ops, l.op_count = 7;
    CHECK(!bare__soft_wants_gpu(&l));
    const uint32_t *p = bare__soft_frame(s, &l);
    CHECK(p && near_to(p[50 * 100 + 50], 255, 0, 0, 1));

    BareGpuOp more[2] = { image_op(BARE_GPU_IMAGE_UPLOAD, 5, blue) };                   /* the same command, another picture */
    memset(&more[1], 0, sizeof more[1]);
    more[1].kind = BARE_GPU_SHADER_DESTROY;
    more[1].as.shader.id = 1;
    l.ops = more, l.op_count = 2;
    p = bare__soft_frame(s, &l);
    CHECK(p && near_to(p[50 * 100 + 50], 0, 0, 255, 1));

    bare__soft_rest(s, false);
    BareDrawList r = bare__soft_replay(s);
    int made = 0, sent = 0, shaders = 0;
    for (int i = 0; i < r.op_count; i++) {
        const BareGpuOp *op = &r.ops[i];
        if (op->kind == BARE_GPU_IMAGE_CREATE) { made++; CHECK(op->as.image.id == 5 && op->as.image.nearest); }
        if (op->kind == BARE_GPU_IMAGE_UPLOAD) { sent++; CHECK(op->as.image.id == 5 && !memcmp(op->as.image.pixels, blue, sizeof blue)); }
        if (op->kind == BARE_GPU_SHADER_CREATE) { shaders++; CHECK(op->as.shader.id == 2 && op->as.shader.code == &code); }
    }
    CHECK(made == 1 && sent == 1 && shaders == 1);
    bare__soft_free(s);
}

/* The way back: pictures and shaders from the GPU. */
TEST(adopted_pictures_draw_and_go_back) {
    static const BareShaderCode code = { 0 };
    BareSoft *s = bare__soft_new();
    CHECK(s);
    uint32_t *px = SDL_malloc(64);
    CHECK(px);
    for (int i = 0; i < 16; i++) px[i] = 0xff00ff00u;
    BareGpuImage desc = image_op(BARE_GPU_IMAGE_CREATE, 9, NULL).as.image;
    CHECK(bare__soft_adopt(s, 9, &desc, 4, 4, 4, px) && bare__soft_adopt_shader(s, 3, &code));
    bare__soft_rest(s, true);
    BareDrawCmd c[1] = { image(9, 0, 0, 30, 30) };
    BareDrawList l = list(c, 1, 64, 64);
    const uint32_t *p = bare__soft_frame(s, &l);
    CHECK(p && near_to(p[10 * 64 + 10], 0, 255, 0, 1) && near_to(p[50 * 64 + 50], 0, 0, 0, 0));
    bare__soft_rest(s, false);
    BareDrawList r = bare__soft_replay(s);
    CHECK(r.op_count == 3);
    bare__soft_free(s);
}

/* The first frames of an app leave a canvas empty until the GPU draws it. Only the headless renderer marks it. */
TEST(a_canvas_is_empty_or_marked) {
    BareSoft *s = bare__soft_new();
    CHECK(s);
    BareGpuOp op = image_op(BARE_GPU_IMAGE_CREATE, 5, NULL);
    op.as.image.renderable = true;
    BareDrawCmd c[1] = { image(5, 0, 0, 40, 40) };
    BareDrawList l = list(c, 1, 64, 64);
    l.ops = &op, l.op_count = 1;
    const uint32_t *p = bare__soft_frame(s, &l);
    CHECK(p && near_to(p[4 * 64 + 4], 0, 0, 0, 0) && near_to(p[4 * 64 + 12], 0, 0, 0, 0));
    bare__soft_mark_canvases(s);
    l.clear.b = 0.5f;
    p = bare__soft_frame(s, &l);
    CHECK(p && near_to(p[4 * 64 + 4], 100, 100, 100, 1) && near_to(p[4 * 64 + 12], 150, 150, 150, 1));
    CHECK(near_to(p[50 * 64 + 50], 0, 0, 128, 1));
    bare__soft_free(s);
}

TEST(a_canvas_wants_the_gpu) {
    BareGpuOp op;
    memset(&op, 0, sizeof op);
    BareDrawList l = list(NULL, 0, 10, 10);
    CHECK(!bare__soft_wants_gpu(&l));
    l.ops = &op, l.op_count = 1;
    static const struct { BareGpuOpKind kind; bool wants; } is[] = { { BARE_GPU_IMAGE_CREATE, false }, { BARE_GPU_SHADER_CREATE, false }, { BARE_GPU_PASS, true },
                                                                     { BARE_GPU_DRAW, true }, { BARE_GPU_READ, true }, { BARE_GPU_COMPUTE, true } };
    for (int i = 0; i < 6; i++) { op.kind = is[i].kind; CHECK(bare__soft_wants_gpu(&l) == is[i].wants); }
}

/* A picture that isn't scaled is copied. A corner too small to see takes the general way: both must give the same pixels. */
TEST(unscaled_pictures_are_copied) {
    enum { IW = 23, IH = 34, W = 90, H = 77 };
    static uint8_t px[IW * IH * 4];
    unsigned seed = 7;
    for (int i = 0; i < IW * IH * 4; i++) seed = seed * 1103515245u + 12345u, px[i] = (uint8_t)(seed >> 16);
    for (int i = 0; i < IW * IH; i++) if (i % 3) px[i * 4 + 3] = i % 3 == 1 ? 255 : 0;    /* solid, empty and between */
    static const struct { float x, y; BareRect uv; } at[] = {
        { 10, 20, { 0, 0, 1, 1 } }, { -7, -9, { 0, 0, 1, 1 } }, { 80, 60, { 0, 0, 1, 1 } }, { 30, 31, { 0, 0.5f, 1, 0.5f } }, { 10.5f, 20, { 0, 0, 1, 1 } },
    };
    static uint32_t general[W * H];
    for (int nearest = 0; nearest < 2; nearest++) {
        BareSoft *s = bare__soft_new();
        CHECK(s);
        BareGpuOp ops[2] = { image_op(BARE_GPU_IMAGE_CREATE, 5, NULL), image_op(BARE_GPU_IMAGE_UPLOAD, 5, px) };
        for (int i = 0; i < 2; i++) ops[i].as.image.width = IW, ops[i].as.image.height = IH, ops[i].as.image.nearest = nearest;
        for (int i = 0; i < 5; i++) {
            BareDrawCmd c[2] = { rect(0, 0, W, H, (BareColorF){ 0.2f, 0.7f, 0.4f, 1 }), image(5, at[i].x, at[i].y, IW, IH * at[i].uv.h) };
            c[1].as.image.uv = at[i].uv;
            for (int k = 0; k < 4; k++) c[1].as.image.radius[k] = 1e-6f;
            BareDrawList l = list(c, 2, W, H);
            if (!i) l.ops = ops, l.op_count = 2;
            const uint32_t *p = bare__soft_frame(s, &l);
            CHECK(p);
            memcpy(general, p, sizeof general);
            l.op_count = 0;
            for (int k = 0; k < 4; k++) c[1].as.image.radius[k] = 0;
            p = bare__soft_frame(s, &l);
            CHECK(p && !memcmp(general, p, sizeof general));
            int x = (int)at[i].x + 4, y = (int)at[i].y + 11;
            if (!i) CHECK(p[y * W + x] != p[0]);        /* and it is there: pixel 257 of the picture, a see-through one or not */
        }
        bare__soft_free(s);
    }
}

int main(void) {
    RUN(rects_have_their_pixels);
    RUN(glass_changes_only_its_own_area);
    RUN(threads_make_the_same_picture_each_time);
    RUN(changed_parts_give_the_same_picture_as_a_full_draw);
    RUN(rest_keeps_the_pictures_and_the_shaders);
    RUN(adopted_pictures_draw_and_go_back);
    RUN(a_canvas_is_empty_or_marked);
    RUN(a_canvas_wants_the_gpu);
    RUN(unscaled_pictures_are_copied);
    return test_report();
}
