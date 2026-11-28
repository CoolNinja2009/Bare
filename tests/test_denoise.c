/* test_denoise.c: bare_denoise headless: the passes Bare's own denoiser
 * queues, its state per call site (kept, rebuilt on resize, freed when
 * unused), a denoiser of the app's own, and mistakes. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include <math.h>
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

static int count_ops(const BareDrawList *l, BareGpuOpKind kind) {
    int n = 0;
    for (int i = 0; i < l->op_count; i++) n += l->ops[i].kind == kind;
    return n;
}

static const BareGpuPass *nth_pass(const BareDrawList *l, int n) {
    for (int i = 0; i < l->op_count; i++)
        if (l->ops[i].kind == BARE_GPU_PASS && n-- == 0) return &l->ops[i].as.pass;
    return NULL;
}

static BareImage denoise_here(BareDenoiseGuides g) { return bare_denoise(.guides = g); }

static BareImage denoise_sized(BareDenoiseGuides g, int w, int h, float jx, float jy) {
    return bare_denoise(.guides = g, .width = w, .height = h, .jitter = { jx, jy });
}

TEST(guides_are_seven_canvases) {
    setup();
    BareDenoiseGuides g = { 0 };
    bare_denoise_guides(&g, 64, 48);
    const BareImage *all = &g.diffuse;
    for (int i = 0; i < 7; i++) CHECK(all[i] && bare_image_size(all[i]).x == 64 && bare_image_size(all[i]).y == 48);
    CHECK(bare__image(ctx, g.depth_motion)->format == BARE_RGBA32F);
    CHECK(bare__image(ctx, g.diffuse)->format == BARE_RGBA16F && bare__image(ctx, g.specular)->format == BARE_RGBA16F);
    CHECK(bare__image(ctx, g.reflection_motion)->format == BARE_RG16F);
    frame();
    bare_denoise_guides(&g, 32, 32);   /* remade: the old ones are freed */
    CHECK(bare_image_size(g.diffuse).x == 32 && count_ops(frame(), BARE_GPU_IMAGE_DESTROY) == 7);
    bare_denoise_guides(&g, 0, 0);
    CHECK(g.diffuse == 0 && g.emission == 0 && g.reflection_motion == 0);
    CHECK(log_count == 0);
    teardown();
}

TEST(bares_own_queues_its_passes_and_keeps_its_state) {
    setup();
    BareDenoiseGuides g = { 0 };
    bare_denoise_guides(&g, 64, 48);
    frame();
    BareImage out = denoise_here(g);
    CHECK(out != 0 && log_count == 0);
    CHECK(bare_image_size(out).x == 64 && bare_image_size(out).y == 48);
    const BareDrawList *l = frame();
    CHECK(count_ops(l, BARE_GPU_SHADER_CREATE) == 5);
    CHECK(count_ops(l, BARE_GPU_PASS) == 6);
    CHECK(count_ops(l, BARE_GPU_IMAGE_CREATE) == 26);   /* 25 of its own + the blue noise */
    const BareGpuPass *pre = nth_pass(l, 0), *resolve = nth_pass(l, 5);
    CHECK(pre->inputs[0] == g.diffuse && pre->inputs[1] == g.specular && pre->inputs[2] == g.surface &&
          pre->inputs[3] == g.depth_motion);
    CHECK(nth_pass(l, 1)->inputs[4] == g.reflection_motion);   /* specular follows its reflection */
    CHECK(resolve->target == out && resolve->inputs[2] == g.albedo && resolve->inputs[3] == g.emission);
    /* the post-blur writes the history the next frame's temporal pass reads */
    BareImage history = nth_pass(l, 4)->target, spec_history = nth_pass(l, 4)->extra_targets[0];
    CHECK(resolve->inputs[0] == history && resolve->inputs[1] == spec_history);
    float reset = ((const float *)pre->params)[6];
    CHECK(reset == 1.0f);   /* the first frame has no history */

    BareImage out2 = denoise_here(g);
    l = frame();
    CHECK(out2 != out && log_count == 0);   /* two results, alternating */
    CHECK(count_ops(l, BARE_GPU_IMAGE_CREATE) == 0 && count_ops(l, BARE_GPU_PASS) == 6);
    CHECK(nth_pass(l, 1)->inputs[7] == history && nth_pass(l, 1)->inputs[8] == spec_history);   /* last frame's */
    CHECK(((const float *)nth_pass(l, 0)->params)[6] == 0.0f);
    CHECK(((const float *)nth_pass(l, 0)->params)[4] == 1.0f);   /* frame 1 */
    CHECK(denoise_here(g) == out);
    frame();
    teardown();
}

