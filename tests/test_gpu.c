/* Images, canvases, shaders and passes, headless: what reaches the draw list. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include <string.h>

static BareContext *ctx;
static int log_count;
static char last_log[512];

static void capture_log(void *user, const char *msg) {
    (void)user;
    snprintf(last_log, sizeof last_log, "%s", msg);
    log_count++;
}

static void setup(void) {
    ctx = bare_ctx_create(NULL);
    bare_ctx_set_log(ctx, capture_log, NULL);
    bare_ctx_make_current(ctx);
    log_count = 0;
}
static void teardown(void) { bare_ctx_destroy(ctx); ctx = NULL; }

static const BareDrawList *frame(void) {
    bare_ctx_begin(ctx, 400, 300, 1.0f, 0.0);
    return bare_ctx_end(ctx, NULL);
}

static const unsigned char fake_spirv[4] = { 3, 2, 35, 7 };
static const BareShaderCode two_inputs = { .spirv = fake_spirv, .spirv_size = 4, .samplers = 2, .uniform_buffers = 1 };
static const BareShaderCode no_params = { .spirv = fake_spirv, .spirv_size = 4, .samplers = 1 };

typedef struct Params { float texel[2], dt, gain; } Params;

TEST(ops_reach_the_next_draw_list_once_and_in_order) {
    setup();
    BareImage a = bare_canvas(.width = 64, .height = 32, .format = BARE_RG16F, .nearest = true);
    BareImage b = bare_canvas(.width = 64, .height = 32);
    BareShader sh = bare_shader(&two_inputs);
    Params p = { { 1.0f / 64, 1.0f / 32 }, 0.016f, 2.0f };
    bare_pass(.target = b, .shader = sh, .inputs = { a }, BARE_PARAMS(p));
    p.gain = 99;   /* params were copied at the call */
    const BareDrawList *l = frame();
    CHECK(l->op_count == 4);
    CHECK(l->ops[0].kind == BARE_GPU_IMAGE_CREATE && l->ops[0].as.image.id == a);
    CHECK(l->ops[0].as.image.format == BARE_RG16F && l->ops[0].as.image.nearest && l->ops[0].as.image.renderable);
    CHECK(l->ops[1].kind == BARE_GPU_IMAGE_CREATE && l->ops[1].as.image.width == 64);
    CHECK(l->ops[2].kind == BARE_GPU_SHADER_CREATE && l->ops[2].as.shader.code == &two_inputs);
    const BareGpuPass *g = &l->ops[3].as.pass;
    CHECK(l->ops[3].kind == BARE_GPU_PASS && g->target == b && g->shader == sh);
    CHECK(g->inputs[0] == a && g->input_count == 2);
    CHECK(g->params_size == (int)sizeof(Params));
    CHECK_NEAR(((const Params *)g->params)->gain, 2.0, 0);
    CHECK(log_count == 0);
    l = frame();
    CHECK(l->op_count == 0);
    teardown();
}

TEST(passes_every_frame_reuse_memory) {
    setup();
    BareImage a = bare_canvas(.width = 8, .height = 8), b = bare_canvas(.width = 8, .height = 8);
    BareShader sh = bare_shader(&two_inputs);
    Params p = { { 0, 0 }, 0, 0 };
    int caps[4] = { 0 };
    for (int f = 0; f < 40; f++) {
        for (int i = 0; i < 30; i++) {
            p.dt = (float)i;
            bare_pass(.target = (i & 1) ? a : b, .shader = sh, .inputs = { (i & 1) ? b : a }, BARE_PARAMS(p));
        }
        const BareDrawList *l = frame();
        int n = f == 0 ? 33 : 30;
        CHECK(l->op_count == n);
        CHECK_NEAR(((const Params *)l->ops[n - 1].as.pass.params)->dt, 29, 0);
        if (f == 5) {
            caps[0] = ctx->shared->gpu_pending.cap; caps[1] = ctx->shared->gpu_pending.data_cap;
            caps[2] = ctx->shared->gpu_published.cap; caps[3] = ctx->shared->gpu_published.data_cap;
        }
    }
    CHECK(ctx->shared->gpu_pending.cap == caps[0] && ctx->shared->gpu_pending.data_cap == caps[1]);
    CHECK(ctx->shared->gpu_published.cap == caps[2] && ctx->shared->gpu_published.data_cap == caps[3]);
    teardown();
}

