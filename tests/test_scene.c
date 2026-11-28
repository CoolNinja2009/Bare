/* Ray tracing scenes, headless: what bare_scene and passes with a .scene queue. */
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

static const float quad[] = { 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 };
static const uint32_t quad_indices[] = { 0, 1, 2, 0, 2, 3 };
static const float quad_normals[] = { 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1 };
static const float tri[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };

static const unsigned char fake_spirv[4] = { 3, 2, 35, 7 };
static const BareShaderCode tracer = { .spirv = fake_spirv, .spirv_size = 4 };

TEST(meshes_are_copied_with_their_arrays) {
    setup();
    float positions[12], normals[12];
    uint32_t indices[6];
    memcpy(positions, quad, sizeof quad);
    memcpy(normals, quad_normals, sizeof quad_normals);
    memcpy(indices, quad_indices, sizeof quad_indices);
    BareMesh meshes[2] = {
        { .positions = positions, .vertex_count = 4, .indices = indices, .index_count = 6, .normals = normals },
        { .positions = tri, .vertex_count = 3, .transform = { 2, 0, 0, 5, 0, 2, 0, 6, 0, 0, 2, 7 } },
    };
    BareScene s = bare_scene(meshes, 2);
    CHECK(s == 1);
    memset(positions, 0, sizeof positions);   /* the app's arrays can go at once */
    memset(indices, 0, sizeof indices);
    meshes[0].vertex_count = 99;
    const BareDrawList *l = frame();
    CHECK(l->op_count == 1);
    CHECK(l->ops[0].kind == BARE_GPU_SCENE_CREATE);
    const BareGpuScene *g = &l->ops[0].as.scene;
    CHECK(g->id == s && g->mesh_count == 2);
    const BareMesh *m = g->meshes;
    CHECK(m[0].vertex_count == 4 && m[0].index_count == 6);
    CHECK(m[0].positions != positions && !memcmp(m[0].positions, quad, sizeof quad));
    CHECK(!memcmp(m[0].indices, quad_indices, sizeof quad_indices));
    CHECK(!memcmp(m[0].normals, quad_normals, sizeof quad_normals));
    CHECK(m[1].indices == NULL && m[1].normals == NULL && !memcmp(m[1].positions, tri, sizeof tri));
    /* all-zero transform: identity; others kept */
    CHECK(m[0].transform[0] == 1 && m[0].transform[5] == 1 && m[0].transform[10] == 1 && m[0].transform[3] == 0);
    CHECK(m[1].transform[0] == 2 && m[1].transform[3] == 5 && m[1].transform[11] == 7);
    CHECK(log_count == 0);
    CHECK(frame()->op_count == 0);
    teardown();
}

TEST(moves_and_frees_queue_in_order) {
    setup();
    BareMesh mesh = { .positions = tri, .vertex_count = 3 };
    BareScene s = bare_scene(&mesh, 1);
    frame();
    const float t[12] = { 1, 0, 0, 3, 0, 1, 0, 0, 0, 0, 1, 0 };
    bare_scene_move(s, 0, t);
    bare_scene_move(s, 0, NULL);
    bare_scene_free(s);
    const BareDrawList *l = frame();
    CHECK(l->op_count == 3);
    CHECK(l->ops[0].kind == BARE_GPU_SCENE_MOVE && l->ops[0].as.scene.id == s && l->ops[0].as.scene.mesh == 0);
    CHECK(l->ops[0].as.scene.transform[3] == 3);
    CHECK(l->ops[1].kind == BARE_GPU_SCENE_MOVE && l->ops[1].as.scene.transform[0] == 1 &&
          l->ops[1].as.scene.transform[3] == 0);
    CHECK(l->ops[2].kind == BARE_GPU_SCENE_DESTROY && l->ops[2].as.scene.id == s);
    CHECK(log_count == 0);
    CHECK(bare_scene(&mesh, 1) == s);   /* the id is reused */
    teardown();
}

TEST(passes_and_draws_carry_the_scene) {
    setup();
    BareMesh mesh = { .positions = tri, .vertex_count = 3 };
    BareScene s = bare_scene(&mesh, 1);
    BareImage c = bare_canvas(.width = 8, .height = 8);
    BareShader sh = bare_shader(&tracer);
    bare_pass(.target = c, .shader = sh, .scene = s);
    bare_pass(.target = c, .shader = sh);
    const BareDrawList *l = frame();
    CHECK(l->op_count == 5);
    CHECK(l->ops[3].kind == BARE_GPU_PASS && l->ops[3].as.pass.scene == s);
    CHECK(l->ops[4].kind == BARE_GPU_PASS && l->ops[4].as.pass.scene == 0);
    bare_scene_free(s);
    bare_pass(.target = c, .shader = sh, .scene = s);   /* freed: logged, skipped */
    CHECK(log_count == 1 && strstr(last_log, ".scene") != NULL);
    l = frame();
    CHECK(l->op_count == 1 && l->ops[0].kind == BARE_GPU_SCENE_DESTROY);
    teardown();
}

TEST(mistakes_are_reported_and_nothing_queued) {
    setup();
    float nan_t[12] = { 0 };
    nan_t[0] = NAN;
    uint32_t bad[3] = { 0, 1, 3 };
    BareMesh cases[] = {
        { .positions = NULL, .vertex_count = 3 },
        { .positions = tri, .vertex_count = 0 },
        { .positions = tri, .vertex_count = 2 },                              /* not whole triangles */
        { .positions = tri, .vertex_count = 3, .indices = bad, .index_count = 2 },
        { .positions = tri, .vertex_count = 3, .indices = bad, .index_count = 3 },   /* index 3 of 3 vertices */
        { .positions = tri, .vertex_count = 3, .transform = { 0 } },
    };
    memcpy(cases[5].transform, nan_t, sizeof nan_t);
    for (int i = 0; i < (int)(sizeof cases / sizeof cases[0]); i++) {
        log_count = 0;
        CHECK(bare_scene(&cases[i], 1) == 0);
        CHECK(log_count == 1);
    }
    CHECK(strstr(last_log, "transform") != NULL);
    log_count = 0;
    CHECK(bare_scene(NULL, 1) == 0 && bare_scene(cases, 0) == 0);
    CHECK(log_count == 2);
    bare_scene_move(7, 0, NULL);
    bare_scene_free(7);
    CHECK(log_count == 4);
    BareMesh ok = { .positions = tri, .vertex_count = 3 };
    BareScene s = bare_scene(&ok, 1);
    CHECK(s == 1);   /* failures took no ids */
    bare_scene_move(s, 1, NULL);   /* only mesh 0 */
    CHECK(log_count == 5);
    const BareDrawList *l = frame();
    CHECK(l->op_count == 1 && l->ops[0].kind == BARE_GPU_SCENE_CREATE);
    teardown();
}

TEST(nothing_without_a_context) {
    BareMesh ok = { .positions = tri, .vertex_count = 3 };
    CHECK(bare_scene(&ok, 1) == 0);
    bare_scene_move(1, 0, NULL);
    bare_scene_free(1);
}

int main(void) {
    RUN(meshes_are_copied_with_their_arrays);
    RUN(moves_and_frees_queue_in_order);
    RUN(passes_and_draws_carry_the_scene);
    RUN(mistakes_are_reported_and_nothing_queued);
    RUN(nothing_without_a_context);
    return test_report();
}
