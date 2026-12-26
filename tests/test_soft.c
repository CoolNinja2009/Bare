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

int main(void) {
    RUN(rects_have_their_pixels);
    RUN(glass_changes_only_its_own_area);
    RUN(threads_make_the_same_picture_each_time);
    return test_report();
}
