/* bluenoise.c: a blue-noise texture for sampling (bare_blue_noise).
 *
 * Ulichney's void-and-cluster: a pattern's energy at a pixel is the sum of a
 * Gaussian of its toroidal distance to every set pixel; points move from the
 * tightest cluster (highest energy) to the largest void (lowest) until the
 * pattern is even, then every pixel is ranked by removing clusters (down from
 * the initial pattern) and filling voids (up from it). Thresholding the ranks
 * anywhere gives evenly spread points, so per-pixel sampling error comes out
 * high-frequency, which a denoiser's blur removes far better than white noise.
 * (Filling the second half's voids is the same as the usual "tightest cluster
 * of zeros": a zero's zero-energy is a constant minus its one-energy.)
 *
 * Made at run time, once, rather than shipped: nothing is vendored, and 64x64
 * takes milliseconds. Each channel is its own pattern from its own seed. */
#include "internal.h"
#include <math.h>
#include <string.h>

#define BN_SIZE 64
#define BN_N (BN_SIZE * BN_SIZE)
#define BN_R 6        /* kernel radius in pixels (exp(-36 / 4.5) ~ 3e-4: negligible) */

typedef struct VoidCluster {
    float    energy[BN_N];
    uint8_t  on[BN_N], initial[BN_N];
    uint16_t rank[BN_N];
    float   kernel[(2 * BN_R + 1) * (2 * BN_R + 1)];
} VoidCluster;

static void splat(VoidCluster *v, int i, float sign) {
    int x = i % BN_SIZE, y = i / BN_SIZE;
    for (int dy = -BN_R; dy <= BN_R; dy++)
        for (int dx = -BN_R; dx <= BN_R; dx++) {
            int j = ((y + dy + BN_SIZE) % BN_SIZE) * BN_SIZE + (x + dx + BN_SIZE) % BN_SIZE;
            v->energy[j] += sign * v->kernel[(dy + BN_R) * (2 * BN_R + 1) + dx + BN_R];
        }
}

static void set(VoidCluster *v, int i, bool on) {
    if (v->on[i] == on) return;
    v->on[i] = on;
    splat(v, i, on ? 1.0f : -1.0f);
}

/* The set pixel with the most energy, or the unset one with the least. */
static int extreme(const VoidCluster *v, bool cluster) {
    int best = -1;
    for (int i = 0; i < BN_N; i++) {
        if (v->on[i] != cluster) continue;
        if (best < 0 || (cluster ? v->energy[i] > v->energy[best] : v->energy[i] < v->energy[best])) best = i;
    }
    return best;
}

static uint32_t next(uint32_t *s) {   /* xorshift32: deterministic across platforms */
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

/* Ranks 0..BN_N-1 of one pattern, as bytes (rank * 256 / BN_N), every
 * `stride` bytes of out. */
static void void_and_cluster(VoidCluster *v, uint32_t seed, uint8_t *out, int stride) {
    memset(v->energy, 0, sizeof v->energy);
    memset(v->on, 0, sizeof v->on);
    for (int dy = -BN_R; dy <= BN_R; dy++)
        for (int dx = -BN_R; dx <= BN_R; dx++)
            v->kernel[(dy + BN_R) * (2 * BN_R + 1) + dx + BN_R] = expf(-(float)(dx * dx + dy * dy) / (2 * 1.5f * 1.5f));

    /* An initial pattern of a tenth of the pixels, then made even. */
    int ones = BN_N / 10;
    for (int placed = 0; placed < ones;) {
        int i = (int)(next(&seed) % BN_N);
        if (!v->on[i]) set(v, i, true), placed++;
    }
    for (int guard = 0; guard < BN_N; guard++) {
        int c = extreme(v, true);
        set(v, c, false);
        int g = extreme(v, false);
        set(v, g, true);
        if (g == c) break;
    }
    memcpy(v->initial, v->on, sizeof v->initial);

    /* Down: remove clusters, ranking ones-1 .. 0. */
    for (int r = ones - 1; r >= 0; r--) {
        int c = extreme(v, true);
        set(v, c, false);
        v->rank[c] = (uint16_t)r;
    }
    /* Up: back to the initial pattern, then fill voids, ranking ones .. BN_N-1. */
    for (int i = 0; i < BN_N; i++)
        if (v->initial[i]) set(v, i, true);
    for (int r = ones; r < BN_N; r++) {
        int g = extreme(v, false);
        set(v, g, true);
        v->rank[g] = (uint16_t)r;
    }
    for (int i = 0; i < BN_N; i++) out[i * stride] = (uint8_t)(v->rank[i] * 256 / BN_N);
}

bool bare__blue_noise(const BareAllocator *a, uint8_t *rgba) {
    static const uint32_t seeds[4] = { 0x9e3779b9u, 0x85ebca6bu, 0xc2b2ae35u, 0x27d4eb2fu };
    VoidCluster *v = bare__alloc(a, sizeof *v);
    if (!v) return false;
    for (int c = 0; c < 4; c++) void_and_cluster(v, seeds[c], rgba + c, 4);
    bare__free(a, v, sizeof *v);
    return true;
}

BareImage bare_blue_noise(void) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) {
        bare__log(NULL, "bare_blue_noise called before bare_window");
        return 0;
    }
    if (ctx->shared->blue_noise && bare__image(ctx, ctx->shared->blue_noise)) return ctx->shared->blue_noise;
    uint8_t *px = bare__alloc(&ctx->alloc, BN_N * 4);
    if (!px) return 0;
    ctx->shared->blue_noise = 0;
    if (bare__blue_noise(&ctx->alloc, px))
        ctx->shared->blue_noise = bare_texture(.width = BN_SIZE, .height = BN_SIZE, .rgba8 = px, .nearest = true, .repeat = true);
    bare__free(&ctx->alloc, px, BN_N * 4);
    return ctx->shared->blue_noise;
}
