#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// geo.glsl: everything solid (a program for bare_draw). The scene is made of
// instances of four shapes, built here from gl_VertexIndex: a box, a cylinder
// (tapering, with caps), a torus (or an arc of one) and a quad (pictures from
// the atlas). Each instance carries an affine matrix, a colour, a material and
// its params. The fragment half lights the surface (the tubes, the lamps, the
// beam) and writes it with its normal, roughness and reflectance, which
// compose.glsl uses for reflections, ambient occlusion and fog.
//
// Input 0: the atlas of signs and posters (lt_signs.h).

#define M_PAINT 0.0
#define M_STEEL 1.0
#define M_CHROME 2.0
#define M_FABRIC 3.0
#define M_FLOOR 4.0
#define M_EMISSIVE 5.0
#define M_CONCRETE 6.0
#define M_TILE 7.0
#define M_WATER 8.0
#define M_RUST 9.0
#define M_ATLAS 10.0
#define M_RUBBER 11.0
#define M_YELLOW 12.0
#define M_DARK 13.0
#define M_CEILING 14.0
#define M_LCD 15.0
#define M_SKIN 16.0

#ifdef BARE_VERTEX
layout(location = 0) in vec4 i_m0;   // the matrix's rows (local to world)
layout(location = 1) in vec4 i_m1;
layout(location = 2) in vec4 i_m2;
layout(location = 3) in vec4 i_col;  // rgb, material
layout(location = 4) in vec4 i_par;  // roughness, emission, -, shape param
layout(location = 5) in vec4 i_uv;   // quads: the atlas rectangle; tori: arc start, end (turns)

layout(location = 0) out vec3 v_pos;
layout(location = 1) out vec3 v_nrm;
layout(location = 2) flat out vec4 v_col;   // per instance: flat, so ids compare exactly
layout(location = 3) flat out vec4 v_par;   // per instance: flat, so ids compare exactly
layout(location = 4) out vec2 v_uv;
layout(location = 5) out vec3 v_local;

void main() {
    int shape = int(uShape.x);
    int v = gl_VertexIndex;
    vec3 p = vec3(0.0), n = vec3(0.0, 0.0, 1.0);
    vec2 uv = vec2(0.0);
    if (shape == 0) {
        const ivec3 axes[6] = ivec3[](ivec3(0, 1, 2), ivec3(1, 2, 0), ivec3(2, 0, 1), ivec3(1, 0, 2), ivec3(2, 1, 0), ivec3(0, 2, 1));
        const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));
        int face = v / 6;
        vec2 c = corners[v % 6];
        ivec3 a = axes[face];
        float s = face < 3 ? 1.0 : -1.0;
        p[a.x] = c.x * 0.5, p[a.y] = c.y * 0.5, p[a.z] = 0.5 * s;
        n = vec3(0.0); n[a.z] = s;
        uv = c * 0.5 + 0.5;
    } else if (shape == 1) {
        int S = int(uShape.y);
        float taper = i_par.w > 0.0 ? i_par.w : 1.0;
        if (v < S * 6) {
            const ivec2 C[6] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(0, 1), ivec2(0, 1), ivec2(1, 0), ivec2(1, 1));
            ivec2 c = C[v % 6];
            float th = TAU * float(v / 6 + c.x) / float(S);
            float r = 0.5 * mix(1.0, taper, float(c.y));
            p = vec3(cos(th) * r, float(c.y) - 0.5, sin(th) * r);
            n = vec3(cos(th), 0.5 * (1.0 - taper), sin(th));
            uv = vec2(float(v / 6 + c.x) / float(S), float(c.y));
        } else {
            int w = v - S * 6;
            int cap = w / (S * 3), tri = (w % (S * 3)) / 3, k = w % 3;
            float y = cap == 0 ? -0.5 : 0.5;
            float r = 0.5 * (cap == 0 ? 1.0 : taper);
            int corner = cap == 0 ? (k == 1 ? tri + 1 : tri) : (k == 1 ? tri : tri + 1);
            float th = TAU * float(corner) / float(S);
            p = k == 0 ? vec3(0.0, y, 0.0) : vec3(cos(th) * r, y, sin(th) * r);
            n = vec3(0.0, y * 2.0, 0.0);
        }
    } else if (shape == 2) {
        int M = int(uShape.y), m = int(uShape.z);
        const ivec2 C[6] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(0, 1), ivec2(0, 1), ivec2(1, 0), ivec2(1, 1));
        int q = v / 6;
        ivec2 c = C[v % 6];
        float a0 = i_uv.x, a1 = i_uv.y > i_uv.x ? i_uv.y : i_uv.x + 1.0;
        float th = TAU * mix(a0, a1, float(q / m + c.x) / float(M));
        float ph = TAU * float(q % m + c.y) / float(m);
        float r = 0.5 * i_par.w, R = 0.5 - r;
        p = vec3((R + r * cos(ph)) * cos(th), (R + r * cos(ph)) * sin(th), r * sin(ph));
        n = vec3(cos(ph) * cos(th), cos(ph) * sin(th), sin(ph));
    } else {
        const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));
        vec2 c = corners[v % 6];
        p = vec3(c * 0.5, 0.0);
        uv = vec2(c.x * 0.5 + 0.5, 0.5 - c.y * 0.5);
    }
    mat3 m3 = mat3(vec3(i_m0.x, i_m1.x, i_m2.x), vec3(i_m0.y, i_m1.y, i_m2.y), vec3(i_m0.z, i_m1.z, i_m2.z));
    vec3 wp = vec3(dot(i_m0, vec4(p, 1.0)), dot(i_m1, vec4(p, 1.0)), dot(i_m2, vec4(p, 1.0)));
    v_pos = wp;
    v_nrm = normalize(transpose(inverse(m3)) * n);
    v_col = i_col;
    v_par = i_par;
    v_uv = shape == 3 ? mix(i_uv.xy, i_uv.zw, uv) : uv;
    v_local = p;
    gl_Position = project(wp);
}

