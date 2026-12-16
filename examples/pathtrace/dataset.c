/* dataset.c: training data for a learned denoiser (docs/DENOISER.md §9).
 *
 * A seed picks a variation of the room and a camera path (shot_*); the dump
 * writes what the trace made each frame, read back with bare_canvas_read, as
 * raw files a training script loads with numpy. One room in many colours,
 * materials and placements is not "any scene", but it keeps a network from
 * learning one picture by heart. */
#include "pathtrace.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ---- the shot ----------------------------------------------------------------------- */

static uint64_t rng;

static float rnd(void) {   /* splitmix64: the same numbers for a seed on every compiler */
    uint64_t z = (rng += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return (float)(z >> 40) * (1.0f / 16777216.0f);
}

static float range(float a, float b) { return a + (b - a) * rnd(); }
static float log_range(float a, float b) { return a * powf(b / a, rnd()); }

static void hsv(float h, float s, float v, float *out) {
    for (int c = 0; c < 3; c++) {
        float k = fmodf((c == 0 ? 5.0f : c == 1 ? 3.0f : 1.0f) + h * 6.0f, 6.0f);
        out[c] = v - v * s * fmaxf(0.0f, fminf(fminf(k, 4.0f - k), 1.0f));
    }
}

static void set_material(Params *p, int mesh, int kind, float r, float g, float b, float roughness) {
    p->albedo[mesh][0] = r, p->albedo[mesh][1] = g, p->albedo[mesh][2] = b, p->albedo[mesh][3] = (float)kind;
    p->emission[mesh][0] = p->emission[mesh][1] = p->emission[mesh][2] = 0;
    p->emission[mesh][3] = roughness;
}

static void metal_colour(float *c) {   /* gold, copper, silver, or a tinted one */
    static const float metals[4][3] = { { 1.0f, 0.71f, 0.29f }, { 0.95f, 0.64f, 0.54f }, { 0.95f, 0.93f, 0.88f },
                                        { 0.56f, 0.57f, 0.58f } };
    int i = (int)(rnd() * 5);
    if (i < 4) memcpy(c, metals[i], sizeof metals[i]);
    else hsv(rnd(), range(0.2f, 0.6f), range(0.6f, 0.95f), c);
}

static float wave(const float w[4], float t) { return w[0] + w[1] * sinf(w[2] * t + w[3]); }

/* Whether the camera stays clear of the walls (while it's inside the room), the box (and the head on it),
 * the sphere and the plants for the first two seconds of the shot. at: where the box, the sphere and
 * the plants stand. */
static bool camera_clear(const Shot *s, float at[4][2]) {
    for (int f = 0; f <= 120; f++) {
        Camera c = shot_camera(s, (float)f / 60.0f);
        float x = c.pos[0], y = c.pos[1], z = c.pos[2];
        if (y < 0.05f || y > 1.95f || z < -0.95f || (z < 1.0f && fabsf(x) > 0.95f)) return false;
        float top = 1.15f + (s->head ? 2.2f * PT_HEAD_RADIUS : 0) + 0.06f;
        if (y < top && hypotf(x - at[0][0], z - at[0][1]) < 0.45f) return false;
        if (hypotf(hypotf(x - at[1][0], z - at[1][1]), y - 0.36f) < 0.43f) return false;
        for (int k = 0; k < 2; k++)
            if (s->plant[k] && y < 0.85f && hypotf(x - at[2 + k][0], z - at[2 + k][1]) < 0.25f) return false;
    }
    return true;
}

void shot_make(Shot *s, int seed, Params *p, BareScene scene) {
    rng = 0x5EEDull * 1000003u + (uint64_t)seed;
    memset(s, 0, sizeof *s);
    s->seed = seed;
    float c[3];

    /* Floor, ceiling and back wall: off-white in one tint; the side walls: two colours. */
    float hue = rnd(), sat = range(0.0f, 0.15f);
    hsv(hue, sat, range(0.45f, 0.8f), c);
    int floor_coat = rnd() < 0.6f;
    set_material(p, 0, floor_coat ? 3 : 0, c[0], c[1], c[2], floor_coat ? range(0.03f, 0.35f) : 0);
    hsv(hue, sat, range(0.45f, 0.8f), c);
    set_material(p, 1, 0, c[0], c[1], c[2], 0);
    hsv(hue, sat, range(0.45f, 0.8f), c);
    set_material(p, 2, 0, c[0], c[1], c[2], 0);
    for (int k = 3; k <= 4; k++) {
        hsv(rnd(), range(0.3f, 0.9f), range(0.3f, 0.7f), c);
        set_material(p, k, 0, c[0], c[1], c[2], 0);
    }

    /* The light: warm to cool, dimmer or brighter. */
    float warm = rnd(), power = range(0.4f, 1.6f);
    set_material(p, LIGHT, 0, 0, 0, 0, 0);
    p->emission[LIGHT][0] = (17.0f + (10.0f - 17.0f) * warm) * power;
    p->emission[LIGHT][1] = (12.0f + (12.5f - 12.0f) * warm) * power;
    p->emission[LIGHT][2] = (4.0f + (16.0f - 4.0f) * warm) * power;
    /* Its size and place on the ceiling (the mesh is 0.6 m square at the middle; scaled and moved). */
    float lsx = range(0.5f, 1.7f), lsz = range(0.5f, 1.7f);
    float ltx = range(-1, 1) * (0.97f - 0.3f * lsx), ltz = range(-1, 1) * (0.97f - 0.3f * lsz);
    float lt[12] = { lsx, 0, 0, ltx, 0, 1, 0, 0, 0, 0, lsz, ltz };
    bare_scene_move(scene, LIGHT, lt);
    for (int k = 0; k < 3; k++) p->emission[LIGHT][k] *= sqrtf(1.0f / (lsx * lsz));   /* about as much light */
    float lc[4] = { -0.3f * lsx + ltx, 1.985f, -0.3f * lsz + ltz, 0 }, lu[4] = { 0.6f * lsx, 0, 0, 0 },
          lv[4] = { 0, 0, 0.6f * lsz, 0 };
    memcpy(p->light_corner, lc, sizeof lc), memcpy(p->light_u, lu, sizeof lu), memcpy(p->light_v, lv, sizeof lv);

    /* The box: matte mostly, sometimes coated or brushed metal. */
    float pick = rnd();
    if (pick < 0.6f) hsv(rnd(), range(0.0f, 0.7f), range(0.3f, 0.8f), c), set_material(p, BOX, 0, c[0], c[1], c[2], 0);
    else if (pick < 0.85f) hsv(rnd(), range(0.0f, 0.8f), range(0.2f, 0.7f), c),
                           set_material(p, BOX, 3, c[0], c[1], c[2], range(0.05f, 0.4f));
    else metal_colour(c), set_material(p, BOX, 1, c[0], c[1], c[2], range(0.1f, 0.5f));

    /* The big sphere: glass, metal, coated or matte. */
    pick = rnd();
    if (pick < 0.35f) set_material(p, SPHERE, 2, range(0.85f, 1.0f), range(0.85f, 1.0f), range(0.85f, 1.0f), 0);
    else if (pick < 0.6f) metal_colour(c), set_material(p, SPHERE, 1, c[0], c[1], c[2], range(0.02f, 0.4f));
    else if (pick < 0.8f) hsv(rnd(), range(0.2f, 0.9f), range(0.2f, 0.8f), c),
                          set_material(p, SPHERE, 3, c[0], c[1], c[2], range(0.03f, 0.3f));
    else hsv(rnd(), range(0.0f, 0.9f), range(0.3f, 0.85f), c), set_material(p, SPHERE, 0, c[0], c[1], c[2], 0);

    /* The ball: metal mostly; sometimes a lamp (a light nothing samples on purpose: its fireflies). */
    pick = rnd();
    if (pick < 0.12f) {
        hsv(rnd(), range(0.0f, 0.8f), 1.0f, c);
        float glow = log_range(1.5f, 12.0f);
        set_material(p, BALL, 0, 0, 0, 0, 0);
        for (int k = 0; k < 3; k++) p->emission[BALL][k] = c[k] * glow;
    } else if (pick < 0.7f) metal_colour(c), set_material(p, BALL, 1, c[0], c[1], c[2], range(0.03f, 0.5f));
    else hsv(rnd(), range(0.3f, 0.9f), range(0.4f, 0.9f), c), set_material(p, BALL, 3, c[0], c[1], c[2], range(0.05f, 0.3f));

    memset(p->shape, 0, sizeof p->shape);
    memset(p->albedo2, 0, sizeof p->albedo2);
    p->shape[SPHERE][0] = 0.36f, p->shape[BALL][0] = 0.17f;

    /* Patterns on some walls, the box and an opaque sphere: what the albedo carries and the light doesn't. */
    for (int k = 0; k <= SPHERE; k++) {
        if (k == LIGHT || rnd() >= 0.3f) continue;
        if (k == SPHERE && (p->albedo[k][3] == 1 || p->albedo[k][3] == 2)) continue;
        p->shape[k][1] = (float)(PATTERN_CHECKER + (int)(rnd() * 3));
        p->shape[k][2] = log_range(0.04f, 0.5f);
        hsv(rnd(), range(0.0f, 0.9f), range(0.1f, 0.9f), p->albedo2[k]);
    }

    /* Where things stand: the box, the sphere and two plants, apart; a head on the box half the time. */
    float at[4][2];
    const float apart[4] = { 0.42f, 0.38f, 0.3f, 0.3f };
    s->plant[0] = rnd() < 0.6f, s->plant[1] = rnd() < 0.35f, s->head = rnd() < 0.5f;
    for (int i = 0; i < 4; i++)
        for (int tries = 0; tries < 200; tries++) {
            at[i][0] = range(-0.72f, 0.72f), at[i][1] = range(-0.72f, 0.55f);
            bool ok = true;
            for (int j = 0; j < i; j++) {
                float dx = at[i][0] - at[j][0], dz = at[i][1] - at[j][1];
                if (sqrtf(dx * dx + dz * dz) < apart[i] + apart[j]) ok = false;
            }
            if (ok) break;
        }
    float t[12];
    pt_translate(t, at[0][0], 0, at[0][1], rnd() * 3.14159265f);
    bare_scene_move(scene, BOX, t);
    pt_translate(t, at[1][0], 0.36f, at[1][1], 0);
    bare_scene_move(scene, SPHERE, t);

    /* Foliage: green mostly, some autumn colours, a tint per leaf; light passes through the leaves. */
    for (int k = 0; k < 2; k++) {
        int mesh = k ? PLANT2 : PLANT;
        bool autumn = rnd() < 0.15f;
        hsv(autumn ? range(0.0f, 0.12f) : range(0.17f, 0.4f), range(0.4f, 0.9f), range(0.12f, 0.45f), c);
        set_material(p, mesh, 4, c[0], c[1], c[2], 0);
        p->shape[mesh][1] = PATTERN_TINTS, p->shape[mesh][2] = 20, p->shape[mesh][3] = range(0.25f, 0.9f);
        hsv(autumn ? range(0.0f, 0.15f) : range(0.15f, 0.45f), range(0.3f, 0.9f), range(0.08f, 0.45f), p->albedo2[mesh]);
        s->plant_at[k][0] = at[2 + k][0], s->plant_at[k][1] = at[2 + k][1], s->plant_at[k][2] = range(0, 6.2831853f);
        bool calm = rnd() < 0.3f;
        s->sway[k][0] = calm ? 0 : log_range(0.008f, 0.08f);
        s->sway[k][1] = log_range(0.7f, 4.0f), s->sway[k][2] = range(0, 6.2831853f), s->sway[k][3] = range(0, 0.8f);
        if (!s->plant[k]) pt_hide(scene, mesh);
    }

    /* Hair: black, browns, blonde, red, grey or dyed, a glossy coat over its colour, a tint per strand. */
    static const float hair_colours[6][3] = { { 0.02f, 0.015f, 0.012f }, { 0.07f, 0.04f, 0.022f },
                                              { 0.2f, 0.11f, 0.055f },   { 0.55f, 0.4f, 0.22f },
                                              { 0.33f, 0.09f, 0.035f },  { 0.42f, 0.41f, 0.4f } };
    int hc = (int)(rnd() * 7);
    if (hc < 6) memcpy(c, hair_colours[hc], sizeof c);
    else hsv(rnd(), range(0.5f, 0.9f), range(0.2f, 0.6f), c);
    set_material(p, HAIR, 3, c[0], c[1], c[2], range(0.12f, 0.4f));
    p->shape[HAIR][1] = PATTERN_TINTS, p->shape[HAIR][2] = (float)prop_hair_triangles(seed);
    for (int k = 0; k < 3; k++) p->albedo2[HAIR][k] = fminf(c[k] * range(0.6f, 1.5f), 0.9f);
    if (rnd() < 0.6f) hsv(range(0.02f, 0.09f), range(0.25f, 0.6f), range(0.25f, 0.8f), c),
                      set_material(p, HEAD, 0, c[0], c[1], c[2], 0);   /* skin */
    else hsv(rnd(), range(0.0f, 0.3f), range(0.5f, 0.85f), c),
         set_material(p, HEAD, 3, c[0], c[1], c[2], range(0.1f, 0.4f));   /* a mannequin */
    s->head_at[0] = at[0][0], s->head_at[1] = 1.15f + 0.92f * PT_HEAD_RADIUS, s->head_at[2] = at[0][1];
    bool head_still = rnd() < 0.25f;
    float turn[4] = { range(-0.9f, 0.9f), head_still ? 0 : range(0.1f, 0.8f), log_range(0.3f, 2.5f), range(0, 6.2831853f) };
    float nod[4] = { range(-0.1f, 0.15f), head_still ? 0 : range(0, 0.15f), log_range(0.3f, 2.5f), range(0, 6.2831853f) };
    memcpy(s->turn, turn, sizeof turn), memcpy(s->nod, nod, sizeof nod);
    if (!s->head) pt_hide(scene, HEAD), pt_hide(scene, HAIR);

    /* The camera: still in about a quarter of the shots, else swaying, panning or dollying, from a
     * slow drift to a fast pan (rates log-uniform over 0.2-3 rad/s: up to ~20 px a frame at 640 wide). */
    bool still = rnd() < 0.25f;
    /* A close-up of the hair or a plant in some shots: what they look like a pixel or two wide is the hard part. */
    int subject = -1;
    if (rnd() < 0.4f) {
        if (s->head && (rnd() < 0.6f || !(s->plant[0] || s->plant[1]))) subject = 2;
        else if (s->plant[0] || s->plant[1]) subject = s->plant[0] && (!s->plant[1] || rnd() < 0.5f) ? 0 : 1;
    }
    s->centre[0] = 0, s->centre[1] = 1, s->centre[2] = 0;
    if (subject == 2) memcpy(s->centre, s->head_at, sizeof s->centre);
    else if (subject >= 0) s->centre[0] = s->plant_at[subject][0], s->centre[1] = 0.35f, s->centre[2] = s->plant_at[subject][1];
    bool close = subject >= 0;
    /* Drawn again until its path (two seconds of it) stays in the room and out of everything in it. */
    for (int tries = 0; tries < 200; tries++) {
        float yaw[4] = { range(-0.4f, 0.4f) * (close ? 0.7f : 1), still ? 0 : range(0.05f, close ? 0.25f : 0.45f),
                         log_range(0.2f, 3.0f), range(0, 6.2831853f) };
        float pitch[4] = { close ? range(0.0f, 0.35f) : range(-0.1f, 0.4f), still ? 0 : range(0, close ? 0.12f : 0.2f),
                           log_range(0.2f, 3.0f), range(0, 6.2831853f) };
        float dist[4] = { close ? range(0.45f, 1.2f) : range(2.6f, 4.2f), still ? 0 : range(0, close ? 0.2f : 0.6f),
                          log_range(0.2f, 2.0f), range(0, 6.2831853f) };
        /* Turning the view while orbiting: what moves the middle of the picture (an orbit keeps it in place). */
        float pan_yaw[4] = { 0, still ? 0 : range(0, close ? 0.15f : 0.35f), log_range(0.2f, 3.0f), range(0, 6.2831853f) };
        float pan_pitch[4] = { 0, still ? 0 : range(0, close ? 0.08f : 0.15f), log_range(0.2f, 3.0f), range(0, 6.2831853f) };
        memcpy(s->yaw, yaw, sizeof yaw), memcpy(s->pitch, pitch, sizeof pitch), memcpy(s->dist, dist, sizeof dist);
        memcpy(s->pan_yaw, pan_yaw, sizeof pan_yaw), memcpy(s->pan_pitch, pan_pitch, sizeof pan_pitch);
        if (camera_clear(s, at)) break;
    }
    s->ball_rate = rnd() < 0.6f ? range(0.5f, 1.5f) : 0;
    s->ball_phase = range(0, 20);
}

Camera shot_camera(const Shot *s, float t) {
    float yaw = wave(s->yaw, t), pitch = wave(s->pitch, t), dist = wave(s->dist, t);
    Camera c = pt_orbit(yaw + wave(s->pan_yaw, t), pitch + wave(s->pan_pitch, t), dist);   /* where it looks */
    Camera at = pt_orbit(yaw, pitch, dist);                                                 /* where it is */
    for (int k = 0; k < 3; k++) c.pos[k] = at.pos[k] + s->centre[k] - (k == 1 ? 1.0f : 0.0f);
    return c;
}

void shot_animate(const Shot *s, BareScene scene, float t) {
    pt_place_ball(scene, s->ball_phase + s->ball_rate * t);
    float m[12];
    for (int k = 0; k < 2; k++) {   /* swaying about the base, with gusts */
        if (!s->plant[k]) continue;
        const float *w = s->sway[k];
        float gust = 1 + w[3] * sinf(0.37f * w[1] * t + 2 * w[2]);
        float pitch = w[0] * gust * sinf(w[1] * t + w[2]), roll = w[0] * gust * 0.7f * sinf(1.31f * w[1] * t + 3 * w[2]);
        pt_transform(m, s->plant_at[k][0], 0, s->plant_at[k][1], s->plant_at[k][2], pitch, roll);
        bare_scene_move(scene, k ? PLANT2 : PLANT, m);
    }
    if (s->head) {
        pt_transform(m, s->head_at[0], s->head_at[1], s->head_at[2], wave(s->turn, t), wave(s->nod, t), 0);
        bare_scene_move(scene, HEAD, m), bare_scene_move(scene, HAIR, m);
    }
}

/* ---- the dump ----------------------------------------------------------------------- */

enum { MAX_KINDS = 16, MAX_READS = 64 };

typedef struct Kind { const char *name; int width, height; BareFormat format; } Kind;
typedef struct Read { const char *name; int frame; } Read;

static struct {
    char  dir[512];
    int   seed, spp, width, height, frames, pending;
    bool  failed;
    FILE *info;
    Kind  kinds[MAX_KINDS];
    int   kind_count;
    Read  reads[MAX_READS];
    int   next_read;
} dump;

static const char *format_name(BareFormat f, int *channels, int *bytes) {
    switch (f) {
    case BARE_RGBA8: *channels = 4, *bytes = 1; return "rgba8";
    case BARE_RGBA16F: *channels = 4, *bytes = 2; return "rgba16f";
    case BARE_RG16F: *channels = 2, *bytes = 2; return "rg16f";
    case BARE_R16F: *channels = 1, *bytes = 2; return "r16f";
    case BARE_RGBA32F: *channels = 4, *bytes = 4; return "rgba32f";
    default: *channels = *bytes = 0; return "unknown";
    }
}

void dump_open(const char *dir, int seed, int spp, int width, int height) {
    memset(&dump, 0, sizeof dump);
    snprintf(dump.dir, sizeof dump.dir, "%s", dir);
    dump.seed = seed, dump.spp = spp, dump.width = width, dump.height = height;
    char path[600];
    snprintf(path, sizeof path, "%s/frames.jsonl", dir);
    dump.info = fopen(path, "w");
    if (!dump.info) {
        fprintf(stderr, "pathtrace: can't write %s (does the folder exist?)\n", path);
        dump.failed = true;
    }
}

static void got(void *user, const BarePixels *px) {
    const Read *r = user;
    dump.pending--;
    if (!px->pixels) {
        fprintf(stderr, "pathtrace: reading %s of frame %d failed\n", r->name, r->frame);
        dump.failed = true;
        return;
    }
    int channels, bytes;
    format_name(px->format, &channels, &bytes);
    int row = px->width * channels * bytes;
    char path[600];
    snprintf(path, sizeof path, "%s/%s_%04d.raw", dump.dir, r->name, r->frame);
    FILE *f = fopen(path, "wb");
    bool ok = f && row > 0;
    for (int y = 0; ok && y < px->height; y++)
        ok = fwrite((const unsigned char *)px->pixels + (size_t)y * (size_t)px->pitch, 1, (size_t)row, f) == (size_t)row;
    if (f && fclose(f) != 0) ok = false;
    if (!ok) {
        fprintf(stderr, "pathtrace: writing %s failed\n", path);
        dump.failed = true;
    }
    if (r->frame + 1 > dump.frames) dump.frames = r->frame + 1;
    for (int k = 0; k < dump.kind_count; k++)
        if (!strcmp(dump.kinds[k].name, r->name)) return;
    if (dump.kind_count < MAX_KINDS)
        dump.kinds[dump.kind_count++] = (Kind){ r->name, px->width, px->height, px->format };
}

void dump_read(BareImage canvas, const char *name, int frame) {
    if (dump.failed) return;
    Read *r = &dump.reads[dump.next_read++ % MAX_READS];   /* every read arrives before the next frame's */
    *r = (Read){ name, frame };
    dump.pending++;
    bare_canvas_read(canvas, got, r);
}

static void put_camera(FILE *f, const char *key, const Camera *c) {
    fprintf(f, "\"%s\": [", key);
    float v[16];   /* pos, right, up, fwd: xyz and w each */
    memcpy(v, c->pos, 16), memcpy(v + 4, c->right, 16), memcpy(v + 8, c->up, 16), memcpy(v + 12, c->fwd, 16);
    for (int i = 0; i < 16; i++) fprintf(f, "%s%.7g", i ? ", " : "", (double)v[i]);
    fprintf(f, "]");
}

void dump_frame_info(int frame, float t, const Params *p) {
    if (!dump.info) return;
    fprintf(dump.info, "{\"frame\": %d, \"t\": %.7g, ", frame, (double)t);
    put_camera(dump.info, "camera", &p->cam);
    fprintf(dump.info, ", ");
    put_camera(dump.info, "prev_camera", &p->prev);
    fprintf(dump.info, "}\n");
}

int dump_pending(void) { return dump.pending; }

bool dump_close(void) {
    if (dump.info && fclose(dump.info) != 0) dump.failed = true;
    dump.info = NULL;
    char path[600];
    snprintf(path, sizeof path, "%s/meta.json", dump.dir);
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "{\n  \"seed\": %d,\n  \"spp\": %d,\n  \"width\": %d,\n  \"height\": %d,\n  \"frames\": %d,\n"
               "  \"layout\": \"<name>_<frame>.raw: rows top first, channels interleaved, little-endian\",\n"
               "  \"canvases\": {",
            dump.seed, dump.spp, dump.width, dump.height, dump.frames);
    for (int k = 0; k < dump.kind_count; k++) {
        int channels, bytes;
        const char *fmt = format_name(dump.kinds[k].format, &channels, &bytes);
        fprintf(f, "%s\n    \"%s\": { \"format\": \"%s\", \"channels\": %d, \"bytes\": %d, \"width\": %d, \"height\": %d }",
                k ? "," : "", dump.kinds[k].name, fmt, channels, bytes, dump.kinds[k].width, dump.kinds[k].height);
    }
    fprintf(f, "\n  }\n}\n");
    if (fclose(f) != 0) dump.failed = true;
    return !dump.failed;
}