TEST(mistakes_are_reported_and_skipped) {
    setup();
    BareImage c = bare_canvas(.width = 8, .height = 8);
    BareImage img;
    unsigned char px[4 * 4 * 4] = { 0 };
    img = bare_image_from_pixels(4, 4, px);
    BareShader sh = bare_shader(&two_inputs), plain = bare_shader(&no_params);
    Params p = { { 0, 0 }, 0, 0 };
    frame();

    bare_pass(.target = img, .shader = sh, BARE_PARAMS(p));             /* not a canvas */
    CHECK(strstr(last_log, "live canvas") != NULL);
    bare_pass(.target = c, .shader = sh, .inputs = { c }, BARE_PARAMS(p));   /* reads its own target */
    CHECK(strstr(last_log, "also a target") != NULL);
    bare_pass(.target = c, .shader = sh);                                /* params missing */
    CHECK(strstr(last_log, "takes params") != NULL);
    bare_pass(.target = c, .shader = plain, .inputs = { img, img });     /* more inputs than samplers */
    CHECK(strstr(last_log, "reads 1") != NULL);
    bare_pass(.target = c, .shader = 77);
    CHECK(strstr(last_log, "live shader") != NULL);
    CHECK(strstr(last_log, "test_gpu.c") != NULL);                       /* the call site is named */
    CHECK(bare_canvas(.width = 0, .height = 8) == 0);
    CHECK(bare_shader(NULL) == 0);
    CHECK(log_count == 7);
    CHECK(frame()->op_count == 0);

    bare_pass(.target = c, .shader = plain, .inputs = { img });          /* fine */
    CHECK(frame()->op_count == 1);
    teardown();
}

TEST(freeing_queues_destroy_and_recycles_ids) {
    setup();
    unsigned char px[2 * 2 * 4] = { 1, 2, 3, 4 };
    BareImage img = bare_image_from_pixels(2, 2, px);
    px[0] = 200;   /* pixels were copied */
    const BareDrawList *l = frame();
    CHECK(l->op_count == 2);
    CHECK(l->ops[1].kind == BARE_GPU_IMAGE_UPLOAD && ((const unsigned char *)l->ops[1].as.image.pixels)[0] == 1);
    CHECK(!l->ops[0].as.image.renderable);
    CHECK_NEAR(bare_image_size(img).x, 2, 0);

    bare_image_free(img);
    CHECK_NEAR(bare_image_size(img).x, 0, 0);
    bare_image_free(img);
    CHECK(strstr(last_log, "freed twice") != NULL);
    BareImage again = bare_canvas(.width = 4, .height = 4);
    CHECK(again == img);   /* the id is reused; the renderer sees destroy, then create */
    l = frame();
    CHECK(l->op_count == 2);
    CHECK(l->ops[0].kind == BARE_GPU_IMAGE_DESTROY && l->ops[1].kind == BARE_GPU_IMAGE_CREATE);

    BareShader sh = bare_shader(&no_params);
    bare_shader_free(sh);
    l = frame();
    CHECK(l->op_count == 2 && l->ops[1].kind == BARE_GPU_SHADER_DESTROY);
    teardown();
}

TEST(image_boxes_draw_between_background_and_border) {
    setup();
    unsigned char px[4] = { 255, 255, 255, 255 };
    BareImage img = bare_image_from_pixels(1, 1, px);
    bare_ctx_begin(ctx, 400, 300, 2.0f, 0.0);
    bare_box(.width = 100, .height = 50, .radius = 10, .color = BARE_RGB(9, 9, 9), .border = 2,
             .border_color = BARE_WHITE, .image = img, .opacity = 0.5f);
    bare_box(.width = 10, .height = 10, .image = 12345);   /* not an image: nothing drawn */
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 3);
    CHECK(l->cmds[0].kind == BARE_CMD_RECT && l->cmds[0].as.rect.border == 0 && l->cmds[0].as.rect.fill.a > 0);
    CHECK(l->cmds[1].kind == BARE_CMD_IMAGE);
    const BareImageCmd *im = &l->cmds[1].as.image;
    CHECK(im->texture == img);
    CHECK_NEAR(im->rect.w, 200, 0.01);
    CHECK_NEAR(im->radius[0], 20, 0.01);
    CHECK_NEAR(im->tint.a, 0.5, 0.001);
    CHECK_NEAR(im->uv.w, 1, 0);
    CHECK(l->cmds[2].kind == BARE_CMD_RECT && l->cmds[2].as.rect.border == 4 && l->cmds[2].as.rect.fill.a == 0);
    teardown();
}

