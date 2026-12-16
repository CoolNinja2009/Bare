/* props.c: the meshes the room is made of, and the two hard ones a denoiser has to learn: foliage (many
 * small leaves that light shines through, swaying) and hair (thousands of strands thinner than a pixel).
 *
 * Hair is real geometry: thin three-sided tubes with normals around each strand, grown from a scalp in
 * clumps that drape over the head, so the network sees what a game's strands give a path tracer. A seed
 * picks the style (short to long, straight to curly, sparse to dense); a plant's seed picks its kind
 * (a few long blades, a leafy bush, a trailing plant). */
#include "pathtrace.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void *grow(void *p, int *cap, int need, size_t item) {
    if (need <= *cap) return p;
    int n = *cap ? *cap : 1024;
    while (n < need) n *= 2;
    void *q = realloc(p, (size_t)n * item);
    if (!q) abort();   /* an example: out of memory building meshes is the end */
    *cap = n;
    return q;
}

uint32_t mesh_vertex(Mesh *m, const float p[3], const float n[3]) {
    if (m->nv + 1 > m->cv) {   /* positions and normals share the capacity */
        int cap = m->cv;
        m->pos = grow(m->pos, &cap, m->nv + 1, 3 * sizeof(float));
        m->nrm = grow(m->nrm, &m->cv, m->nv + 1, 3 * sizeof(float));
    }
    for (int c = 0; c < 3; c++) m->pos[m->nv * 3 + c] = p[c], m->nrm[m->nv * 3 + c] = n ? n[c] : 0;
    return (uint32_t)m->nv++;
}

void mesh_tri(Mesh *m, uint32_t a, uint32_t b, uint32_t c) {
    m->idx = grow(m->idx, &m->ci, m->ni + 3, sizeof(uint32_t));
    m->idx[m->ni++] = a, m->idx[m->ni++] = b, m->idx[m->ni++] = c;
}

void mesh_free(Mesh *m) {
    free(m->pos), free(m->nrm), free(m->idx);
    memset(m, 0, sizeof *m);
}

void mesh_quad(Mesh *m, const float a[3], const float u[3], const float v[3]) {
    uint32_t first = 0;
    for (int k = 0; k < 4; k++) {
        float p[3];
        for (int c = 0; c < 3; c++) p[c] = a[c] + (k & 1 ? u[c] : 0) + (k & 2 ? v[c] : 0);
        uint32_t i = mesh_vertex(m, p, NULL);
        if (k == 0) first = i;
    }
    mesh_tri(m, first, first + 1, first + 3), mesh_tri(m, first, first + 3, first + 2);
}

void mesh_box(Mesh *m, float sx, float sy, float sz) {   /* centred on x and z, standing on y = 0 */
    float x = sx / 2, z = sz / 2;
    mesh_quad(m, (float[]){ -x, 0, z }, (float[]){ sx, 0, 0 }, (float[]){ 0, sy, 0 });
    mesh_quad(m, (float[]){ -x, 0, -z }, (float[]){ sx, 0, 0 }, (float[]){ 0, sy, 0 });
    mesh_quad(m, (float[]){ -x, 0, -z }, (float[]){ 0, 0, sz }, (float[]){ 0, sy, 0 });
    mesh_quad(m, (float[]){ x, 0, -z }, (float[]){ 0, 0, sz }, (float[]){ 0, sy, 0 });
    mesh_quad(m, (float[]){ -x, sy, -z }, (float[]){ sx, 0, 0 }, (float[]){ 0, 0, sz });
}

void mesh_sphere(Mesh *m, float r) {   /* centred on the origin, smooth normals */
    enum { SEG = 48, RINGS = 24 };
    uint32_t first = (uint32_t)m->nv;
    for (int j = 0; j <= RINGS; j++)
        for (int i = 0; i <= SEG; i++) {
            float th = (float)j / RINGS * 3.14159265f, ph = (float)i / SEG * 6.2831853f;
            float n[3] = { sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph) };
            mesh_vertex(m, (float[]){ n[0] * r, n[1] * r, n[2] * r }, n);
        }
    for (int j = 0; j < RINGS; j++)
        for (int i = 0; i < SEG; i++) {
            uint32_t a = first + (uint32_t)(j * (SEG + 1) + i), b = a + SEG + 1;
            mesh_tri(m, a, b, a + 1), mesh_tri(m, a + 1, b, b + 1);
        }
}

/* ---- small vector helpers ---- */

