/* bare.h outside C11 mode (tests/CMakeLists.txt builds this file as C99): sliders take a float, as they always did. */
#include "bare_test.h"
#include "bare.h"
#include "bare/bare_core.h"

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#error "this file has to be built without C11"
#endif

TEST(a_slider_without_generic) {
    BareContext *ctx = bare_ctx_create(NULL);
    bare_ctx_make_current(ctx);
    float f = 500, *p = &f;
    int n = 3;
    bare_ctx_begin(ctx, 800, 600, 1.0f, 0.0);
    CHECK(bare_slider(p, 0, 100, .width = 200, .label = "Volume") && f == 100);
    CHECK(!bare_slider(&f, 0, 100));
    CHECK(!bare_slider_int_(&n, 0, 10, &(BareBox){ .width = 200 }, __FILE__, __LINE__) && n == 3);
    bare_ctx_end(ctx, NULL);
    bare_ctx_destroy(ctx);
}

int main(void) {
    RUN(a_slider_without_generic);
    return test_report();
}