TEST(cover_fit_crops_to_the_box_shape) {
    setup();
    unsigned char px[4 * 2 * 4] = { 0 };
    BareImage wide = bare_image_from_pixels(4, 2, px), tall = bare_image_from_pixels(2, 4, px);
    bare_ctx_begin(ctx, 400, 300, 1.0f, 0.0);
    bare_box(.width = 100, .height = 100, .image = wide, .image_fit = BARE_FIT_COVER);
    bare_box(.width = 100, .height = 100, .image = tall, .image_fit = BARE_FIT_COVER);
    bare_box(.width = 100, .height = 100, .image = tall);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->cmd_count == 3);
    const BareRect a = l->cmds[0].as.image.uv, b = l->cmds[1].as.image.uv, c = l->cmds[2].as.image.uv;
    CHECK_NEAR(a.x, 0.25, 0.001); CHECK_NEAR(a.w, 0.5, 0.001); CHECK_NEAR(a.y, 0, 0); CHECK_NEAR(a.h, 1, 0);
    CHECK_NEAR(b.y, 0.25, 0.001); CHECK_NEAR(b.h, 0.5, 0.001); CHECK_NEAR(b.x, 0, 0); CHECK_NEAR(b.w, 1, 0);
    CHECK_NEAR(c.w, 1, 0); CHECK_NEAR(c.h, 1, 0);
    teardown();
}

TEST(nothing_without_a_context) {
    bare_ctx_make_current(NULL);
    CHECK(bare_canvas(.width = 4, .height = 4) == 0);
    CHECK(bare_shader(&no_params) == 0);
    bare_pass(.target = 1, .shader = 1);
    bare_image_free(1);
    CHECK_NEAR(bare_image_size(1).x, 0, 0);
}

TEST(invalid_handles_and_target_slots) {
    setup();
    BareImage a = bare_canvas(.width = 8, .height = 8);
    BareImage b = bare_canvas(.width = 8, .height = 8);
    BareShader sh = bare_shader(&no_params);
    frame();
    CHECK(bare_image_size(UINT32_MAX).x == 0);
    bare_image_free(UINT32_MAX);
    bare_shader_free(UINT32_MAX);
    bare_pass(.target = a, .shader = UINT32_MAX);
    bare_pass(.target = a, .shader = sh, .extra_targets = { 0, b });
    CHECK(strstr(last_log, "contiguous") != NULL);
    CHECK(frame()->op_count == 0);
    bare_pass(.target = a, .shader = sh, .extra_targets = { b });
    CHECK(frame()->op_count == 1);
    teardown();
}

static const BareShaderCode program = { .spirv = fake_spirv, .spirv_size = 4, .samplers = 1,
                                        .vert_spirv = { fake_spirv, fake_spirv }, .vert_spirv_size = { 4, 4 },
                                        .vert_inputs = 1, .vert_samplers = 1 };

static const BareShaderCode sixteen = { .spirv = fake_spirv, .spirv_size = 4, .samplers = 16 };

TEST(a_pass_takes_sixteen_inputs) {
    setup();
    BareImage c[17];
    for (int i = 0; i < 17; i++) c[i] = bare_canvas(.width = 8, .height = 8);
    BareShader sh = bare_shader(&sixteen);
    bare_pass(.target = c[16], .shader = sh, .inputs = { c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9],
                                                         c[10], c[11], c[12], c[13], c[14], c[15] });
    const BareDrawList *l = frame();
    const BareGpuPass *g = &l->ops[l->op_count - 1].as.pass;
    CHECK(l->ops[l->op_count - 1].kind == BARE_GPU_PASS && g->input_count == 16 && g->inputs[15] == c[15]);
    CHECK(log_count == 0);
    teardown();
}

