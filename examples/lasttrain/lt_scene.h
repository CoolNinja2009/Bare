/* lt_scene.h: the world of Last Train, built from instances of four shapes
 * (geo.glsl draws them): three commuter cars standing at a flooded underground
 * platform, a tunnel wall on one side, and on the other a hall like a flood
 * cistern, 45 m tall, with a car hanging in a beam of light from a skylight.
 *
 * Units are metres; y is up, the train runs along z, the platform is on +x.
 * The layout constants must match shaders/common.glsl. */
#ifndef LT_SCENE_H
#define LT_SCENE_H
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CAR_PITCH 20.6f
#define CAR_HALF 10.0f
#define CAR_IN 1.42f
#define CAR_OUT 1.49f
#define CAR_ROOF 2.38f
#define TUBES 8
#define TUBE_X 0.72f
#define TUBE_Y 2.235f
#define TUBE_LEN 2.0f
#define TUBE_STEP 2.45f
#define SEAT_TOP 0.44f
#define SEAT_FRONT 0.93f
#define DOOR_W 1.3f
#define DOOR_H 1.86f
#define WATER_Y -1.0f
#define PLAT_TOP -0.04f
#define PLAT_FAR 7.0f
#define HALL_TOP 45.0f
static const float DOOR_Z[4] = { -7.4f, -2.47f, 2.47f, 7.4f };

enum { M_PAINT, M_STEEL, M_CHROME, M_FABRIC, M_FLOOR, M_EMISSIVE, M_CONCRETE, M_TILE, M_WATER, M_RUST, M_ATLAS,
       M_RUBBER, M_YELLOW, M_DARK, M_CEILING, M_LCD, M_SKIN };
enum { SH_BOX, SH_CYL, SH_TORUS, SH_QUAD, SH_GLASS, SH_COUNT };

/* ---- instances ------------------------------------------------------------ */

typedef struct Inst { float m0[4], m1[4], m2[4], col[4], par[4], uv[4]; } Inst;   /* six vec4 slots */
typedef struct List { Inst *v; int n, cap, fixed; } List;
typedef struct M34 { float r[3][4]; } M34;   /* rows of an affine matrix */
typedef struct V3 { float x, y, z; } V3;

static List lists[SH_COUNT];
static int station_group;   /* 1 while building the station's lamps: they come on when the train arrives */
static M34 parent = { { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } } };

static V3 v3(float x, float y, float z) { V3 v = { x, y, z }; return v; }
static V3 vadd(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 vsub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 vmul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static float vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 vcross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float vlen(V3 a) { return sqrtf(vdot(a, a)); }
static V3 vnorm(V3 a) { float l = vlen(a); return l > 0 ? vmul(a, 1 / l) : a; }

static M34 m_mul(M34 a, M34 b) {   /* a * b */
    M34 r;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++)
            r.r[i][j] = a.r[i][0] * b.r[0][j] + a.r[i][1] * b.r[1][j] + a.r[i][2] * b.r[2][j];
        r.r[i][3] += a.r[i][3];
    }
    return r;
}
/* Columns: where local x, y, z go (with their lengths), and the origin. */
static M34 m_axes(V3 x, V3 y, V3 z, V3 o) {
    M34 m = { { { x.x, y.x, z.x, o.x }, { x.y, y.y, z.y, o.y }, { x.z, y.z, z.z, o.z } } };
    return m;
}
/* Rotation by yaw (about y), pitch (about x), roll (about z), then a move. */
static M34 m_rot(float yaw, float pitch, float roll, V3 o) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    M34 ry = m_axes(v3(cy, 0, -sy), v3(0, 1, 0), v3(sy, 0, cy), v3(0, 0, 0));
    M34 rx = m_axes(v3(1, 0, 0), v3(0, cp, sp), v3(0, -sp, cp), v3(0, 0, 0));
    M34 rz = m_axes(v3(cr, sr, 0), v3(-sr, cr, 0), v3(0, 0, 1), v3(0, 0, 0));
    M34 m = m_mul(ry, m_mul(rx, rz));
    m.r[0][3] = o.x, m.r[1][3] = o.y, m.r[2][3] = o.z;
    return m;
}
static V3 m_point(M34 m, V3 p) {
    return v3(m.r[0][0] * p.x + m.r[0][1] * p.y + m.r[0][2] * p.z + m.r[0][3],
              m.r[1][0] * p.x + m.r[1][1] * p.y + m.r[1][2] * p.z + m.r[1][3],
              m.r[2][0] * p.x + m.r[2][1] * p.y + m.r[2][2] * p.z + m.r[2][3]);
}
/* The inverse of a rotation + move (no scale). */
static M34 m_rigid_inverse(M34 m) {
    M34 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) r.r[i][j] = m.r[j][i];
    for (int i = 0; i < 3; i++)
        r.r[i][3] = -(r.r[i][0] * m.r[0][3] + r.r[i][1] * m.r[1][3] + r.r[i][2] * m.r[2][3]);
    return r;
}

static Inst *push(int shape) {
    List *l = &lists[shape];
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 1024;
        l->v = realloc(l->v, (size_t)l->cap * sizeof(Inst));
    }
    Inst *in = &l->v[l->n++];
    memset(in, 0, sizeof *in);
    return in;
}

typedef struct Look { float r, g, b; int mat; float rough, emit, param; } Look;
static Look look(float r, float g, float b, int mat, float rough) { Look k = { r, g, b, mat, rough, 0, 0 }; return k; }
static Look glow(float r, float g, float b, float emit) { Look k = { r, g, b, M_EMISSIVE, 0, emit, 0 }; return k; }

static Inst *place(int shape, M34 local, Look k) {
    M34 m = m_mul(parent, local);
    Inst *in = push(shape);
    for (int j = 0; j < 4; j++) in->m0[j] = m.r[0][j], in->m1[j] = m.r[1][j], in->m2[j] = m.r[2][j];
    in->col[0] = k.r, in->col[1] = k.g, in->col[2] = k.b, in->col[3] = (float)k.mat;
    in->par[0] = k.rough, in->par[1] = k.emit, in->par[2] = (float)station_group, in->par[3] = k.param;
    return in;
}