#else
layout(set = 2, binding = 0) uniform sampler2D uAtlas;
layout(location = 0) in vec3 v_pos;
layout(location = 1) in vec3 v_nrm;
layout(location = 2) flat in vec4 v_col;   // per instance: flat, so ids compare exactly
layout(location = 3) flat in vec4 v_par;   // per instance: flat, so ids compare exactly
layout(location = 4) in vec2 v_uv;
layout(location = 5) in vec3 v_local;
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_gbuf;   // octahedral normal, roughness (2: emissive), reflectance for SSR

// Rain on standing water: rings from drops landing at random, two sizes. Returns the slope.
vec2 ripples(vec2 p, float t, float amount) {
    vec2 g = vec2(0.0);
    for (int layer = 0; layer < 2; layer++) {
        float scale = layer == 0 ? 4.5 : 7.5;   // rings 10-25 cm across, as drops make
        vec2 q = p * scale + float(layer) * 7.3;
        vec2 cell = floor(q);
        for (int j = -1; j <= 1; j++)
            for (int i = -1; i <= 1; i++) {
                vec2 c = cell + vec2(i, j);
                vec2 h = hash22(c + float(layer) * 31.0);
                vec2 centre = c + 0.15 + 0.7 * h;
                float age = fract(t * (0.9 + 0.5 * h.x) + h.y);
                vec2 d = q - centre;
                float r = length(d);
                float x = r - age * 1.1;
                float ring = sin(x * 26.0) * exp(-x * x * 90.0) * (1.0 - age) * (1.0 - age);
                g += d / max(r, 1e-3) * ring * (hash21(c * 1.7) < amount ? 1.0 : 0.0);
            }
    }
    return g * 0.15;
}

// Fine detail fades to its average where a pixel covers more than a cycle of it (no sparkle).
float aa(float freq) { return 1.0 - smoothstep(0.25, 0.9, length(fwidth(v_pos)) * freq); }