TEST(resized_guides_rebuild_it) {
    setup();
    BareDenoiseGuides g = { 0 };
    bare_denoise_guides(&g, 64, 48);
    denoise_here(g);
    frame();
    bare_denoise_guides(&g, 80, 40);
    BareImage out = denoise_here(g);
    const BareDrawList *l = frame();
    CHECK(bare_image_size(out).x == 80 && bare_image_size(out).y == 40);
    CHECK(count_ops(l, BARE_GPU_IMAGE_DESTROY) == 7 + 25 && count_ops(l, BARE_GPU_IMAGE_CREATE) == 7 + 25);
    CHECK(((const float *)nth_pass(l, 0)->params)[6] == 1.0f);   /* the history is gone */
    CHECK(log_count == 0);
    teardown();
}

TEST(an_unused_call_site_is_freed) {
    setup();
    BareDenoiseGuides g = { 0 };
    bare_denoise_guides(&g, 16, 16);
    denoise_here(g);
    frame();
    CHECK(ctx->denoise_count == 1);
    const BareDrawList *l = frame();   /* not called this frame */
    CHECK(ctx->denoise_count == 0);
    l = frame();
    CHECK(count_ops(l, BARE_GPU_IMAGE_DESTROY) == 25);
    /* two pictures in one frame: an id each */
    bare_denoise(.id = BARE_ID("left"), .guides = g);
    bare_denoise(.id = BARE_ID("right"), .guides = g);
    frame();
    CHECK(ctx->denoise_count == 2 && log_count == 0);
    teardown();
}

/* A denoiser of the app's own. */
typedef struct Mine { int runs, frees, last_frame; float strength; BareImage out; void *seen_state; } Mine;

static BareImage mine_run(void *user, void **state, const BareDenoiseInput *in) {
    Mine *m = user;
    if (!*state) *state = &m->frees;   /* any pointer: the app's */
    m->seen_state = *state;
    m->runs++;
    m->last_frame = (int)in->frame;
    m->strength = in->strength;
    return m->out;
}

static void mine_free(void *user, void *state) {
    Mine *m = user;
    if (state == &m->frees) m->frees++;
}

TEST(a_denoiser_of_your_own) {
    setup();
    BareDenoiseGuides g = { 0 };
    bare_denoise_guides(&g, 16, 16);
    Mine m = { 0 };
    m.out = bare_canvas(.width = 16, .height = 16);
    BareDenoiser mine = { "mine", &m, mine_run, mine_free };
    for (int i = 0; i < 3; i++) {
        CHECK(bare_denoise(.guides = g, .denoiser = &mine, .strength = 2) == m.out);
        frame();
    }
    CHECK(m.runs == 3 && m.last_frame == 2 && m.strength == 2.0f && m.seen_state == &m.frees);
    CHECK(count_ops(frame(), BARE_GPU_PASS) == 0 && m.frees == 1);   /* unused for a frame: freed */
    bare_denoise(.guides = g, .denoiser = &mine);
    CHECK(m.last_frame == 0 && m.strength == 1.0f);   /* a fresh state */
    teardown();
    CHECK(m.frees == 2);   /* the context ended */
}