/* An axis-aligned box between two corners. */
static Inst *box(float x0, float y0, float z0, float x1, float y1, float z1, Look k) {
    return place(SH_BOX, m_axes(v3(x1 - x0, 0, 0), v3(0, y1 - y0, 0), v3(0, 0, z1 - z0),
                                v3((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)), k);
}
/* A box of size s, turned, centred at o. */
static Inst *box_rot(V3 o, V3 s, float yaw, float pitch, float roll, Look k) {
    M34 m = m_rot(yaw, pitch, roll, o);
    for (int i = 0; i < 3; i++) m.r[i][0] *= s.x, m.r[i][1] *= s.y, m.r[i][2] *= s.z;
    return place(SH_BOX, m, k);
}
/* Two vectors at right angles to d. */
static void basis(V3 d, V3 *a, V3 *b) {
    V3 ref = fabsf(d.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0);
    *a = vnorm(vcross(d, ref));
    *b = vnorm(vcross(d, *a));
}
/* A cylinder from a to b (taper: the far end's radius over the near one's). */
static Inst *cyl(V3 a, V3 b, float r, Look k) {
    V3 d = vsub(b, a), u, w;
    basis(vnorm(d), &u, &w);
    return place(SH_CYL, m_axes(vmul(u, 2 * r), d, vmul(w, 2 * r), vmul(vadd(a, b), 0.5f)), k);
}
/* A torus (or an arc of it, in turns from `x`) around normal n, centre c. */
static Inst *torus(V3 c, V3 n, V3 x, float major, float minor, float a0, float a1, Look k) {
    n = vnorm(n);
    x = vnorm(vsub(x, vmul(n, vdot(x, n))));
    V3 y = vcross(n, x);
    float s = 2 * (major + minor);
    k.param = minor / (major + minor);
    Inst *in = place(SH_TORUS, m_axes(vmul(x, s), vmul(y, s), vmul(n, s), c), k);
    in->uv[0] = a0, in->uv[1] = a1;
    return in;
}
/* A picture from the atlas: centre, right and up (their lengths are the size). */
static Inst *quad(V3 c, V3 right, V3 up, const float rect[4], Look k) {
    V3 n = vnorm(vcross(right, up));
    Inst *in = place(SH_QUAD, m_axes(right, up, vmul(n, 0.01f), c), k);
    memcpy(in->uv, rect, sizeof in->uv);
    return in;
}
/* A pane of glass in a rounded seal (glass.glsl): frame colour from k. */
static Inst *pane(V3 c, V3 right, V3 up, float corner, float rubber, float drops, Look k) {
    V3 n = vnorm(vcross(right, up));
    Inst *in = place(SH_GLASS, m_axes(right, up, vmul(n, 0.01f), c), k);
    in->uv[0] = vlen(right), in->uv[1] = vlen(up), in->uv[2] = corner, in->uv[3] = rubber;
    in->par[3] = drops;
    return in;
}

/* ---- colours (linear) and materials --------------------------------------- */

#define CREAM look(0.46f, 0.41f, 0.28f, M_PAINT, 0.55f)
#define CEIL look(0.55f, 0.52f, 0.40f, M_CEILING, 0.5f)
#define STEEL look(0.55f, 0.56f, 0.56f, M_STEEL, 0.32f)
#define SKIN look(0.48f, 0.49f, 0.50f, M_SKIN, 0.38f)
#define CHROME look(0.70f, 0.70f, 0.68f, M_CHROME, 0.28f)
#define FABRIC look(0.025f, 0.14f, 0.09f, M_FABRIC, 0.95f)
#define FLOOR look(0.075f, 0.08f, 0.085f, M_FLOOR, 0.3f)
#define RUBBER look(0.012f, 0.012f, 0.013f, M_RUBBER, 0.7f)
#define CONCRETE look(0.20f, 0.20f, 0.19f, M_CONCRETE, 0.85f)
#define DARKCON look(0.08f, 0.08f, 0.08f, M_CONCRETE, 0.9f)
#define TILE look(0.15f, 0.15f, 0.145f, M_TILE, 0.4f)
#define RUST look(0.2f, 0.08f, 0.03f, M_RUST, 0.85f)
#define DARK look(0.03f, 0.03f, 0.032f, M_DARK, 0.55f)
#define YELLOW look(0.45f, 0.30f, 0.02f, M_YELLOW, 0.6f)
#define GREEN look(0.015f, 0.13f, 0.05f, M_PAINT, 0.45f)
#define WARM_GLOW glow(1.0f, 0.58f, 0.25f, 30.0f)

/* ---- atlas rectangles (lt_signs.h paints them) ---------------------------- */

#define ATLAS 2048.0f
#define RECT(x, y, w, h) { (x) / ATLAS, (y) / ATLAS, ((x) + (w)) / ATLAS, ((y) + (h)) / ATLAS }
static const float R_LCD[4] = RECT(0, 0, 1024, 256);         /* "???"; the Tokyo one is 256 px below */
static const float R_SIGN[4] = RECT(0, 512, 1024, 512);
static const float R_POSTER[4] = RECT(1024, 0, 1024, 512);
static const float R_ROUTE[4] = RECT(1024, 512, 512, 512);
static const float R_PLATE[4] = RECT(1536, 512, 512, 128);
static const float R_STICKER[4] = RECT(1536, 640, 512, 128);
static const float R_DANGER[4] = RECT(1536, 768, 512, 256);
static const float R_AD[3][4] = { RECT(0, 1024, 1024, 256), RECT(0, 1280, 1024, 256), RECT(0, 1536, 1024, 256) };
static const float R_HANGNUM[4] = RECT(1024, 1024, 512, 128);

/* ---- lights ------------------------------------------------------------------ */

typedef struct Light { float p[4], c[4], d[4]; int group; } Light;
#define MAX_LIGHTS 56
static Light lights[MAX_LIGHTS];
static int light_count;

static void point_light(V3 p, float range, float r, float g, float b, float intensity) {
    if (light_count == MAX_LIGHTS) return;
    Light *l = &lights[light_count++];
    l->p[0] = p.x, l->p[1] = p.y, l->p[2] = p.z, l->p[3] = range;
    l->c[0] = r * intensity, l->c[1] = g * intensity, l->c[2] = b * intensity, l->c[3] = 0;
    l->group = station_group;
}

/* ---- where you can walk ------------------------------------------------------ */

typedef struct Area { float x0, x1, z0, z1; int needs_doors; } Area;
static Area areas[16];
static int area_count;
static void walkable(float x0, float x1, float z0, float z1, int needs_doors) {
    if (area_count < 16) areas[area_count++] = (Area){ x0, x1, z0, z1, needs_doors };
}

/* ---- a car ------------------------------------------------------------------- */

/* The wall of one side between z0 and z1 below or above an opening. */
static void wall(float s, float z0, float z1, float y0, float y1) {
    float a = s * (CAR_IN - 0.02f), b = s * CAR_IN, c = s * (CAR_OUT - 0.02f), d = s * CAR_OUT;
    box(fminf(a, b), y0, z0, fmaxf(a, b), y1, z1, CREAM);
    box(fminf(c, d), y0, z0, fmaxf(c, d), y1, z1, SKIN);
}
/* Closes the gap between the skins along an edge at z (a jamb), from y0 to y1. */
static void jamb(float s, float z, float y0, float y1) {
    box(fminf(s * CAR_IN, s * CAR_OUT), y0, z - 0.015f, fmaxf(s * CAR_IN, s * CAR_OUT), y1, z + 0.015f, CREAM);
}
static void sill(float s, float z0, float z1, float y) {
    box(fminf(s * CAR_IN, s * CAR_OUT), y - 0.015f, z0, fmaxf(s * CAR_IN, s * CAR_OUT), y + 0.015f, z1, CREAM);
}

static void window_at(float s, float z0, float z1, int car_side_out) {
    float y0 = 0.95f, y1 = 1.80f;
    wall(s, z0, z1, 0.92f, y0);
    wall(s, z0, z1, y1, 1.86f);
    sill(s, z0, z1, y0);
    sill(s, z0, z1, y1);
    jamb(s, z0, y0, y1);
    jamb(s, z1, y0, y1);
    pane(v3(s * (CAR_IN + 0.035f), (y0 + y1) / 2, (z0 + z1) / 2), v3(0, 0, z1 - z0), v3(0, y1 - y0, 0), 0.07f, 0.03f,
         car_side_out ? 0.6f : 0.0f, CREAM);
}

/* A bench of seats between z0 and z1 on side s. */
static void bench(float s, float z0, float z1) {
    int seats = (int)lroundf((z1 - z0) / 0.46f);
    if (seats < 1) seats = 1;
    float w = (z1 - z0) / (float)seats;
    float xf = s * SEAT_FRONT, xb = s * (CAR_IN - 0.02f);
    for (int i = 0; i < seats; i++) {
        float a = z0 + w * (float)i + 0.008f, b = a + w - 0.016f;
        box(fminf(xf, xb), 0.36f, a, fmaxf(xf, xb), SEAT_TOP, b, FABRIC);
        box_rot(v3(s * (CAR_IN - 0.085f), 0.69f, (a + b) / 2), v3(0.09f, 0.48f, b - a), 0, 0, s * 0.2f, FABRIC);
    }
    /* the seat's base: a cream panel over the heater, a dark gap under it */
    box(fminf(s * (SEAT_FRONT + 0.03f), xb), 0.11f, z0, fmaxf(s * (SEAT_FRONT + 0.03f), xb), 0.36f, z1,
        look(0.50f, 0.49f, 0.44f, M_PAINT, 0.45f));
    box(fminf(s * (SEAT_FRONT + 0.08f), xb), 0.0f, z0, fmaxf(s * (SEAT_FRONT + 0.08f), xb), 0.11f, z1, DARK);
}

/* The screen and chrome frame at a bench's end by a door. */
static void partition(float s, float z, float toward_door) {
    float x0 = s * (SEAT_FRONT + 0.02f), x1 = s * (CAR_IN - 0.02f);
    box(fminf(x0, x1), 0.14f, z - 0.012f, fmaxf(x0, x1), 0.98f, z + 0.012f, look(0.55f, 0.54f, 0.49f, M_PAINT, 0.4f));
    float xp = s * (SEAT_FRONT + 0.03f), zp = z + toward_door * 0.03f;
    cyl(v3(xp, 0.0f, zp), v3(xp, 1.98f, zp), 0.017f, CHROME);
    cyl(v3(xp, 0.98f, zp), v3(x1, 0.98f, zp), 0.016f, CHROME);
    cyl(v3(xp, 0.46f, zp), v3(x1, 0.46f, zp), 0.014f, CHROME);
}

static void rack(float s, float z0, float z1) {
    for (int i = 0; i < 5; i++) {
        float x = s * (1.06f + 0.08f * (float)i);
        cyl(v3(x, 1.79f, z0), v3(x, 1.79f, z1), 0.006f, CHROME);
    }
    cyl(v3(s * 1.03f, 1.80f, z0), v3(s * 1.03f, 1.80f, z1), 0.011f, CHROME);
    for (float z = z0; z <= z1 + 0.01f; z += (z1 - z0) / fmaxf(1, roundf((z1 - z0) / 1.0f))) {
        box(fminf(s * 1.03f, s * CAR_IN), 1.76f, z - 0.01f, fmaxf(s * 1.03f, s * CAR_IN), 1.79f, z + 0.01f, CHROME);
        cyl(v3(s * 1.03f, 1.80f, z), v3(s * CAR_IN, 1.62f, z), 0.008f, CHROME);
    }
}

typedef struct Strap { float x, z, phase; } Strap;
static Strap straps[400];
static int strap_count;

static void build_car(float zc, int car) {
    float s;
    /* floor, roof, the body's underside */
    box(-CAR_OUT, -0.06f, zc - CAR_HALF, CAR_OUT, 0.0f, zc + CAR_HALF, FLOOR);
    box(-CAR_OUT + 0.06f, -1.05f, zc - CAR_HALF + 0.3f, CAR_OUT - 0.06f, -0.06f, zc + CAR_HALF - 0.3f, DARK);
    box(-CAR_OUT, 2.42f, zc - CAR_HALF, CAR_OUT, 2.78f, zc + CAR_HALF, SKIN);
    /* the ceiling: a flat middle, sloped sides, the duct with its vents */
    box(-0.64f, CAR_ROOF, zc - CAR_HALF, 0.64f, CAR_ROOF + 0.04f, zc + CAR_HALF, CEIL);
    for (s = -1; s <= 1; s += 2) {
        float len = sqrtf(0.78f * 0.78f + 0.34f * 0.34f), ang = atan2f(0.34f, 0.78f);
        box_rot(v3(s * 1.03f, 2.23f, zc), v3(len, 0.03f, 2 * CAR_HALF), 0, 0, s * ang, CEIL);
        box(fminf(s * 1.40f, s * CAR_OUT), 1.86f, zc - CAR_HALF, fmaxf(s * 1.40f, s * CAR_OUT), 2.07f, zc + CAR_HALF, CREAM);
        /* light fittings: a housing, then the tubes' diffusers (glow set per tube in the shader) */
        box(s * TUBE_X - 0.075f, 2.262f, zc - CAR_HALF + 0.2f, s * TUBE_X + 0.075f, 2.31f, zc + CAR_HALF - 0.2f, CEIL);
        for (int i = 0; i < TUBES; i++) {
            float z = zc + ((float)i - 0.5f * (TUBES - 1)) * TUBE_STEP;
            Look g = glow(0.97f, 1.0f, 0.90f, 9.0f);
            g.param = 1;
            box(s * TUBE_X - 0.045f, TUBE_Y - 0.02f, z - TUBE_LEN / 2, s * TUBE_X + 0.045f, TUBE_Y + 0.025f, z + TUBE_LEN / 2, g);
        }
        /* strap rail and its hangers */
        cyl(v3(s * 0.84f, 1.98f, zc - CAR_HALF + 0.3f), v3(s * 0.84f, 1.98f, zc + CAR_HALF - 0.3f), 0.014f, CHROME);
        for (float z = -8.75f; z <= 8.8f; z += 2.5f)
            cyl(v3(s * 0.84f, 1.98f, zc + z), v3(s * 0.90f, 2.33f, zc + z), 0.01f, CHROME);
    }
    box(-0.3f, CAR_ROOF - 0.07f, zc - CAR_HALF, 0.3f, CAR_ROOF, zc + CAR_HALF, CEIL);
    for (float z = -9.0f; z <= 9.01f; z += 1.5f)
        box(-0.2f, CAR_ROOF - 0.075f, zc + z - 0.3f, 0.2f, CAR_ROOF - 0.07f, zc + z + 0.3f, DARK);

    /* the sides: walls round the doors and windows, seats, racks, straps */
    for (s = -1; s <= 1; s += 2) {
        int out = s > 0;   /* the platform side */
        float segs[5][2] = { { -CAR_HALF, DOOR_Z[0] - DOOR_W / 2 }, { DOOR_Z[0] + DOOR_W / 2, DOOR_Z[1] - DOOR_W / 2 },
                             { DOOR_Z[1] + DOOR_W / 2, DOOR_Z[2] - DOOR_W / 2 }, { DOOR_Z[2] + DOOR_W / 2, DOOR_Z[3] - DOOR_W / 2 },
                             { DOOR_Z[3] + DOOR_W / 2, CAR_HALF } };
        for (int g = 0; g < 5; g++) {
            float z0 = zc + segs[g][0], z1 = zc + segs[g][1], len = z1 - z0;
            wall(s, z0, z1, 0.0f, 0.92f);
            if (len > 3.0f) {   /* pier, window, pier, window, pier */
                float pier = 0.30f, mid = 0.13f, win = (len - 2 * pier - mid) / 2;
                wall(s, z0, z0 + pier, 0.92f, 1.86f);
                window_at(s, z0 + pier, z0 + pier + win, out);
                wall(s, z0 + pier + win, z0 + pier + win + mid, 0.92f, 1.86f);
                window_at(s, z1 - pier - win, z1 - pier, out);
                wall(s, z1 - pier, z1, 0.92f, 1.86f);
                bench(s, z0 + 0.06f, z1 - 0.06f);
                partition(s, z0 + 0.05f, -1);
                partition(s, z1 - 0.05f, 1);
                rack(s, z0 + 0.1f, z1 - 0.1f);
                /* route map and number plate on the piers by the doors */
                float xin = s * (CAR_IN - 0.021f);
                if ((g + (s > 0)) % 2 == 0) {
                    quad(v3(xin, 1.45f, z0 + 0.15f), v3(0, 0, 0.25f * s), v3(0, 0.25f, 0), R_ROUTE, look(1, 1, 1, M_ATLAS, 0.4f));
                    quad(v3(xin, 1.12f, z0 + 0.15f), v3(0, 0, 0.24f * s), v3(0, 0.06f, 0), R_PLATE, look(1, 1, 1, M_ATLAS, 0.4f));
                }
                /* advertisements over the windows, in the slope */
                float ang = atan2f(0.34f, 0.78f);
                V3 up = v3(-s * cosf(ang) * 0.26f, sinf(ang) * 0.26f, 0);
                quad(v3(s * 1.2f, 2.135f, z0 + len * 0.3f), v3(0, 0, s * 0.9f), up, R_AD[(g + car + 3) % 3], look(1, 1, 1, M_ATLAS, 0.45f));
                quad(v3(s * 1.2f, 2.135f, z0 + len * 0.72f), v3(0, 0, s * 0.9f), up, R_AD[(g + car + 4) % 3], look(1, 1, 1, M_ATLAS, 0.45f));
            } else {   /* a car's end: one window */
                float pier = (len - 1.2f) / 2;
                wall(s, z0, z0 + pier, 0.92f, 1.86f);
                window_at(s, z0 + pier, z1 - pier, out);
                wall(s, z1 - pier, z1, 0.92f, 1.86f);
                bench(s, z0 + 0.06f, z1 - 0.06f);
                partition(s, g == 0 ? z1 - 0.05f : z0 + 0.05f, g == 0 ? 1.0f : -1.0f);
                rack(s, z0 + 0.1f, z1 - 0.1f);
            }
        }
        /* door openings: jambs either side, a threshold, the display and lamp above */
        for (int d = 0; d < 4; d++) {
            float z = zc + DOOR_Z[d];
            for (int e = -1; e <= 1; e += 2) {
                float ze = z + e * DOOR_W / 2;
                box(fminf(s * CAR_IN, s * (CAR_IN + 0.012f)), 0, ze - 0.02f, fmaxf(s * CAR_IN, s * (CAR_IN + 0.012f)), DOOR_H, ze + 0.02f, CREAM);
                box(fminf(s * (CAR_OUT - 0.012f), s * CAR_OUT), 0, ze - 0.02f, fmaxf(s * (CAR_OUT - 0.012f), s * CAR_OUT), DOOR_H, ze + 0.02f, SKIN);
            }
            box(fminf(s * 1.25f, s * CAR_OUT), 0.0f, z - DOOR_W / 2, fmaxf(s * 1.25f, s * CAR_OUT), 0.006f, z + DOOR_W / 2,
                look(0.4f, 0.4f, 0.4f, M_STEEL, 0.5f));
            float xl = s * (CAR_IN - 0.07f);
            box(fminf(xl, s * CAR_IN), 1.89f, z - 0.5f, fmaxf(xl, s * CAR_IN), 2.17f, z + 0.5f, look(0.06f, 0.06f, 0.065f, M_STEEL, 0.4f));
            Look lcd = look(1, 1, 1, M_LCD, 0.25f);
            lcd.emit = 1.6f;
            lcd.param = 256.0f / ATLAS;
            quad(v3(xl - s * 0.002f, 2.03f, z), v3(0, 0, s * 0.94f), v3(0, 0.235f, 0), R_LCD, lcd);
        }
        /* hand straps: every 0.36 m, swaying (rebuilt each frame) */
        for (float z = -9.6f; z <= 9.61f; z += 0.36f)
            if (strap_count < 400) straps[strap_count++] = (Strap){ s * 0.84f, zc + z, (float)(rand() % 1000) / 1000.0f };
        /* the green stripe on the outside */
        box(fminf(s * CAR_OUT, s * (CAR_OUT + 0.006f)), 0.80f, zc - CAR_HALF, fmaxf(s * CAR_OUT, s * (CAR_OUT + 0.006f)), 0.9f, zc + CAR_HALF, GREEN);
        box(fminf(s * CAR_OUT, s * (CAR_OUT + 0.006f)), 2.1f, zc - CAR_HALF, fmaxf(s * CAR_OUT, s * (CAR_OUT + 0.006f)), 2.16f, zc + CAR_HALF, GREEN);
    }

    /* the ends: a gangway door with a tall window, through to the next car */
    for (s = -1; s <= 1; s += 2) {
        float z = zc + s * CAR_HALF, zi = z - s * 0.03f;
        box(-CAR_OUT, 0, fminf(z, zi), -0.42f, CAR_ROOF, fmaxf(z, zi), CREAM);
        box(0.42f, 0, fminf(z, zi), CAR_OUT, CAR_ROOF, fmaxf(z, zi), CREAM);
        box(-0.42f, 1.95f, fminf(z, zi), 0.42f, CAR_ROOF, fmaxf(z, zi), CREAM);
        float zd = z - s * 0.015f;
        box(-0.40f, 0, zd - 0.012f, 0.40f, 0.85f, zd + 0.012f, STEEL);
        box(-0.40f, 1.85f, zd - 0.012f, 0.40f, 1.95f, zd + 0.012f, STEEL);
        box(-0.40f, 0.85f, zd - 0.012f, -0.26f, 1.85f, zd + 0.012f, STEEL);
        box(0.26f, 0.85f, zd - 0.012f, 0.40f, 1.85f, zd + 0.012f, STEEL);
        pane(v3(0, 1.35f, zd), v3(0.52f, 0, 0), v3(0, 1.0f, 0), 0.06f, 0.02f, 0, STEEL);
        /* the gangway's bellows to the next car (dark, a tunnel of rubber) */
        int last = (car == -1 && s < 0) || (car == 1 && s > 0);
        if (!last) {
            float z2 = z + s * 0.6f;
            box(-0.55f, 0, fminf(z, z2), -0.42f, 1.98f, fmaxf(z, z2), RUBBER);
            box(0.42f, 0, fminf(z, z2), 0.55f, 1.98f, fmaxf(z, z2), RUBBER);
            box(-0.55f, 1.95f, fminf(z, z2), 0.55f, 2.1f, fmaxf(z, z2), RUBBER);
            box(-0.55f, -0.06f, fminf(z, z2), 0.55f, 0.0f, fmaxf(z, z2), FLOOR);
        } else {
            box(-CAR_OUT, -1.05f, fminf(z, z + s * 0.08f), CAR_OUT, 2.78f, fmaxf(z, z + s * 0.08f), SKIN);
        }
    }

    /* posters hanging over the aisle, facing along it */
    for (int i = -1; i <= 1; i++) {
        float z = zc + (float)i * 5.0f + 1.25f;
        quad(v3(0, 2.07f, z), v3(0.78f, 0, 0), v3(0, 0.39f, 0), R_POSTER, look(1, 1, 1, M_ATLAS, 0.5f));
        box(-0.4f, 2.265f, z - 0.01f, 0.4f, 2.285f, z + 0.01f, STEEL);
        cyl(v3(-0.3f, 2.28f, z), v3(-0.3f, CAR_ROOF - 0.07f, z), 0.003f, CHROME);
        cyl(v3(0.3f, 2.28f, z), v3(0.3f, CAR_ROOF - 0.07f, z), 0.003f, CHROME);
    }
}

/* The doors of one car (rebuilt every frame: they slide). */
static void build_doors(float zc, float open_platform) {
    for (int sd = 0; sd < 2; sd++) {
        float s = sd ? 1.0f : -1.0f;
        float u = s > 0 ? open_platform : 0.0f;
        float x0 = s * (CAR_IN + 0.02f), x1 = s * (CAR_IN + 0.05f);
        float xa = fminf(x0, x1), xb = fmaxf(x0, x1), xm = (x0 + x1) / 2;
        for (int d = 0; d < 4; d++) {
            float z = zc + DOOR_Z[d];
            for (int e = -1; e <= 1; e += 2) {
                float slide = e * u * (DOOR_W / 2 - 0.02f);
                float za = e < 0 ? z - DOOR_W / 2 + slide : z + slide, zb = za + DOOR_W / 2;
                float wa = za + 0.115f, wb = zb - 0.115f;
                box(xa, 0.005f, za, xb, 1.02f, zb, STEEL);
                box(xa, 1.64f, za, xb, DOOR_H, zb, STEEL);
                box(xa, 1.02f, za, xb, 1.64f, wa, STEEL);
                box(xa, 1.02f, wb, xb, 1.64f, zb, STEEL);
                box(xa - 0.004f, 0.0f, (e < 0 ? zb - 0.02f : za), xb + 0.004f, DOOR_H, (e < 0 ? zb : za + 0.02f), RUBBER);
                pane(v3(xm, 1.33f, (wa + wb) / 2), v3(0, 0, wb - wa), v3(0, 0.62f, 0), 0.075f, 0.024f, s > 0 ? 1.0f : 0.0f, STEEL);
                quad(v3(x0 - s * 0.002f, 0.78f, (za + zb) / 2), v3(0, 0, s * 0.3f), v3(0, 0.075f, 0), R_STICKER, look(1, 1, 1, M_ATLAS, 0.4f));
            }
        }
    }
}

static void build_straps(float t) {
    for (int i = 0; i < strap_count; i++) {
        Strap *st = &straps[i];
        float swing = 0.05f * sinf(t * 0.8f + st->phase * 0.6f) + 0.012f * sinf(t * 2.3f + st->phase * 6.28f);
        M34 saved = parent;
        parent = m_mul(parent, m_rot(0, swing, 0, v3(st->x, 1.98f, st->z)));
        box(-0.013f, -0.21f, -0.002f, 0.013f, 0.0f, 0.002f, look(0.55f, 0.55f, 0.5f, M_PAINT, 0.4f));
        torus(v3(0, -0.285f, 0), v3(0, 0, 1), v3(1, 0, 0), 0.068f, 0.011f, 0, 1, look(0.6f, 0.6f, 0.55f, M_PAINT, 0.3f));
        parent = saved;
    }
}

/* ---- the platform, the tunnel, the hall ----------------------------------------- */

static void lamp_post(float x, float z, float face) {
    box(x - 0.7f, WATER_Y - 0.6f, z - 0.7f, x + 0.7f, 0.35f, z + 0.7f, CONCRETE);
    cyl(v3(x, 0.35f, z), v3(x, 4.1f, z), 0.055f, DARK);
    torus(v3(x, 4.1f, z + face * 0.22f), v3(1, 0, 0), v3(0, 0, -face), 0.22f, 0.04f, 0.0f, 0.25f, DARK);
    box(x - 0.09f, 4.2f, z + face * 0.37f - 0.09f, x + 0.09f, 4.32f, z + face * 0.37f + 0.09f, DARK);
    box(x - 0.07f, 4.12f, z + face * 0.37f - 0.07f, x + 0.07f, 4.2f, z + face * 0.37f + 0.07f, WARM_GLOW);
    point_light(v3(x, 4.05f, z + face * 0.37f), 24, 1.0f, 0.58f, 0.26f, 7);
}

static void pillar(float x, float z, float w, float d, int ladder, int red) {
    box(x - w / 2 - 0.6f, WATER_Y - 0.5f, z - d / 2 - 0.6f, x + w / 2 + 0.6f, 0.2f, z + d / 2 + 0.6f, CONCRETE);
    box(x - w / 2, 0.2f, z - d / 2, x + w / 2, HALL_TOP, z + d / 2, CONCRETE);
    /* fins either side of a deep slot on the faces along the aisle */
    for (int e = -1; e <= 1; e += 2) {
        float zf = z + e * (d / 2 + 0.3f);
        box(x - w / 2, 0.2f, fminf(zf, zf - e * 0.3f), x - w / 2 + 1.2f, HALL_TOP, fmaxf(zf, zf - e * 0.3f), CONCRETE);
        box(x + w / 2 - 1.2f, 0.2f, fminf(zf, zf - e * 0.3f), x + w / 2, HALL_TOP, fmaxf(zf, zf - e * 0.3f), CONCRETE);
        box(x - w / 2 + 1.2f, 0.2f, fminf(zf - e * 0.29f, zf - e * 0.3f), x + w / 2 - 1.2f, HALL_TOP, fmaxf(zf - e * 0.29f, zf - e * 0.3f), DARKCON);
    }
    if (ladder) {
        float zl = z - ladder * (d / 2 + 0.38f), xl = x - w / 2 + 1.6f;
        cyl(v3(xl - 0.22f, 0.2f, zl), v3(xl - 0.22f, 30, zl), 0.025f, RUST);
        cyl(v3(xl + 0.22f, 0.2f, zl), v3(xl + 0.22f, 30, zl), 0.025f, RUST);
        for (float y = 0.5f; y < 30; y += 0.35f) cyl(v3(xl - 0.22f, y, zl), v3(xl + 0.22f, y, zl), 0.015f, RUST);
    }
    if (red) {
        float zr = z - red * (d / 2 + 0.62f);
        box(x - w / 2 + 0.4f, 7.0f, zr - 0.06f, x - w / 2 + 0.52f, 7.12f, zr + 0.06f, glow(1.0f, 0.05f, 0.03f, 40));
        point_light(v3(x - w / 2 + 0.46f, 7.06f, zr - red * 0.3f), 6, 1.0f, 0.06f, 0.03f, 0.8f);
    }
}

static void build_world(void) {
    /* the platform: tiled, wet, yellow tactile strips at both edges */
    box(CAR_OUT + 0.02f, WATER_Y - 0.6f, -32, PLAT_FAR, PLAT_TOP, 32, TILE);
    box(CAR_OUT + 0.02f, PLAT_TOP, -32, CAR_OUT + 0.1f, PLAT_TOP + 0.003f, 32, look(0.5f, 0.5f, 0.48f, M_PAINT, 0.4f));
    box(2.05f, PLAT_TOP, -32, 2.35f, PLAT_TOP + 0.004f, 32, YELLOW);
    box(PLAT_FAR - 0.6f, PLAT_TOP, -32, PLAT_FAR - 0.3f, PLAT_TOP + 0.004f, 32, YELLOW);
    walkable(1.62f, PLAT_FAR - 0.25f, -31.5f, 31.5f, 1);

    /* its pillars, each with a lamp; the sign's pillar carries a high-voltage box */
    station_group = 1;
    for (int k = -4; k <= 3; k++) {
        float z = 3.8f + 7.2f * (float)k, x = 3.75f;
        box(x - 0.16f, PLAT_TOP, z - 0.16f, x + 0.16f, HALL_TOP, z + 0.16f, RUST);
        box(x - 0.2f, PLAT_TOP, z - 0.2f, x + 0.2f, 0.25f, z + 0.2f, DARKCON);
        cyl(v3(x - 0.16f, 3.4f, z), v3(x - 0.75f, 3.4f, z), 0.03f, DARK);
        box(x - 0.85f, 3.25f, z - 0.08f, x - 0.69f, 3.38f, z + 0.08f, DARK);
        box(x - 0.83f, 3.18f, z - 0.06f, x - 0.71f, 3.25f, z + 0.06f, WARM_GLOW);
        point_light(v3(x - 0.77f, 3.1f, z), 16, 1.0f, 0.6f, 0.3f, k == 0 ? 3.5f : 2.2f);
        if (k == 0) {
            box(x - 0.34f, 0.95f, z - 0.24f, x - 0.16f, 1.55f, z + 0.24f, look(0.42f, 0.40f, 0.34f, M_PAINT, 0.6f));
            quad(v3(x - 0.345f, 1.42f, z), v3(0, 0, 0.2f), v3(0, 0.1f, 0), R_DANGER, look(1, 1, 1, M_ATLAS, 0.5f));
            for (int c = 0; c < 3; c++)
                cyl(v3(x - 0.25f, 0.95f, z - 0.12f + 0.12f * (float)c), v3(x - 0.27f - 0.05f * (float)c, PLAT_TOP, z - 0.2f + 0.2f * (float)c), 0.012f, DARK);
        }
    }
    /* the station sign, facing the train's doors, rusting */
    {
        float x = 3.2f, z = DOOR_Z[2] - 0.55f;
        cyl(v3(x + 0.02f, PLAT_TOP, z - 0.85f), v3(x + 0.02f, 2.06f, z - 0.85f), 0.03f, RUST);
        cyl(v3(x + 0.02f, PLAT_TOP, z + 0.85f), v3(x + 0.02f, 2.06f, z + 0.85f), 0.03f, RUST);
        box(x + 0.005f, 1.1f, z - 0.85f, x + 0.04f, 1.98f, z + 0.85f, RUST);
        Look sign = look(1, 1, 1, M_ATLAS, 0.6f);
        sign.param = 1.0f;
        quad(v3(x, 1.53f, z), v3(0, 0, 1.64f), v3(0, 0.82f, 0), R_SIGN, sign);
        box(x - 0.08f, 1.98f, z - 0.88f, x + 0.04f, 2.04f, z + 0.88f, RUST);
        box(x - 0.07f, 1.965f, z - 0.82f, x - 0.03f, 1.98f, z + 0.82f, glow(1.0f, 0.62f, 0.3f, 14));
        point_light(v3(x - 0.25f, 1.9f, z), 3.0f, 1.0f, 0.65f, 0.35f, 0.9f);
        point_light(v3(x - 0.6f, 3.6f, z - 0.3f), 18, 1.0f, 0.6f, 0.28f, 2.5f);
    }
    station_group = 0;
    /* a pool ladder at the far edge, down into the water */
    for (int e = -1; e <= 1; e += 2) {
        float z = 9.0f + e * 0.25f, x = PLAT_FAR - 0.05f;
        cyl(v3(x - 0.3f, PLAT_TOP, z), v3(x - 0.3f, 0.6f, z), 0.025f, CHROME);
        torus(v3(x - 0.08f, 0.6f, z), v3(0, 0, 1), v3(-1, 0, 0), 0.22f, 0.025f, -0.5f, 0.0f, CHROME);
        cyl(v3(x + 0.14f, 0.6f, z), v3(x + 0.14f, WATER_Y - 1.0f, z), 0.025f, CHROME);
    }

    /* the tunnel side: a wall with warm lamps, cable trays, the trackbed */
    box(-3.4f, WATER_Y - 0.4f, -60, -3.1f, HALL_TOP, 60, DARKCON);
    box(-3.1f, WATER_Y - 0.4f, -60, CAR_OUT, WATER_Y - 0.2f, 60, DARKCON);
    for (int k = -9; k <= 9; k++) {
        float z = (float)k * 6.0f + 1.0f;
        box(-3.1f, 1.45f, z - 0.2f, -3.02f, 1.58f, z + 0.2f, DARK);
        box(-3.02f, 1.47f, z - 0.17f, -3.0f, 1.56f, z + 0.17f, glow(1.0f, 0.5f, 0.18f, 22));
        if (abs(k) <= 3) point_light(v3(-2.85f, 1.5f, z), 7, 1.0f, 0.5f, 0.2f, 0.35f);
    }
    cyl(v3(-3.0f, 2.3f, -60), v3(-3.0f, 2.3f, 60), 0.06f, DARK);
    cyl(v3(-3.0f, 2.45f, -60), v3(-3.0f, 2.45f, 60), 0.045f, DARK);

    /* the hall: black water, walls and a ceiling far off, colossal pillars */
    quad(v3(52, WATER_Y, 0), v3(92, 0, 0), v3(0, 0, -150), R_LCD, look(0, 0, 0, M_WATER, 0.06f));
    box(PLAT_FAR, WATER_Y - 3, -76, 98, WATER_Y - 2.5f, 76, DARKCON);
    box(96, WATER_Y - 3, -76, 99, HALL_TOP, 76, CONCRETE);
    box(-3.4f, WATER_Y - 3, 75, 99, HALL_TOP, 78, CONCRETE);
    box(-3.4f, WATER_Y - 3, -78, 99, HALL_TOP, -75, CONCRETE);
    box(-3.4f, HALL_TOP, -78, 99, HALL_TOP + 1.5f, 78, DARKCON);
    float px[5] = { 15, 30, 58, 72, 86 };
    for (int i = 0; i < 5; i++)
        for (int e = -1; e <= 1; e += 2) {
            pillar(px[i], e * 15.0f, 6.0f, 4.0f, (i == 1 || i == 3) ? e : 0, (i % 2 == 0) ? e : 0);
            pillar(px[i], e * 42.0f, 6.0f, 4.0f, 0, 0);
        }
    station_group = 1;
    for (int i = 0; i < 5; i++) {
        float x = 13.0f + 14.0f * (float)i;
        lamp_post(x, -9.5f, 1);
        lamp_post(x + 4.0f, 9.0f, -1);
    }
    station_group = 0;
    /* the skylight: a round grille of light in the ceiling */
    {
        V3 c = v3(44, HALL_TOP - 0.05f, -1);
        cyl(v3(c.x, HALL_TOP - 0.12f, c.z), v3(c.x, HALL_TOP + 0.2f, c.z), 3.0f, glow(0.78f, 0.88f, 1.0f, 26));
        torus(v3(c.x, HALL_TOP - 0.15f, c.z), v3(0, 1, 0), v3(1, 0, 0), 3.0f, 0.18f, 0, 1, DARK);
        for (int k = 0; k < 8; k++) {
            float a = (float)k * 3.14159f / 8;
            box_rot(v3(c.x, HALL_TOP - 0.2f, c.z), v3(6.0f, 0.12f, 0.16f), a, 0, 0, DARK);
        }
        torus(v3(c.x, HALL_TOP - 0.2f, c.z), v3(0, 1, 0), v3(1, 0, 0), 0.9f, 0.1f, 0, 1, DARK);
    }
    /* debris: a fallen sign half sunk, a floating bench, planks */
    box_rot(v3(14.5f, WATER_Y - 0.1f, -4.5f), v3(2.2f, 0.08f, 1.0f), 0.5f, 0.0f, 0.35f, RUST);
    box_rot(v3(10.5f, WATER_Y + 0.02f, 3.5f), v3(1.8f, 0.12f, 0.45f), -0.3f, 0.05f, 0.08f, DARK);
    box_rot(v3(21.0f, WATER_Y, 6.0f), v3(3.0f, 0.06f, 0.25f), 1.1f, 0.0f, 0.02f, DARK);

    /* a clear umbrella someone left, leaning on the seat */
    {
        V3 tip = v3(-0.62f, 0.0f, 5.95f), top = v3(-0.90f, 0.86f, 5.82f);
        V3 d = vnorm(vsub(top, tip));
        Look clear = look(0.62f, 0.66f, 0.68f, M_PAINT, 0.12f);
        cyl(tip, top, 0.005f, CHROME);
        Look canopy = clear;
        canopy.param = 4.2f;
        cyl(vadd(tip, vmul(d, 0.12f)), vadd(tip, vmul(d, 0.66f)), 0.012f, canopy);
        cyl(vadd(tip, vmul(d, 0.66f)), vadd(tip, vmul(d, 0.72f)), 0.05f, clear);
        V3 hc = vadd(top, v3(0.035f, 0.02f, 0.0f));
        torus(hc, v3(0, 0, 1), v3(-1, 0, 0), 0.035f, 0.008f, 0.0f, 0.5f, clear);
    }

    /* where you can walk: the middle car's aisle and doorways */
    walkable(-0.84f, 0.84f, -9.7f, 9.7f, 0);
    for (int d = 0; d < 4; d++) {
        walkable(-1.36f, 1.36f, DOOR_Z[d] - 0.6f, DOOR_Z[d] + 0.6f, 0);
        walkable(1.2f, 1.75f, DOOR_Z[d] - 0.55f, DOOR_Z[d] + 0.55f, 1);
    }
}

/* ---- the hanging car ------------------------------------------------------------ */

static const V3 HANG_AT = { 44.0f, 13.0f, -1.5f };
static const V3 HANG_HALF = { 1.5f, 1.95f, 10.0f };
static M34 hang_m;   /* its frame this frame */

typedef struct Stream { float top[4], misc[4]; } Stream;
static Stream streams[64];
static int stream_count;

static void add_stream(V3 top, float width, float length, float bright, float kind) {
    if (stream_count == 64) return;
    Stream *s = &streams[stream_count++];
    s->top[0] = top.x, s->top[1] = top.y, s->top[2] = top.z, s->top[3] = width;
    s->misc[0] = length, s->misc[1] = (float)stream_count * 0.37f, s->misc[2] = bright, s->misc[3] = kind;
}

static void build_hanging(float t, int stream_start) {
    float yaw = 0.13f + 0.012f * sinf(t * 0.21f), roll = -0.17f + 0.01f * sinf(t * 0.27f + 1.0f), pitch = -0.08f;
    hang_m = m_rot(yaw, pitch, roll, HANG_AT);
    M34 saved = parent;
    parent = hang_m;
    /* the body: skin with window bands, green stripes, the roof with its units */
    float hx = HANG_HALF.x, hz = HANG_HALF.z;
    box(-hx, -1.95f, -hz, hx, -0.2f, hz, SKIN);
    box(-hx, 0.85f, -hz, hx, 1.45f, hz, SKIN);
    box(-hx + 0.02f, -0.2f, -hz + 0.02f, hx - 0.02f, 0.85f, hz - 0.02f, look(0.02f, 0.025f, 0.03f, M_DARK, 0.12f));
    for (float z = -9.4f; z < 9.5f; z += 1.6f)
        for (int e = -1; e <= 1; e += 2) box(e * hx - 0.02f, -0.2f, z - 0.12f, e * hx + 0.02f, 0.85f, z + 0.12f, SKIN);
    for (int e = -1; e <= 1; e += 2) {
        box(e * (hx + 0.005f) - 0.01f, -0.55f, -hz, e * (hx + 0.005f) + 0.01f, -0.4f, hz, GREEN);
        box(e * (hx + 0.005f) - 0.01f, 1.0f, -hz, e * (hx + 0.005f) + 0.01f, 1.08f, hz, GREEN);
        /* a few windows still lit, faintly */
        for (int k = 0; k < 3; k++) {
            float z = -6.0f + 5.5f * (float)k + e * 0.8f;
            box(e * (hx - 0.01f) - 0.005f, -0.1f, z - 0.6f, e * (hx - 0.01f) + 0.005f, 0.75f, z + 0.6f, glow(0.7f, 0.85f, 0.8f, 0.5f + 0.4f * (float)k));
        }
        quad(v3(e * (hx + 0.02f), -1.0f, 6.5f), v3(0, 0, -e * 0.9f), v3(0, 0.22f, 0), R_HANGNUM, look(0.8f, 0.8f, 0.8f, M_ATLAS, 0.5f));
    }
    box(-hx, 1.45f, -hz, hx, 1.8f, hz, SKIN);
    box(-0.8f, 1.8f, -6.5f, 0.8f, 2.2f, -4.0f, look(0.3f, 0.3f, 0.3f, M_STEEL, 0.5f));
    box(-0.8f, 1.8f, 4.0f, 0.8f, 2.2f, 6.5f, look(0.3f, 0.3f, 0.3f, M_STEEL, 0.5f));
    for (int e = -1; e <= 1; e += 2) box(-hx, -1.95f, e * hz - 0.04f, hx, 1.8f, e * hz + 0.04f, SKIN);
    /* tail lamps at the far end */
    box(-1.1f, -1.5f, hz + 0.04f, -0.8f, -1.3f, hz + 0.08f, glow(1.0f, 0.04f, 0.02f, 60));
    box(0.8f, -1.5f, hz + 0.04f, 1.1f, -1.3f, hz + 0.08f, glow(1.0f, 0.04f, 0.02f, 60));
    /* under the floor: equipment boxes, two bogies */
    box(-1.2f, -2.6f, -5.0f, 1.2f, -1.95f, 5.0f, DARK);
    for (int b = -1; b <= 1; b += 2) {
        float zb = b * 7.0f;
        box(-1.1f, -2.75f, zb - 1.3f, 1.1f, -2.05f, zb + 1.3f, look(0.05f, 0.04f, 0.035f, M_RUST, 0.8f));
        for (int w = -1; w <= 1; w += 2)
            for (int e = -1; e <= 1; e += 2)
                cyl(v3(e * 0.95f, -2.95f, zb + w * 1.05f), v3(e * 0.7f, -2.95f, zb + w * 1.05f), 0.43f, RUST);
    }
    parent = saved;
    /* cables to the ceiling from the roof's corners */
    for (int a = -1; a <= 1; a += 2)
        for (int b = -1; b <= 1; b += 2) {
            V3 p = m_point(hang_m, v3(a * 1.2f, 1.8f, b * 8.0f));
            cyl(p, v3(p.x + a * 0.8f, HALL_TOP, p.z + b * 1.5f), 0.035f, DARK);
        }
    /* water pouring off it: from the lower edge, the bogies, the ends */
    stream_count = stream_start;
    float zs[7] = { -8.6f, -5.2f, -2.4f, 0.8f, 3.9f, 6.8f, 9.2f };
    float flow[7] = { 0.5f, 0.15f, 0.35f, 0.1f, 0.45f, 0.2f, 0.3f };   /* uneven: some seams pour, some drip */
    for (int i = 0; i < 7; i++) {
        V3 p = m_point(hang_m, v3((i % 2) ? -1.45f : 1.45f, -1.95f, zs[i]));
        float len = p.y - WATER_Y;
        add_stream(p, 0.06f + 0.16f * flow[i], len, flow[i], 0);
        add_stream(v3(p.x, WATER_Y + 0.4f, p.z), 1.0f + 2.0f * flow[i], 0, 0.4f + flow[i], 1);
    }
    for (int b = -1; b <= 1; b += 2) {
        V3 p = m_point(hang_m, v3(0.2f, -2.9f, b * 7.0f));
        add_stream(p, 0.3f, p.y - WATER_Y, 0.9f, 0);
        add_stream(v3(p.x, WATER_Y + 0.5f, p.z), 2.6f, 0, 1.0f, 1);
    }
}

static void build_static_streams(void) {
    /* thin falls from the ceiling down the pillars' faces */
    float fx[6] = { 15, 30, 58, 72, 30, 58 };
    float fz[6] = { -12.4f, 12.4f, -12.4f, 12.4f, -12.4f, 12.4f };
    for (int i = 0; i < 6; i++) {
        float x = fx[i] - 2.0f + 1.3f * (float)(i % 3);
        add_stream(v3(x, HALL_TOP, fz[i]), 0.08f + 0.05f * (float)(i % 2), HALL_TOP - WATER_Y, 0.7f, 0);
        add_stream(v3(x, WATER_Y + 0.3f, fz[i]), 1.0f, 0, 0.6f, 1);
    }
    /* drips off the platform's edge girder */
    for (int i = 0; i < 5; i++) add_stream(v3(PLAT_FAR + 0.6f, 12.0f, -14.0f + 7.0f * (float)i), 0.05f, 12.0f - WATER_Y, 0.4f, 0);
}

#endif