TEST(canvases_ask_for_mipmaps) {
    setup();
    BareImage a = bare_canvas(.width = 64, .height = 16, .format = BARE_RGBA16F, .repeat = true, .mipmaps = true);
    BareImage b = bare_canvas(.width = 64, .height = 16);
    BareImage z = bare_canvas(.width = 64, .height = 16, .format = BARE_DEPTH, .mipmaps = true);
    const BareDrawList *l = frame();
    CHECK(a && b && z && l->op_count == 3);
    CHECK(l->ops[0].as.image.mipmaps && l->ops[0].as.image.repeat);
    CHECK(!l->ops[1].as.image.mipmaps);
    CHECK(!l->ops[2].as.image.mipmaps && log_count == 1 && strstr(last_log, "mipmaps"));   /* depth: ignored, said */
    teardown();
}

TEST(draws_test_and_write_depth) {
    setup();
    BareImage scene = bare_canvas(.width = 64, .height = 32, .format = BARE_RGBA16F);
    BareImage zbuf = bare_canvas(.width = 64, .height = 32, .format = BARE_DEPTH);
    BareImage small = bare_canvas(.width = 32, .height = 32, .format = BARE_DEPTH);
    BareShader sh = bare_shader(&program);
    float tri[3][4] = { { 0 } };
    const BareDrawList *l = frame();
    CHECK(l->op_count == 4 && l->ops[1].as.image.format == BARE_DEPTH && l->ops[1].as.image.renderable);

    bare_draw(.target = scene, .shader = sh, .depth = zbuf, .clear_depth = true, BARE_VERTICES(tri, 3));
    bare_draw(.target = scene, .shader = sh, .depth = zbuf, .depth_read_only = true,
              .depth_test = BARE_DEPTH_LESS_EQUAL, BARE_VERTICES(tri, 3));
    bare_draw(.target = scene, .shader = sh, .depth = zbuf, .clear_depth = true, .depth_clear = BARE_ZERO,
              .depth_test = BARE_DEPTH_GREATER, BARE_VERTICES(tri, 3));
    bare_draw(.target = scene, .shader = sh, .depth = zbuf, .clear = true, .clear_depth = true,
              BARE_VERTICES(tri, 0));   /* clears only, as gl.clear */
    bare_draw(.target = scene, .shader = sh, BARE_VERTICES(tri, 3));
    CHECK(log_count == 0);
    l = frame();
    CHECK(l->op_count == 5);
    const BareGpuPass *a = &l->ops[0].as.pass, *b = &l->ops[1].as.pass, *c = &l->ops[2].as.pass;
    CHECK(a->depth == zbuf && a->depth_write && a->clear_depth && a->depth_test == BARE_DEPTH_LESS);
    CHECK_NEAR(a->depth_clear, 1, 0);
    CHECK(b->depth == zbuf && !b->depth_write && !b->clear_depth && b->depth_test == BARE_DEPTH_LESS_EQUAL);
    CHECK(c->depth_test == BARE_DEPTH_GREATER && c->depth_clear == 0);
    CHECK(l->ops[3].as.pass.vertex_count == 0 && l->ops[3].as.pass.clear && l->ops[3].as.pass.clear_depth);
    CHECK(l->ops[4].as.pass.depth == 0 && !l->ops[4].as.pass.depth_write);

    /* mistakes: wrong size, not a depth canvas, depth as target or input */
    bare_draw(.target = scene, .shader = sh, .depth = small, BARE_VERTICES(tri, 3));
    CHECK(strstr(last_log, "must match") != NULL);
    bare_draw(.target = scene, .shader = sh, .depth = scene, BARE_VERTICES(tri, 3));
    CHECK(strstr(last_log, "BARE_DEPTH") != NULL);
    bare_draw(.target = zbuf, .shader = sh, BARE_VERTICES(tri, 3));
    CHECK(strstr(last_log, "as .depth") != NULL);
    bare_draw(.target = scene, .shader = sh, .depth = zbuf, .inputs = { zbuf }, BARE_VERTICES(tri, 3));
    CHECK(strstr(last_log, "also .depth") != NULL);
    bare_draw(.target = scene, .shader = sh, .depth_read_only = true, BARE_VERTICES(tri, 3));
    CHECK(strstr(last_log, "BARE_DEPTH") != NULL);
    CHECK(log_count == 5);
    CHECK(frame()->op_count == 0);

    /* a depth canvas is an input like any other in a later draw or pass */
    bare_draw(.target = scene, .shader = sh, .inputs = { zbuf }, BARE_VERTICES(tri, 3));
    CHECK(frame()->op_count == 1);
    teardown();
}