void main() {
    vec3 P = v_pos;
    vec3 N = normalize(v_nrm);
    vec3 V = normalize(uCam.xyz - P);
    if (dot(N, V) < 0.0 && int(uShape.x) == 3) N = -N;   // quads show from both sides
    float mat = v_col.w;
    vec3 base = v_col.rgb;
    float rough = v_par.x > 0.0 ? v_par.x : 0.5;
    float metal = 0.0, ssr = 0.0;
    vec3 emit = vec3(0.0);
    float t = uFwd.w;

    if (mat == M_PAINT || mat == M_CEILING) {
        float g = fbm3(P * vec3(3.0, 1.5, 3.0));
        float drip = noise2(vec2(P.x * 9.0 + P.z * 9.0, P.y * 0.6)) * smoothstep(1.4, 0.2, P.y);
        base *= 0.82 + 0.3 * g - 0.18 * drip;
        rough = mix(rough, 0.8, g * 0.5);
    } else if (mat == M_STEEL || mat == M_SKIN) {
        float brush = mix(0.5, noise2(vec2((P.x + P.z) * 90.0, P.y * 3.0)), aa(90.0)) * 0.5
                    + mix(0.5, noise2(vec2((P.x + P.z) * 21.0, P.y * 0.9)), aa(21.0)) * 0.5;
        float grime = fbm3(P * 2.2);
        base *= 0.78 + 0.32 * brush - 0.25 * grime * smoothstep(1.2, 0.0, P.y - (mat == M_SKIN ? -2.0 : 0.0));
        rough = clamp(rough + 0.12 * (brush - 0.5) + 0.2 * grime, 0.12, 0.8);
        metal = 1.0;
    } else if (mat == M_CHROME) {
        metal = 1.0;
        rough = clamp(rough + 0.08 * mix(0.5, noise2(P.xz * 40.0 + P.y * 13.0), aa(40.0)), 0.05, 0.6);
    } else if (mat == M_FABRIC) {
        float weave = mix(0.5, noise2(P.zy * 160.0), aa(160.0)) * 0.5 + noise2(P.xz * 9.0) * 0.5;
        base *= 0.75 + 0.5 * weave;
        rough = 0.95;
    } else if (mat == M_FLOOR) {
        float speck = mix(0.11, step(0.82, hash21(floor(P.xz * 200.0))), aa(200.0)) * 0.6 + 0.6 * mix(0.5, noise2(P.xz * 70.0), aa(70.0));
        float wear = fbm2(P.xz * vec2(2.5, 0.6));
        base *= 0.55 + 0.6 * speck + 0.25 * wear;
        float wet = smoothstep(0.35, 0.75, fbm2(P.xz * vec2(1.3, 0.35) + 3.1));
        rough = mix(0.24, 0.10, wet);
        ssr = mix(0.03, 0.05, wet);
    } else if (mat == M_EMISSIVE) {
        float level = v_par.w > 0.5 ? tubeAt(P) : 1.0;
        emit = base * v_par.y * level * (v_par.z > 0.5 ? uCounts.w : 1.0);
        base = vec3(0.02);
    } else if (mat == M_CONCRETE) {
        vec2 panel = fract(vec2(P.x + P.z, P.y) / vec2(1.8, 0.9));
        float seam = 1.0 - min(smoothstep(0.0, 0.012, panel.x) * smoothstep(1.0, 0.988, panel.x),
                               smoothstep(0.0, 0.02, panel.y) * smoothstep(1.0, 0.98, panel.y));
        float stain = fbm3(vec3(P.x * 1.7, P.y * 0.15, P.z * 1.7));
        float streak = noise2(vec2((P.x + P.z) * 5.0, P.y * 0.25));
        base *= (0.6 + 0.6 * fbm3(P * 1.3)) * (1.0 - 0.45 * stain * streak) * (1.0 - 0.35 * seam);
        float wet = 1.0 - smoothstep(uHangSize.w + 0.2, uHangSize.w + 3.0, P.y) + 0.6 * streak * stain;
        wet = clamp(wet, 0.0, 1.0);
        base *= 1.0 - 0.4 * wet;
        rough = mix(0.85, 0.35, wet);
        ssr = 0.03 * wet;
    } else if (mat == M_TILE) {
        vec2 q = P.xz / 0.3;
        vec2 f = fract(q);
        float grout = 1.0 - smoothstep(0.0, 0.03, min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y)));
        float tile = hash21(floor(q));
        base *= (0.75 + 0.4 * tile) * (1.0 - 0.6 * grout) * (0.7 + 0.5 * fbm2(P.xz * 0.7));
        float puddle = smoothstep(0.42, 0.6, fbm2(P.xz * 0.35 + 7.0));
        base *= 1.0 - 0.45 * puddle;
        rough = mix(0.38, 0.04, puddle);
        ssr = mix(0.03, 0.06, puddle);
        vec2 g = ripples(P.xz, t, 0.5 * uCounts.y) * puddle;
        N = normalize(N + vec3(g.x, 0.0, g.y));
    } else if (mat == M_WATER) {
        float slow = fbm2(P.xz * 0.15 + t * 0.03);
        vec2 sw = vec2(noise2(P.xz * 0.6 + vec2(t * 0.2, 0.0)), noise2(P.xz * 0.6 + vec2(0.0, t * 0.17) + 5.0)) - 0.5;
        vec2 g = ripples(P.xz * 0.8, t * 1.2, uCounts.y) + sw * 0.18;
        N = normalize(vec3(g.x, 1.0, g.y));
        base = vec3(0.004, 0.007, 0.008) * (0.7 + 0.6 * slow);
        rough = 0.06;
        ssr = 0.02;
    } else if (mat == M_RUST) {
        float r = fbm3(P * 4.0);
        base = mix(vec3(0.09, 0.035, 0.015), vec3(0.22, 0.09, 0.03), r) * (0.6 + 0.6 * noise3(P * 23.0));
        rough = 0.85;
    } else if (mat == M_ATLAS || mat == M_LCD) {
        vec2 uv = v_uv;
        if (mat == M_LCD) {
            // the line display: "???" until the train has arrived; tearing while it changes
            float alt = uState.y;
            float row = floor(v_uv.y * 512.0 / 6.0);
            if (uState.w > 0.0) alt = step(0.5, hash21(vec2(row, floor(t * 24.0)))) ;
            uv.y += alt * v_par.w;
            if (uState.w > 0.0) uv.x += (hash21(vec2(row, floor(t * 30.0))) - 0.5) * 0.03 * uState.w;
        }
        vec4 tex = texture(uAtlas, uv);
        base = tex.rgb * base;
        if (mat == M_ATLAS && v_par.w > 0.0) {
            // rust and peeling paint, heavier towards the bottom and the right edge
            vec2 lp = (v_local.xy + 0.5);
            float r = fbm2(lp * vec2(9.0, 5.0) + 3.3) + 0.35 * (1.0 - lp.y) + 0.45 * smoothstep(0.6, 1.0, lp.x) * fbm2(lp * 14.0);
            float rust = smoothstep(0.88, 1.05, r * v_par.w * 1.1);
            float streak = smoothstep(0.55, 0.8, noise2(vec2(lp.x * 40.0, lp.y * 2.0))) * (1.0 - lp.y) * v_par.w;
            vec3 rc = mix(vec3(0.16, 0.06, 0.02), vec3(0.32, 0.12, 0.04), noise2(lp * 60.0));
            base = mix(base, rc, clamp(rust + streak * 0.5, 0.0, 1.0));
            base *= 0.75 + 0.25 * fbm2(lp * 20.0);
            rough = mix(0.55, 0.9, rust);
        }
        if (v_par.y > 0.0) emit = tex.rgb * v_par.y * (mat == M_LCD ? (1.0 - 0.3 * uState.w * hash11(floor(t * 40.0))) : 1.0);
    } else if (mat == M_RUBBER) {
        rough = 0.7;
    } else if (mat == M_YELLOW) {
        vec2 q = fract(P.xz / 0.05) - 0.5;
        float dot_ = mix(0.3, 1.0 - smoothstep(0.25, 0.32, length(q)), aa(20.0));
        base *= 0.8 + 0.25 * dot_ - 0.3 * fbm2(P.xz * 3.0);
        rough = 0.6;
        ssr = 0.02;
    } else if (mat == M_DARK) {
        base *= 0.7 + 0.5 * fbm3(P * 3.0);
        rough = 0.55;
    }

    Surface s;
    s.P = P; s.N = N; s.V = V;
    s.albedo = base * (1.0 - metal);
    s.f0 = mix(vec3(mat == M_WATER ? 0.02 : 0.04), base, metal);
    s.rough = rough;

    vec3 c = emit;
    if (mat != M_EMISSIVE) {
        c += trainLight(s) + pointLights(s) + beamLight(s);
        // what bounces around: the car's cream walls inside, the dark hall outside
        float inside = insideCar(P);
        vec3 amb = inside > 0.5 ? vec3(0.05, 0.052, 0.044) * (0.75 + 0.25 * N.y) * (P.y > 2.0 ? 2.2 : 1.0)
                                : vec3(0.014, 0.021, 0.03) * (0.6 + 0.4 * N.y);
        if (inside < 0.5 && P.x > CAR_OUT && P.x < 8.0) amb += vec3(0.012, 0.009, 0.006) * (1.0 - smoothstep(2.0, 8.0, P.x));
        // the skylight's bounce: off the water and the walls, cold, across the whole hall
        amb += uBeamCol.rgb * (0.0025 * (1.0 - smoothstep(4.0, 30.0, length(P.xz - uBeam.xz)))
                             + 0.007 * (1.0 - smoothstep(10.0, 70.0, length(P.xz - uBeam.xz))) * step(PLAT_X + 2.0, P.x));
        c += amb * (s.albedo + s.f0 * 0.5);
    }
    o_color = vec4(c, 1.0);
    o_gbuf = vec4(octEncode(N), mat == M_EMISSIVE || (v_par.y > 0.0) ? 2.0 : rough, ssr);
}
#endif