typedef struct V3 { float x, y, z; } V3;
static V3 v3(float x, float y, float z) { return (V3){ x, y, z }; }
static V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float len(V3 a) { return sqrtf(dot(a, a)); }
static V3 norm(V3 a) { float l = len(a); return l > 1e-12f ? mul(a, 1 / l) : v3(0, 1, 0); }
static V3 perp(V3 d) { return norm(cross(d, fabsf(d.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0))); }
static uint32_t vert(Mesh *m, V3 p, V3 n) {
    float a[3] = { p.x, p.y, p.z }, b[3] = { n.x, n.y, n.z };
    return mesh_vertex(m, a, b);
}

static uint64_t prng;
static float rnd(void) {   /* splitmix64, as dataset.c */
    uint64_t z = (prng += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return (float)(z >> 40) * (1.0f / 16777216.0f);
}
static float range(float a, float b) { return a + (b - a) * rnd(); }
static V3 rnd_unit(void) {
    float z = range(-1, 1), a = range(0, 6.2831853f), r = sqrtf(1 - z * z);
    return v3(r * cosf(a), z, r * sinf(a));
}

/* A tube along points c[0..n-1] with radii r[], `sides` around, normals pointing away from the axis. */
static void tube(Mesh *m, const V3 *c, const float *r, int n, int sides) {
    uint32_t first = (uint32_t)m->nv;
    V3 side = perp(sub(c[1], c[0]));
    for (int i = 0; i < n; i++) {
        V3 d = norm(sub(c[i < n - 1 ? i + 1 : i], c[i > 0 ? i - 1 : i]));
        side = norm(sub(side, mul(d, dot(side, d))));   /* carried along: no twist */
        V3 bin = cross(d, side);
        for (int k = 0; k < sides; k++) {
            float a = 6.2831853f * (float)k / (float)sides;
            V3 nn = add(mul(side, cosf(a)), mul(bin, sinf(a)));
            V3 p = add(c[i], mul(nn, r[i]));
            vert(m, p, nn);
        }
    }
    for (int i = 0; i + 1 < n; i++)
        for (int k = 0; k < sides; k++) {
            uint32_t a = first + (uint32_t)(i * sides + k), b = first + (uint32_t)(i * sides + (k + 1) % sides);
            mesh_tri(m, a, b, a + (uint32_t)sides), mesh_tri(m, b, b + (uint32_t)sides, a + (uint32_t)sides);
        }
}

/* ---- foliage ---- */

enum { LEAF_SEGS = 5 };

/* One leaf from `base` pointing `dir`, `length` long, folded along its midrib, drooping. 20 triangles. */
static void leaf(Mesh *m, V3 base, V3 dir, float length, float width, float droop, float fold) {
    V3 mid[LEAF_SEGS + 1], left[LEAF_SEGS + 1], right[LEAF_SEGS + 1];
    V3 p = base, d = norm(dir);
    V3 side = norm(cross(d, v3(0, 1, 0)));
    if (len(cross(d, v3(0, 1, 0))) < 1e-3f) side = v3(1, 0, 0);
    for (int j = 0; j <= LEAF_SEGS; j++) {
        float t = (float)j / LEAF_SEGS;
        float w = width * powf(sinf(3.14159265f * fminf(t * 0.9f + 0.1f, 1.0f)), 0.7f) * (j == LEAF_SEGS ? 0 : 1);
        V3 up = norm(cross(side, d));
        mid[j] = p;
        left[j] = add(add(p, mul(side, -w)), mul(up, fold * w));
        right[j] = add(add(p, mul(side, w)), mul(up, fold * w));
        d = norm(add(d, v3(0, -droop / LEAF_SEGS, 0)));
        p = add(p, mul(d, length / LEAF_SEGS));
    }
    uint32_t im[LEAF_SEGS + 1], il[LEAF_SEGS + 1], ir[LEAF_SEGS + 1];
    for (int j = 0; j <= LEAF_SEGS; j++) {
        V3 along = norm(sub(mid[j < LEAF_SEGS ? j + 1 : j], mid[j > 0 ? j - 1 : j]));
        V3 nl = norm(cross(sub(mid[j], left[j]), along)), nr = norm(cross(along, sub(right[j], mid[j])));
        V3 nm = norm(add(nl, nr));
        im[j] = vert(m, mid[j], nm);
        il[j] = vert(m, left[j], nl);
        ir[j] = vert(m, right[j], nr);
    }
    for (int j = 0; j < LEAF_SEGS; j++) {
        mesh_tri(m, im[j], il[j], im[j + 1]), mesh_tri(m, il[j], il[j + 1], im[j + 1]);
        mesh_tri(m, im[j], im[j + 1], ir[j]), mesh_tri(m, ir[j], im[j + 1], ir[j + 1]);
    }
}

/* A plant standing on y = 0 around the origin, up to about 0.8 m tall. */
void prop_plant(Mesh *m, int seed) {
    prng = 0x9A17ull * 1000003u + (uint64_t)seed;
    int kind = (int)(rnd() * 3);   /* 0 blades, 1 leafy bush, 2 trailing */
    int stems = kind == 0 ? (int)range(14, 40) : kind == 1 ? (int)range(6, 16) : (int)range(5, 10);
    float height = range(0.3f, 0.75f);
    float leaf_len = kind == 1 ? range(0.035f, 0.11f) : range(0.05f, 0.13f);
    float leaf_ratio = kind == 0 ? range(0.04f, 0.1f) : range(0.18f, 0.5f);
    float spacing = range(0.02f, 0.05f), droop = range(0.1f, 1.2f), fold = range(0.0f, 0.5f);
    float spread = kind == 2 ? range(0.6f, 1.1f) : range(0.15f, 0.6f);
    float bend = kind == 2 ? range(1.5f, 3.0f) : range(0.2f, 1.2f);
    enum { SEGS = 12 };
    for (int s = 0; s < stems; s++) {
        float az = range(0, 6.2831853f), tilt = spread * sqrtf(rnd());
        V3 d = v3(sinf(tilt) * cosf(az), cosf(tilt), sinf(tilt) * sinf(az));
        V3 p = v3(range(-0.03f, 0.03f), 0, range(-0.03f, 0.03f));
        float length = height * range(0.6f, 1.15f) / fmaxf(cosf(tilt), 0.5f);
        if (kind == 0) {   /* a blade: one long leaf from the ground */
            leaf(m, p, d, length, length * leaf_ratio * 0.5f, droop * 1.5f, fold);
            continue;
        }
        V3 c[SEGS + 1];
        float r[SEGS + 1];
        for (int i = 0; i <= SEGS; i++) {
            float t = (float)i / SEGS;
            c[i] = p, r[i] = range(0.003f, 0.0045f) * (1.0f - 0.7f * t);
            d = norm(add(d, v3(0, -bend * t / SEGS, 0)));
            p = add(p, mul(d, length / SEGS));
        }
        tube(m, c, r, SEGS + 1, 5);
        /* Leaves from a fifth of the way up, around the stem by the golden angle. */
        float along = length * 0.2f, turn = range(0, 6.2831853f);
        while (along < length) {
            float t = along / length * SEGS;
            int i = (int)t;
            if (i >= SEGS) break;
            V3 at = add(c[i], mul(sub(c[i + 1], c[i]), t - (float)i));
            V3 sd = norm(sub(c[i + 1], c[i])), q = perp(sd), qb = cross(sd, q);
            V3 out = add(mul(q, cosf(turn)), mul(qb, sinf(turn)));
            V3 ld = norm(add(out, mul(sd, range(0.3f, 0.9f))));
            float ll = leaf_len * range(0.7f, 1.2f) * (0.6f + 0.4f * (1 - along / length));
            leaf(m, at, ld, ll, ll * leaf_ratio, droop, fold);
            along += spacing * range(0.7f, 1.3f), turn += 2.39996f;
        }
    }
}

/* ---- hair ---- */

static V3 push_out(V3 p, float radius, float floor_y) {   /* off the head and above what it stands on */
    float l = len(p);
    if (l < radius) p = mul(p, radius / fmaxf(l, 1e-6f));
    if (p.y < floor_y) p.y = floor_y;
    return p;
}

/* A head of radius `radius` at the origin, facing +z, and its hair: clumps of strands rooted on the
 * scalp, falling under gravity, kept outside the head and above y = -0.92 radius (what it stands on). */
typedef struct HairStyle {
    float length, curl, curl_freq, clumping, frizz, thick, lift, gravity;
    int strands, clumps, segs;
} HairStyle;

static HairStyle hair_style(int seed, float radius) {
    prng = 0x4A12ull * 1000003u + (uint64_t)seed;
    HairStyle h;
    h.length = radius * (rnd() < 0.3f ? range(0.4f, 1.2f) : range(1.2f, 3.6f));
    h.strands = (int)range(12000, 22000);
    h.clumps = (int)range(150, 500);
    h.curl = rnd() < 0.4f ? range(0.004f, 0.025f) : 0, h.curl_freq = range(2, 7);
    h.clumping = range(0.15f, 0.6f), h.frizz = range(0.0f, 0.004f);
    h.thick = range(0.0002f, 0.0004f), h.lift = range(0.03f, 0.3f), h.gravity = range(0.3f, 1.2f);
    h.segs = h.length > radius * 2 || h.curl > 0 ? 14 : 9;
    return h;
}

int prop_hair_triangles(int seed) { return hair_style(seed, PT_HEAD_RADIUS).segs * 3 * 2; }

void prop_hair(Mesh *head, Mesh *hair, int seed, float radius) {
    mesh_sphere(head, radius);
    HairStyle st = hair_style(seed, radius);
    float length = st.length, curl = st.curl, curl_freq = st.curl_freq, clumping = st.clumping, frizz = st.frizz;
    float thick = st.thick, lift = st.lift, gravity = st.gravity;
    int strands = st.strands, clumps = st.clumps, segs = st.segs;
    float floor_y = -0.92f * radius;
    enum { MAX_SEGS = 15 };

    /* Roots: the scalp is above the ears all round, down to the nape at the back, not on the face. */
    #define ON_SCALP(n) ((n).y > -0.15f && !((n).z > 0.25f && (n).y < 0.55f) && !((n).z > -0.3f && (n).y < 0.1f))
    V3 *guide = malloc(sizeof(V3) * (size_t)clumps * (MAX_SEGS + 1));
    V3 *groot = malloc(sizeof(V3) * (size_t)clumps);
    if (!guide || !groot) abort();
    for (int g = 0; g < clumps; g++) {
        V3 n;
        do n = rnd_unit(); while (!ON_SCALP(n));
        groot[g] = n;
        /* It leaves the scalp lying along it, combed down and back from the crown, lifted a little. */
        V3 flow = v3(n.x * 0.5f, -1, n.z * 0.5f - 0.3f);
        V3 d = norm(add(norm(sub(flow, mul(n, dot(flow, n)))), mul(n, lift)));
        V3 p = mul(n, radius);
        for (int i = 0; i <= segs; i++) {
            guide[g * (MAX_SEGS + 1) + i] = p;
            d = norm(add(d, v3(range(-0.12f, 0.12f), -gravity * 0.4f, range(-0.12f, 0.12f))));
            V3 q = push_out(add(p, mul(d, length / segs)), radius * 1.02f, floor_y);
            d = norm(sub(q, p)), p = q;   /* draped over the head: on along the way it went */
        }
    }
    for (int s = 0; s < strands; s++) {
        V3 n;
        do n = rnd_unit(); while (!ON_SCALP(n));
        int best = 0;
        float bd = 1e9f;
        for (int g = 0; g < clumps; g++) {
            float dd = len(sub(n, groot[g]));
            if (dd < bd) bd = dd, best = g;
        }
        V3 offset = sub(mul(n, radius), guide[best * (MAX_SEGS + 1)]);
        V3 c[MAX_SEGS + 1];
        float r[MAX_SEGS + 1];
        float ph = range(0, 6.2831853f), my_len = range(0.75f, 1.0f);
        V3 jit = mul(rnd_unit(), frizz);
        for (int i = 0; i <= segs; i++) {
            float t = (float)i / segs * my_len;
            float ft = t * segs;
            int i0 = (int)ft < segs ? (int)ft : segs - 1;
            V3 a = guide[best * (MAX_SEGS + 1) + i0], b = guide[best * (MAX_SEGS + 1) + i0 + 1];
            V3 g = add(a, mul(sub(b, a), ft - (float)i0));
            V3 p = add(g, mul(offset, 1 - clumping * t));
            if (curl > 0 && i > 0) {
                V3 dir = norm(sub(b, a)), q = perp(dir), qb = cross(dir, q);
                float a2 = curl_freq * 6.2831853f * t + ph;
                p = add(p, mul(add(mul(q, cosf(a2)), mul(qb, sinf(a2))), curl * t));
            }
            p = add(p, mul(jit, t));
            c[i] = push_out(p, radius * (i == 0 ? 0.99f : 1.01f), floor_y);
            r[i] = thick * (1.0f - 0.7f * t);
        }
        tube(hair, c, r, segs + 1, 3);
    }
    #undef ON_SCALP
    free(guide), free(groot);
}