static const BareShaderCode compute_code = { .spirv = fake_spirv, .spirv_size = 4, .compute = 1,
                                             .threads = { 8, 8, 1 }, .samplers = 1, .buffers = 1, .outputs = 1,
                                             .rw_buffers = 1, .uniform_buffers = 1 };

TEST(compute_queues_buffers_and_dispatches) {
    setup();
    BareImage in = bare_canvas(.width = 100, .height = 30);
    BareImage out = bare_canvas(.width = 100, .height = 30, .format = BARE_RGBA16F, .storage = true);
    float weights[4] = { 1, 2, 3, 4 };
    BareBuffer w = bare_buffer(sizeof weights, weights), sums = bare_buffer(16, NULL);
    BareShader cs = bare_shader(&compute_code);
    Params p = { { 0, 0 }, 0, 7 };
    bare_compute(.shader = cs, .inputs = { in }, .buffers = { w }, .outputs = { out }, .rw_buffers = { sums },
                 BARE_PARAMS(p));
    weights[0] = 99;   /* copied at the call */
    float more[2] = { 5, 6 };
    bare_buffer_update(w, 8, more, sizeof more);
    const BareDrawList *l = frame();
    CHECK(log_count == 0);
    CHECK(l->op_count == 7);
    CHECK(l->ops[1].as.image.storage && !l->ops[0].as.image.storage);
    CHECK(l->ops[2].kind == BARE_GPU_BUFFER_CREATE && l->ops[2].as.buffer.size == 16);
    CHECK_NEAR(((const float *)l->ops[2].as.buffer.data)[0], 1, 0);
    CHECK(l->ops[3].kind == BARE_GPU_BUFFER_CREATE && l->ops[3].as.buffer.data == NULL);
    const BareGpuCompute *g = &l->ops[5].as.compute;
    CHECK(l->ops[5].kind == BARE_GPU_COMPUTE && g->shader == cs);
    CHECK(g->groups[0] == 13 && g->groups[1] == 4 && g->groups[2] == 1);   /* 100 / 8 and 30 / 8, rounded up */
    CHECK(g->inputs[0] == in && g->buffers[0] == w && g->outputs[0] == out && g->rw_buffers[0] == sums);
    CHECK(g->input_count == 1 && g->buffer_count == 1 && g->output_count == 1 && g->rw_buffer_count == 1);
    CHECK_NEAR(((const Params *)g->params)->gain, 7, 0);
    CHECK(l->ops[6].kind == BARE_GPU_BUFFER_UPDATE && l->ops[6].as.buffer.offset == 8);
    CHECK_NEAR(((const float *)l->ops[6].as.buffer.data)[1], 6, 0);
    /* explicit groups; an input left out is bound to a placeholder */
    bare_compute(.shader = cs, .buffers = { w }, .outputs = { out }, .rw_buffers = { sums }, .groups = { 2, 3, 4 },
                 BARE_PARAMS(p));
    l = frame();
    CHECK(l->op_count == 1 && l->ops[0].as.compute.groups[2] == 4 && l->ops[0].as.compute.inputs[0] == 0);
    bare_buffer_free(w);
    CHECK(frame()->ops[0].kind == BARE_GPU_BUFFER_DESTROY);
    teardown();
}

