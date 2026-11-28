#version 450
// Temporal accumulation: this frame joins each surface's history, found where
// the motion vector says it was last frame (four taps, each kept only if it
// saw the same surface at the expected depth and facing). The history is last
// frame's blurred result (recurrent), so each frame only needs to add a little.
// A fast history (4 frames) runs beside it: where the two disagree by more
// than the noise explains, the lighting changed (a shadow moved, a light came
// on) and the slow history is cut short there (anti-lag).
//
// Specular light moves with what the surface reflects, not with the surface:
// its history is found by the reflection's motion (virtual motion) on smooth
// surfaces, by the surface's on rough ones (a blurry reflection barely moves),
// a blend between. If what's there isn't the same surface facing the same way,
// it falls back to the surface's motion with a short history.
//
// targets 0, 1: the accumulated radiance (rgb), frames of history (a): diffuse, specular
// targets 2, 3: the fast histories (rgb)
// targets 4, 5: luminance moments (x mean, y mean of squares), hit distance (z)
layout(location = 0) out vec4 o_accum_d;
layout(location = 1) out vec4 o_accum_s;
layout(location = 2) out vec4 o_fast_d;
layout(location = 3) out vec4 o_fast_s;
layout(location = 4) out vec4 o_moments_d;
layout(location = 5) out vec4 o_moments_s;

layout(set = 2, binding = 0) uniform sampler2D u_pre_d;
layout(set = 2, binding = 1) uniform sampler2D u_pre_s;
layout(set = 2, binding = 2) uniform sampler2D u_guide;
layout(set = 2, binding = 3) uniform sampler2D u_depth_motion;
layout(set = 2, binding = 4) uniform sampler2D u_reflection_motion;
layout(set = 2, binding = 5) uniform sampler2D u_grad;
layout(set = 2, binding = 6) uniform sampler2D u_prev_guide;
layout(set = 2, binding = 7) uniform sampler2D u_prev_history_d;
layout(set = 2, binding = 8) uniform sampler2D u_prev_history_s;
layout(set = 2, binding = 9) uniform sampler2D u_prev_fast_d;
layout(set = 2, binding = 10) uniform sampler2D u_prev_fast_s;
layout(set = 2, binding = 11) uniform sampler2D u_prev_moments_d;
layout(set = 2, binding = 12) uniform sampler2D u_prev_moments_s;
#include "common.glsl"

struct History { vec3 slow, fast; vec4 moments; float len, weight; };

// Last frame's history at this pixel + motion. With a depth tolerance it must
// be this very point; without one (tol < 0) only the same surface facing
// nearly the same way (virtual motion lands on another point of it).
History gather(sampler2D hist, sampler2D fast, sampler2D mom, ivec2 px, vec2 motion, vec4 gd, vec3 n,
               float expect, float tol, float min_dot) {
    History h = History(vec3(0.0), vec3(0.0), vec4(0.0), 0.0, 0.0);
    vec2 f = vec2(px) + motion;
    ivec2 base = ivec2(floor(f));
    vec2 fr = f - vec2(base);
    for (int k = 0; k < 4; k++) {
        ivec2 o = ivec2(k & 1, k >> 1), q = base + o;
        if (!inside(q)) continue;
        vec4 pg = texelFetch(u_prev_guide, q, 0);
        if (pg.w != gd.w || (tol >= 0.0 && abs(pg.z - expect) > tol) || dot(oct_decode(pg.xy), n) < min_dot) continue;
        float w = (o.x == 1 ? fr.x : 1.0 - fr.x) * (o.y == 1 ? fr.y : 1.0 - fr.y);
        vec4 v = texelFetch(hist, q, 0);
        h.slow += v.rgb * w;
        h.len += v.a * w;
        h.fast += texelFetch(fast, q, 0).rgb * w;
        h.moments += texelFetch(mom, q, 0) * w;
        h.weight += w;
    }
    if (h.weight > 0.05) {
        h.slow /= h.weight, h.fast /= h.weight, h.moments /= h.weight, h.len /= h.weight;
    } else {
        h.len = 0.0;
    }
    return h;
}