TEST(it_upsamples_to_a_larger_picture) {
    setup();
    BareDenoiseGuides g = { 0 };
    bare_denoise_guides(&g, 32, 20);
    BareImage out = denoise_sized(g, 64, 40, 0.25f, -0.25f);
    const BareDrawList *l = frame();
    CHECK(out != 0 && log_count == 0);
    CHECK(bare_image_size(out).x == 64 && bare_image_size(out).y == 40);
    const BareGpuPass *resolve = nth_pass(l, 5), *temporal = nth_pass(l, 1);
    CHECK(resolve->target == out && bare_image_size(temporal->target).x == 32);   /* the rest at the guides' size */
    const float *pr = resolve->params;   /* size, frame, pass, picture */
    CHECK(pr[12] == 64 && pr[13] == 40 && pr[14] == 0.25f && pr[15] == -0.25f);
    denoise_sized(g, 64, 40, 0, 0);
    CHECK(count_ops(frame(), BARE_GPU_IMAGE_CREATE) == 0);
    denoise_sized(g, 0, 0, 0, 0);   /* back to the guides' size: remade */
    l = frame();
    CHECK(count_ops(l, BARE_GPU_IMAGE_DESTROY) == 25 && ((const float *)nth_pass(l, 0)->params)[6] == 1.0f);
    CHECK(log_count == 0);
    teardown();
}

TEST(the_jitter_covers_the_pixel) {
    float sx = 0, sy = 0;
    for (uint32_t i = 0; i < 16; i++) {
        BareVec2 j = bare_denoise_jitter(i);
        CHECK(j.x >= -0.5f && j.x < 0.5f && j.y >= -0.5f && j.y < 0.5f);
        BareVec2 k = bare_denoise_jitter(i + 16);
        CHECK(j.x == k.x && j.y == k.y);   /* cycles every 16 */
        for (uint32_t m = 0; m < i; m++) CHECK(bare_denoise_jitter(m).x != j.x || bare_denoise_jitter(m).y != j.y);
        sx += j.x, sy += j.y;
    }
    CHECK(fabsf(sx / 16) < 0.05f && fabsf(sy / 16) < 0.05f);   /* centred */
}

TEST(mistakes_are_reported) {
    setup();
    BareDenoiseGuides g = { 0 };
    bare_denoise_guides(&g, 16, 16);
    BareDenoiseGuides missing = g;
    missing.albedo = 0;
    CHECK(bare_denoise(.guides = missing) == 0);
    CHECK(strstr(last_log, "albedo") && strstr(last_log, "test_denoise.c"));
    BareDenoiseGuides mixed = g;
    mixed.emission = bare_canvas(.width = 8, .height = 16);
    CHECK(bare_denoise(.guides = mixed) == 0);
    CHECK(strstr(last_log, "must match"));
    CHECK(bare_denoise(.guides = g, .strength = -1) == 0);
    CHECK(strstr(last_log, "strength"));
    BareDenoiser empty = { 0 };
    CHECK(bare_denoise(.guides = g, .denoiser = &empty) == 0);
    CHECK(strstr(last_log, "run"));
    CHECK(bare_denoise(.guides = g, .width = 8, .height = 16) == 0);   /* smaller than the guides */
    CHECK(strstr(last_log, "4 times"));
    BareImage first = denoise_here(g);
    CHECK(denoise_here(g) == first);   /* twice in a frame: logged, last result */
    CHECK(strstr(last_log, "twice"));
    CHECK(log_count == 6);
    frame();
    teardown();
}

int main(void) {
    RUN(guides_are_seven_canvases);
    RUN(bares_own_queues_its_passes_and_keeps_its_state);
    RUN(resized_guides_rebuild_it);
    RUN(an_unused_call_site_is_freed);
    RUN(a_denoiser_of_your_own);
    RUN(it_upsamples_to_a_larger_picture);
    RUN(the_jitter_covers_the_pixel);
    RUN(mistakes_are_reported);
    return test_report();
}