TEST(compute_mistakes_are_reported) {
    setup();
    BareImage plain = bare_canvas(.width = 16, .height = 16);
    BareImage out = bare_canvas(.width = 16, .height = 16, .storage = true);
    BareBuffer b = bare_buffer(64, NULL);
    BareShader cs = bare_shader(&compute_code), fs = bare_shader(&no_params);
    Params p = { { 0, 0 }, 0, 0 };
    frame();
    log_count = 0;
    bare_compute(.shader = fs, .outputs = { out }, BARE_PARAMS(p));
    CHECK(strstr(last_log, "compute shader") != NULL);
    bare_pass(.target = plain, .shader = cs, BARE_PARAMS(p));
    CHECK(strstr(last_log, "bare_compute") != NULL);
    bare_compute(.shader = cs, .buffers = { b }, .outputs = { plain }, .rw_buffers = { b }, BARE_PARAMS(p));
    CHECK(strstr(last_log, ".storage") != NULL);
    BareBuffer c = bare_buffer(64, NULL);
    bare_compute(.shader = cs, .buffers = { b }, .outputs = { out }, .rw_buffers = { b }, BARE_PARAMS(p));
    CHECK(strstr(last_log, "also in .buffers") != NULL);
    bare_compute(.shader = cs, .buffers = { b }, .outputs = { out }, BARE_PARAMS(p));
    CHECK(strstr(last_log, "declares") != NULL);
    bare_compute(.shader = cs, .inputs = { out }, .buffers = { b }, .outputs = { out }, .rw_buffers = { c },
                 BARE_PARAMS(p));
    CHECK(strstr(last_log, "also an input") != NULL);
    bare_compute(.shader = cs, .buffers = { b }, .outputs = { out }, .rw_buffers = { c });
    CHECK(strstr(last_log, "params") != NULL);
    bare_compute(.shader = cs, .buffers = { b }, .outputs = { out }, .rw_buffers = { c }, .groups = { 70000 },
                 BARE_PARAMS(p));
    CHECK(strstr(last_log, "groups") != NULL);
    bare_buffer(6, NULL);
    CHECK(strstr(last_log, "multiple of 4") != NULL);
    bare_buffer_update(b, 60, &p, 8);
    CHECK(strstr(last_log, "fit") != NULL);
    CHECK(log_count == 10);
    const BareDrawList *l = frame();
    CHECK(l->op_count == 1 && l->ops[0].kind == BARE_GPU_BUFFER_CREATE);   /* only c */
    teardown();
}

TEST(eight_targets) {
    setup();
    BareImage t[8];
    for (int i = 0; i < 8; i++) t[i] = bare_canvas(.width = 8, .height = 8);
    BareShader sh = bare_shader(&no_params);
    frame();
    bare_pass(.target = t[0], .shader = sh, .extra_targets = { t[1], t[2], t[3], t[4], t[5], t[6], t[7] });
    const BareDrawList *l = frame();
    CHECK(log_count == 0 && l->op_count == 1 && l->ops[0].as.pass.extra_targets[6] == t[7]);
    teardown();
}

static void got_pixels(void *user, const BarePixels *p) { (void)user; (void)p; }

TEST(reads_queue_in_call_order) {
    setup();
    BareImage c = bare_canvas(.width = 16, .height = 8, .format = BARE_RGBA16F);
    BareShader sh = bare_shader(&no_params);
    int tag = 0;
    bare_canvas_read(c, got_pixels, &tag);           /* as created: cleared */
    bare_pass(.target = c, .shader = sh);
    bare_canvas_read(c, got_pixels, NULL);           /* after the pass */
    const BareDrawList *l = frame();
    CHECK(log_count == 0 && l->op_count == 5);
    CHECK(l->ops[2].kind == BARE_GPU_READ && l->ops[2].as.read.image == c);
    CHECK(l->ops[2].as.read.done == got_pixels && l->ops[2].as.read.user == &tag);
    CHECK(l->ops[3].kind == BARE_GPU_PASS);
    CHECK(l->ops[4].kind == BARE_GPU_READ && l->ops[4].as.read.user == NULL);
    l = frame();
    CHECK(l->op_count == 0);   /* once */
    teardown();
}

TEST(read_mistakes_are_reported) {
    setup();
    BareImage z = bare_canvas(.width = 8, .height = 8, .format = BARE_DEPTH);
    BareImage c = bare_canvas(.width = 8, .height = 8);
    frame();
    bare_canvas_read(z, got_pixels, NULL);
    CHECK(log_count == 1 && strstr(last_log, "BARE_DEPTH"));
    bare_canvas_read(c, NULL, NULL);
    CHECK(log_count == 2 && strstr(last_log, "done"));
    bare_image_free(c);
    bare_canvas_read(c, got_pixels, NULL);
    CHECK(log_count == 3 && strstr(last_log, "no such image"));
    bare_canvas_read(0, got_pixels, NULL);
    CHECK(log_count == 4);
    const BareDrawList *l = frame();
    CHECK(l->op_count == 1 && l->ops[0].kind == BARE_GPU_IMAGE_DESTROY);
    teardown();
}

