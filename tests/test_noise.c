/* test_noise.c: bare_blue_noise's void-and-cluster patterns are blue: every
 * rank used equally, points of any threshold spread out, little energy at
 * low frequencies (compared with what white noise would have). */
#include "bare_test.h"
#include "bare.h"
#include "internal.h"
#include <math.h>
#include <string.h>

#define N 64

static uint8_t px[N * N * 4];
static BareAllocator heap;

static int at(int c, int x, int y) { return px[(((y + N) % N) * N + (x + N) % N) * 4 + c]; }

TEST(each_channel_uses_every_value_equally) {
    heap = bare__default_allocator();
    CHECK(bare__blue_noise(&heap, px));
    for (int c = 0; c < 4; c++) {
        int hist[256] = { 0 };
        for (int i = 0; i < N * N; i++) hist[px[i * 4 + c]]++;
        int bad = 0;
        for (int v = 0; v < 256; v++) bad += hist[v] != 16;
        CHECK(bad == 0);
    }
}

TEST(the_darkest_tenth_almost_never_touches) {
    for (int c = 0; c < 4; c++) {
        int touching = 0;
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                if (at(c, x, y) >= 26) continue;   /* about the darkest 10% */
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if ((dx || dy) && at(c, x + dx, y + dy) < 26) touching++;
            }
        CHECK(touching <= 8);   /* pairs counted twice; white noise at 10% gives ~600 */
    }
}

/* Variance of 4x4 block means: white noise keeps 1/16 of the per-pixel
 * variance there; blue noise, with little low-frequency energy, far less. */
TEST(low_frequencies_are_quiet) {
    for (int c = 0; c < 4; c++) {
        double var = 0, n = 0;
        for (int by = 0; by < N; by += 4)
            for (int bx = 0; bx < N; bx += 4) {
                double m = 0;
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 4; x++) m += (at(c, bx + x, by + y) + 0.5) / 256.0;
                m = m / 16 - 0.5;
                var += m * m;
                n++;
            }
        var /= n;
        double white = (1.0 / 12) / 16;
        CHECK(var < white * 0.25);
    }
}

TEST(channels_are_independent) {
    double sxy = 0;
    for (int i = 0; i < N * N; i++) sxy += (px[i * 4] / 255.0 - 0.5) * (px[i * 4 + 1] / 255.0 - 0.5);
    double corr = sxy / (N * N) / (1.0 / 12);
    CHECK(fabs(corr) < 0.1);
}

TEST(made_once_per_context) {
    BareContext *ctx = bare_ctx_create(NULL);
    bare_ctx_make_current(ctx);
    BareImage a = bare_blue_noise(), b = bare_blue_noise();
    CHECK(a != 0 && a == b);
    CHECK(bare_image_size(a).x == 64);
    bare_ctx_begin(ctx, 100, 100, 1, 0);
    const BareDrawList *l = bare_ctx_end(ctx, NULL);
    CHECK(l->op_count == 2 && l->ops[1].kind == BARE_GPU_IMAGE_UPLOAD && l->ops[0].as.image.repeat);
    bare_ctx_destroy(ctx);
}

int main(void) {
    RUN(each_channel_uses_every_value_equally);
    RUN(the_darkest_tenth_almost_never_touches);
    RUN(low_frequencies_are_quiet);
    RUN(channels_are_independent);
    RUN(made_once_per_context);
    return test_report();
}
