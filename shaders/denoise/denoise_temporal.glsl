#version 450
// Temporal accumulation: this frame joins each surface's history, found where
// the motion vector says the surface was last frame (four taps, each kept only
// if it saw the same surface at the expected depth and facing). The history
// is last frame's blurred result (recurrent), so each frame only needs to add
// a little. A fast history (4 frames) runs beside it: where the two disagree
// by more than the noise explains, the lighting changed (a shadow moved, a
// light came on) and the slow history is cut short there (anti-lag).
//
// target 0: the accumulated radiance (rgb), frames of history (a)
// target 1: the fast history (rgb)
// target 2: luminance moments (x mean, y mean of squares), hit distance (z)
layout(location = 0) out vec4 o_accum;
layout(location = 1) out vec4 o_fast;
layout(location = 2) out vec4 o_moments;

layout(set = 2, binding = 0) uniform sampler2D u_pre;
layout(set = 2, binding = 1) uniform sampler2D u_guide;
layout(set = 2, binding = 2) uniform sampler2D u_depth_motion;
layout(set = 2, binding = 3) uniform sampler2D u_prev_history;
layout(set = 2, binding = 4) uniform sampler2D u_prev_fast;
layout(set = 2, binding = 5) uniform sampler2D u_prev_moments;
layout(set = 2, binding = 6) uniform sampler2D u_prev_guide;
layout(set = 2, binding = 7) uniform sampler2D u_grad;
#include "common.glsl"

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 cur = texelFetch(u_pre, px, 0);
    vec4 gd = texelFetch(u_guide, px, 0);
    if (gd.z <= 0.0 || gd.w == 0.0) {
        o_accum = vec4(0.0), o_fast = vec4(0.0), o_moments = vec4(0.0);
        return;
    }
    vec4 dm = texelFetch(u_depth_motion, px, 0);
    float l = luminance(cur.rgb);   // unclamped: the moments must see the spikes to judge the next one
    vec3 n = oct_decode(gd.xy);

    vec3 slow = vec3(0.0), fast = vec3(0.0);
    vec4 mom = vec4(0.0);
    float len = 0.0, wsum = 0.0;
    if (frame.z < 0.5) {
        // Depth may change by this much from one pixel to the next here
        // (steep on walls seen edge on), so the test allows for it.
        vec2 g = texelFetch(u_grad, px, 0).xy;   // (roughness is in .z)
        float expect = dm.w > 0.0 ? dm.w : gd.z;
        float tol = 0.02 * expect + 1.5 * (abs(g.x) + abs(g.y)) * expect * expect;
        vec2 f = vec2(px) + dm.yz;
        ivec2 base = ivec2(floor(f));
        vec2 fr = f - vec2(base);
        for (int k = 0; k < 4; k++) {
            ivec2 o = ivec2(k & 1, k >> 1), q = base + o;
            if (!inside(q)) continue;
            vec4 pg = texelFetch(u_prev_guide, q, 0);
            if (pg.w != gd.w || abs(pg.z - expect) > tol || dot(oct_decode(pg.xy), n) < 0.9) continue;
            float w = (o.x == 1 ? fr.x : 1.0 - fr.x) * (o.y == 1 ? fr.y : 1.0 - fr.y);
            vec4 h = texelFetch(u_prev_history, q, 0);
            slow += h.rgb * w;
            len += h.a * w;
            fast += texelFetch(u_prev_fast, q, 0).rgb * w;
            mom += texelFetch(u_prev_moments, q, 0) * w;
            wsum += w;
        }
    }
    if (wsum > 0.05) {
        slow /= wsum, fast /= wsum, mom /= wsum, len /= wsum;
    } else {
        len = 0.0;
    }
    // Reflections on glossy surfaces don't move with the surface, so while it
    // moves on screen they keep a short history (the anti-lag can't tell a
    // sliding reflection from noise). Rough and still ones keep the longest.
    vec4 gr = texelFetch(u_grad, px, 0);
    float longest = pass.y;
    if (dot(dm.yz, dm.yz) > 0.01) longest = mix(4.0, pass.y, smoothstep(0.05, 0.7, gr.z));
    len = min(floor(len + 0.5) + 1.0, longest);

    // A firefly: far above anything this surface has been for the last
    // frames. Bounded, it can't leave a blotch for a second. Loose on purpose:
    // tighter bounds measured worse (they cut caustics and highlights).
    if (len > 4.0) {
        float sigma = sqrt(max(mom.y - mom.x * mom.x, 0.0));
        float bound = mom.x + 10.0 * sigma + 1.0 * mom.x + 1e-3;
        float lc = luminance(cur.rgb);
        if (lc > bound) cur.rgb *= bound / lc;
    }

    if (len > 1.0) {
        // The fast history averages ~4 frames, so its own noise is about half
        // a frame's; a difference beyond that (and a few percent) is real.
        float sigma = sqrt(max(mom.y - mom.x * mom.x, 0.0));
        float ls = luminance(slow), lf = luminance(fast);
        float allowed = 1.5 * sigma + 0.05 * max(ls, lf) + 1e-4;
        float d = abs(ls - lf);
        if (d > allowed) {
            float r = allowed / d;
            len = max(1.0, floor(len * r));
            slow = mix(fast, slow, r);
        }
    }
    float a = 1.0 / len;
    vec3 s = len > 1.0 ? mix(slow, cur.rgb, a) : cur.rgb;
    vec3 fa = len > 1.0 ? mix(fast, cur.rgb, max(a, 0.25)) : cur.rgb;
    float am = max(a, 0.1);   // the noise estimate follows the last ~10 frames
    vec2 m = len > 1.0 ? mix(mom.xy, vec2(l, l * l), am) : vec2(l, l * l);
    float hit = len > 1.0 ? mix(mom.z, cur.a, am) : cur.a;
    o_accum = vec4(s, len);
    o_fast = vec4(fa, 0.0);
    o_moments = vec4(m, hit, 0.0);
}