/* A grey 16 x 8 JPEG, its left half black and its right half white, with EXIF orientation 6 (turn it clockwise). */
static const unsigned char side_jpeg[] = {
    0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 0x4A, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x00, 0x00, 0x01, 0x00, 0x01,
    0x00, 0x00, 0xFF, 0xE1, 0x00, 0x22, 0x45, 0x78, 0x69, 0x66, 0x00, 0x00, 0x4D, 0x4D, 0x00, 0x2A, 0x00, 0x00,
    0x00, 0x08, 0x00, 0x01, 0x01, 0x12, 0x00, 0x03, 0x00, 0x00, 0x00, 0x01, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0xFF, 0xDB, 0x00, 0x43, 0x00, 0x0D, 0x09, 0x0A, 0x0B, 0x0A, 0x08, 0x0D, 0x0B, 0x0A, 0x0B, 0x0E,
    0x0E, 0x0D, 0x0F, 0x13, 0x20, 0x15, 0x13, 0x12, 0x12, 0x13, 0x27, 0x1C, 0x1E, 0x17, 0x20, 0x2E, 0x29, 0x31,
    0x30, 0x2E, 0x29, 0x2D, 0x2C, 0x33, 0x3A, 0x4A, 0x3E, 0x33, 0x36, 0x46, 0x37, 0x2C, 0x2D, 0x40, 0x57, 0x41,
    0x46, 0x4C, 0x4E, 0x52, 0x53, 0x52, 0x32, 0x3E, 0x5A, 0x61, 0x5A, 0x50, 0x60, 0x4A, 0x51, 0x52, 0x4F, 0xFF,
    0xC0, 0x00, 0x0B, 0x08, 0x00, 0x08, 0x00, 0x10, 0x01, 0x01, 0x11, 0x00, 0xFF, 0xC4, 0x00, 0x15, 0x00, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x08, 0xFF,
    0xC4, 0x00, 0x14, 0x10, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00, 0x30, 0x53, 0xAF, 0xFF, 0xD9,
};

TEST(a_photo_from_memory_comes_upright) {
    setup();
    unsigned char as_stored[sizeof side_jpeg];
    memcpy(as_stored, side_jpeg, sizeof side_jpeg);
    unsigned char *tag = as_stored;
    while (tag < as_stored + sizeof as_stored - 10 && memcmp(tag, "\x01\x12\x00\x03\x00\x00\x00\x01\x00\x06", 10)) tag++;
    CHECK(tag < as_stored + sizeof as_stored - 10);
    tag[9] = 1;
    BareImage up = bare_image_from_memory(side_jpeg, (int)sizeof side_jpeg);
    BareImage flat = bare_image_from_memory(as_stored, (int)sizeof as_stored);
    CHECK_NEAR(bare_image_size(up).x, 8, 0);
    CHECK_NEAR(bare_image_size(up).y, 16, 0);
    CHECK_NEAR(bare_image_size(flat).x, 16, 0);
    CHECK_NEAR(bare_image_size(flat).y, 8, 0);
    const BareDrawList *l = frame();
    CHECK(l->op_count == 4 && l->ops[1].kind == BARE_GPU_IMAGE_UPLOAD && l->ops[3].kind == BARE_GPU_IMAGE_UPLOAD);
    const unsigned char *a = l->ops[1].as.image.pixels, *b = l->ops[3].as.image.pixels;
    CHECK(a[(1 * 8 + 6) * 4] < 60 && a[(14 * 8 + 1) * 4] > 200);    /* black above, white below */
    CHECK(b[(6 * 16 + 1) * 4] < 60 && b[(1 * 16 + 14) * 4] > 200);  /* black left, white right */
    CHECK(bare_image_from_memory(side_jpeg, 40) == 0);
    teardown();
}

int main(void) {
    RUN(reads_queue_in_call_order);
    RUN(read_mistakes_are_reported);
    RUN(compute_queues_buffers_and_dispatches);
    RUN(compute_mistakes_are_reported);
    RUN(eight_targets);
    RUN(a_pass_takes_sixteen_inputs);
    RUN(canvases_ask_for_mipmaps);
    RUN(draws_test_and_write_depth);
    RUN(invalid_handles_and_target_slots);
    RUN(ops_reach_the_next_draw_list_once_and_in_order);
    RUN(passes_every_frame_reuse_memory);
    RUN(mistakes_are_reported_and_skipped);
    RUN(freeing_queues_destroy_and_recycles_ids);
    RUN(a_photo_from_memory_comes_upright);
    RUN(image_boxes_draw_between_background_and_border);
    RUN(cover_fit_crops_to_the_box_shape);
    RUN(nothing_without_a_context);
    return test_report();
}
