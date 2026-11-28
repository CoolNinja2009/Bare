#version 450
// Resolve: the filtered light times albedo, plus emission, then temporal
// antialiasing: last frame's result (Catmull-Rom, at the motion vector)
// clamped to this frame's 3x3 neighbourhood in YCoCg, blended in. The trace
// jitters its rays inside the pixel, so edges average out over frames, and the
// clamp stops anything the filters left from ghosting. Debug views skip it.
//
// target 0: the picture, linear HDR
layout(location = 0) out vec4 o_color;

layout(set = 2, binding = 0) uniform sampler2D u_history;
layout(set = 2, binding = 1) uniform sampler2D u_albedo;
layout(set = 2, binding = 2) uniform sampler2D u_emission;
layout(set = 2, binding = 3) uniform sampler2D u_guide;
layout(set = 2, binding = 4) uniform sampler2D u_depth_motion;
layout(set = 2, binding = 5) uniform sampler2D u_prev;        // last frame's result (filtered)
layout(set = 2, binding = 6) uniform sampler2D u_prev_guide;
layout(set = 2, binding = 7) uniform sampler2D u_diffuse;     // the raw input, for the views
layout(set = 2, binding = 8) uniform sampler2D u_moments;
#include "common.glsl"

vec3 color_at(ivec2 q) {
    q = clamp(q, ivec2(0), ivec2(size.xy) - 1);
    return texelFetch(u_history, q, 0).rgb * texelFetch(u_albedo, q, 0).rgb + texelFetch(u_emission, q, 0).rgb;
}

vec3 to_ycocg(vec3 c) {
    return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25)));
}
vec3 from_ycocg(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

// Tone mapped for the blend (Karis): bright pixels don't dominate the average.
vec3 squash(vec3 c) { return c / (1.0 + luminance(c)); }
vec3 unsquash(vec3 c) { return c / max(1.0 - luminance(c), 1e-4); }

vec3 catmull_rom(vec2 uv) {   // five bilinear taps (Jimenez)
    vec2 pos = uv * size.xy, c1 = floor(pos - 0.5) + 0.5, f = pos - c1;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2, t12 = (c1 + w2 / w12) * size.zw;
    vec2 t0 = (c1 - 1.0) * size.zw, t3 = (c1 + 2.0) * size.zw;
    vec3 r = texture(u_prev, vec2(t12.x, t0.y)).rgb * (w12.x * w0.y) +
             texture(u_prev, vec2(t0.x, t12.y)).rgb * (w0.x * w12.y) +
             texture(u_prev, t12).rgb * (w12.x * w12.y) +
             texture(u_prev, vec2(t3.x, t12.y)).rgb * (w3.x * w12.y) +
             texture(u_prev, vec2(t12.x, t3.y)).rgb * (w12.x * w3.y);
    float w = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(r / w, vec3(0.0));
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 dm = texelFetch(u_depth_motion, px, 0);
    int view = int(frame.w + 0.5);
    if (view != 0) {
        vec4 h = texelFetch(u_history, px, 0), m = texelFetch(u_moments, px, 0);
        vec4 gd = texelFetch(u_guide, px, 0);
        vec3 v = vec3(0.0);
        if (view == 1) v = texelFetch(u_diffuse, px, 0).rgb * texelFetch(u_albedo, px, 0).rgb +
                           texelFetch(u_emission, px, 0).rgb;
        if (view == 2) v = vec3(h.a / pass.y);
        if (view == 3) v = vec3(sqrt(max(m.y - m.x * m.x, 0.0) / max(h.a, 1.0)) / (m.x + 0.05));
        if (view == 4) v = vec3(gd.z > 0.0 ? hit_scale(m.z, gd.z) : 0.0);
        if (view == 5) v = vec3(0.5 + dm.yz * 0.05, 0.5);
        o_color = vec4(v, 1.0);
        return;
    }

    vec3 c = color_at(px);
    vec3 cs = to_ycocg(squash(c));
    vec3 m1 = vec3(0.0), m2 = vec3(0.0);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            vec3 v = to_ycocg(squash(color_at(px + ivec2(dx, dy))));
            m1 += v, m2 += v * v;
        }
    m1 /= 9.0, m2 /= 9.0;
    vec3 sigma = sqrt(max(m2 - m1 * m1, 0.0));

    vec2 prev = vec2(px) + 0.5 + dm.yz;
    bool keep = frame.z < 0.5 && all(greaterThanEqual(prev, vec2(0.0))) && all(lessThan(prev, size.xy));
    if (keep) {   // the same surface there last frame (sky matches sky)
        vec4 gd = texelFetch(u_guide, px, 0), pg = texelFetch(u_prev_guide, ivec2(prev), 0);
        float expect = dm.w > 0.0 ? dm.w : gd.z;
        keep = pg.w == gd.w && (gd.w == 0.0 || abs(pg.z - expect) < 0.05 * expect);
    }
    if (!keep) {
        o_color = vec4(c, 1.0);
        return;
    }
    vec3 h = to_ycocg(squash(catmull_rom(prev * size.zw)));
    h = clamp(h, m1 - 1.25 * sigma, m1 + 1.25 * sigma);
    vec3 r = mix(h, cs, 0.1);
    o_color = vec4(unsquash(from_ycocg(r)), 1.0);
}
