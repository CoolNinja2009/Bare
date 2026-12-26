/* Contexts that share their resources (several windows), headless. */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include <string.h>

static BareContext *a, *b;

static void setup(void) {
    a = bare_ctx_create(NULL);
    b = bare_ctx_create_shared(a);
    bare_ctx_make_current(a);
}
static void teardown(void) {
    bare_ctx_destroy(a);
    bare_ctx_destroy(b);
    a = b = NULL;
}

static const BareDrawList *frame(BareContext *ctx, const char *text) {
    bare_ctx_make_current(ctx);
    bare_ctx_begin(ctx, 400, 300, 1.0f, 0.0);
    if (text) bare_text(text);
    return bare_ctx_end(ctx, NULL);
}

static const unsigned char px[4] = { 1, 2, 3, 4 };

TEST(an_image_made_in_one_window_works_in_the_other) {
    setup();
    BareImage im = bare_image_from_pixels(1, 1, px);
    bare_ctx_make_current(b);
    CHECK(bare_image_size(im).x == 1);
    BareImage two = bare_image_from_pixels(1, 1, px);
    CHECK(two != im);   /* the renderer's tables are indexed by id: they must never meet */
    teardown();
}

TEST(work_queued_by_one_window_goes_out_with_the_next_frame_of_any_in_order) {
    setup();
    BareImage first = bare_image_from_pixels(1, 1, px);
    bare_ctx_make_current(b);
    BareImage second = bare_image_from_pixels(1, 1, px);
    const BareDrawList *l = frame(b, NULL);
    CHECK(l->op_count == 4);
    CHECK(l->ops[0].kind == BARE_GPU_IMAGE_CREATE && l->ops[0].as.image.id == first);
    CHECK(l->ops[1].kind == BARE_GPU_IMAGE_UPLOAD && !memcmp(l->ops[1].as.image.pixels, px, 4));
    CHECK(l->ops[2].kind == BARE_GPU_IMAGE_CREATE && l->ops[2].as.image.id == second);
    l = frame(a, NULL);
    CHECK(l->op_count == 0);   /* once, not once a window */
    teardown();
}

TEST(glyphs_are_rasterized_once_for_all_windows) {
    setup();
    const BareDrawList *l = frame(a, "Hello");
    CHECK(l->upload_count == 1);
    int n = a->shared->raster_count;
    CHECK(n > 0);
    l = frame(b, "Hello");
    CHECK(a->shared->raster_count == n);
    CHECK(l->upload_count == 0);
    CHECK(l->cmd_count > 0);
    teardown();
}

TEST(an_atlas_that_starts_over_in_one_window_is_redrawn_right_in_the_other) {
    setup();
    frame(a, "Hello");
    a->shared->atlas_full = true;   /* as when it fills up */
    const BareDrawList *l = frame(b, "World");
    CHECK(!a->shared->atlas_full && l->upload_count == 1);
    int n = a->shared->raster_count;
    l = frame(a, "Hello");          /* its glyphs went with the old atlas: made again, not looked up wrong */
    CHECK(a->shared->raster_count > n && l->upload_count == 1);
    teardown();
}

TEST(the_theme_is_the_apps_and_input_is_the_windows) {
    setup();
    bare_set_theme(bare_theme_light());
    bare_ctx_make_current(b);
    CHECK(!memcmp(&bare_theme()->background, &bare_theme_light()->background, sizeof(BareColor)));
    BareEvent e;
    memset(&e, 0, sizeof e);
    e.kind = BARE_EVENT_KEY;
    e.as.key.key = BARE_KEY_A;
    e.as.key.down = true;
    bare_ctx_event(b, &e);
    CHECK(bare_key_down(BARE_KEY_A));
    bare_ctx_make_current(a);
    CHECK(!bare_key_down(BARE_KEY_A));
    teardown();
}

TEST(input_asks_for_a_follow_up_and_an_idle_frame_does_not) {
    setup();
    frame(b, NULL);
    CHECK(!bare_ctx_follow_up(b));
    BareEvent e;
    memset(&e, 0, sizeof e);
    e.kind = BARE_EVENT_KEY;
    e.as.key.key = BARE_KEY_ENTER;
    e.as.key.down = true;
    bare_ctx_event(b, &e);
    frame(b, NULL);
    CHECK(bare_ctx_follow_up(b) && !bare_ctx_follow_up(a));
    frame(b, NULL);
    CHECK(!bare_ctx_follow_up(b));
    teardown();
}

TEST(resources_outlive_the_window_that_made_them) {
    setup();
    BareImage im = bare_image_from_pixels(1, 1, px);
    bare_ctx_destroy(a);
    a = NULL;
    bare_ctx_make_current(b);
    CHECK(bare_image_size(im).x == 1);
    const BareDrawList *l = frame(b, "Hello");
    CHECK(l->op_count == 2 && l->cmd_count > 0);
    teardown();
}

int main(void) {
    RUN(an_image_made_in_one_window_works_in_the_other);
    RUN(work_queued_by_one_window_goes_out_with_the_next_frame_of_any_in_order);
    RUN(glyphs_are_rasterized_once_for_all_windows);
    RUN(an_atlas_that_starts_over_in_one_window_is_redrawn_right_in_the_other);
    RUN(the_theme_is_the_apps_and_input_is_the_windows);
    RUN(input_asks_for_a_follow_up_and_an_idle_frame_does_not);
    RUN(resources_outlive_the_window_that_made_them);
    return test_report();
}