// This frame's sample into the history: anti-lag, a loose firefly bound, the
// running means.
void accumulate(vec4 cur, History h, float longest, out vec4 accum, out vec4 fast, out vec4 moments) {
    float l = luminance(cur.rgb);   // unclamped: the moments must see the spikes to judge the next one
    float len = min(floor(h.len + 0.5) + 1.0, longest);
    vec3 slow = h.slow;
    vec4 mom = h.moments;
    float sigma = sqrt(max(mom.y - mom.x * mom.x, 0.0));
    // A firefly: far above anything this surface has been for the last
    // frames. Bounded, it can't leave a blotch for a second. Loose on purpose:
    // tighter bounds measured worse (they cut caustics and highlights).
    vec3 c = cur.rgb;
    if (len > 4.0) {
        float bound = mom.x + 10.0 * sigma + 1.0 * mom.x + 1e-3;
        if (l > bound) c *= bound / l;
    }
    if (len > 1.0) {
        // The fast history averages ~4 frames, so its own noise is about half
        // a frame's; a difference beyond that (and a few percent) is real.
        float ls = luminance(slow), lf = luminance(h.fast);
        float allowed = 1.5 * sigma + 0.05 * max(ls, lf) + 1e-4;
        float d = abs(ls - lf);
        if (d > allowed) {
            float r = allowed / d;
            len = max(1.0, floor(len * r));
            slow = mix(h.fast, slow, r);
        }
    }
    float a = 1.0 / len, am = max(a, 0.1);   // the noise estimate follows the last ~10 frames
    accum = vec4(len > 1.0 ? mix(slow, c, a) : c, len);
    fast = vec4(len > 1.0 ? mix(h.fast, c, max(a, 0.25)) : c, 0.0);
    moments = vec4(len > 1.0 ? mix(mom.xy, vec2(l, l * l), am) : vec2(l, l * l),
                   len > 1.0 ? mix(mom.z, cur.a, am) : cur.a, 0.0);
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 gd = texelFetch(u_guide, px, 0);
    if (gd.z <= 0.0 || gd.w == 0.0) {
        o_accum_d = o_accum_s = o_fast_d = o_fast_s = o_moments_d = o_moments_s = vec4(0.0);
        return;
    }
    vec4 dm = texelFetch(u_depth_motion, px, 0);
    vec2 vm = texelFetch(u_reflection_motion, px, 0).xy;
    if (abs(vm.x) > 2e4) vm = dm.yz;   // no virtual motion given: the surface's
    vec4 gr = texelFetch(u_grad, px, 0);
    vec3 n = oct_decode(gd.xy);
    float roughness = gr.z;
    bool reset = frame.z > 0.5;

    // Depth may change by this much from one pixel to the next here (steep on
    // walls seen edge on), so the test allows for it.
    float expect = dm.w > 0.0 ? dm.w : gd.z;
    float tol = 0.02 * expect + 1.5 * (abs(gr.x) + abs(gr.y)) * expect * expect;
    History none = History(vec3(0.0), vec3(0.0), vec4(0.0), 0.0, 0.0);

    History hd = reset ? none : gather(u_prev_history_d, u_prev_fast_d, u_prev_moments_d, px, dm.yz, gd, n,
                                       expect, tol, 0.9);
    accumulate(texelFetch(u_pre_d, px, 0), hd, pass.y, o_accum_d, o_fast_d, o_moments_d);

    // Specular: by the reflection's motion on smooth surfaces, the surface's on rough ones.
    float follow = smoothstep(0.25, 0.65, roughness);   // 0 = reflection, 1 = surface
    vec2 sm = mix(vm, dm.yz, follow);
    bool moving = dot(dm.yz, dm.yz) > 0.01 || dot(vm, vm) > 0.01;
    float longest = pass.y;
    History hs = none;
    if (!reset) {
        hs = gather(u_prev_history_s, u_prev_fast_s, u_prev_moments_s, px, sm, gd, n, expect,
                    follow > 0.99 ? tol : -1.0, 0.95);
        if (hs.weight <= 0.05) {   // not found there: the surface's own spot, briefly
            hs = gather(u_prev_history_s, u_prev_fast_s, u_prev_moments_s, px, dm.yz, gd, n, expect, tol, 0.9);
            if (moving) longest = 4.0;
        } else if (moving) {
            // Even followed, a moving reflection changes a little: smooth
            // ones keep a shorter history (the anti-lag does the rest).
            longest = mix(16.0, pass.y, smoothstep(0.05, 0.6, roughness));
        }
    }
    accumulate(texelFetch(u_pre_s, px, 0), hs, longest, o_accum_s, o_fast_s, o_moments_s);
}
