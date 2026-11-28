#version 450
// Resolve: the filtered light times the surface's colour (diffuse x
// base x (1 - metal), specular x F0), plus emission, then temporal
// antialiasing: last frame's result (Catmull-Rom, at the motion vector)
// clamped to this frame's 3x3 neighbourhood in YCoCg, blended in. The trace
// jitters its rays inside the pixel, so edges average out over frames, and the
// clamp stops anything the filters left from ghosting. Debug views skip it.
//
// Upsampling (the picture larger than the guides): each picture pixel takes
// this frame's nearby samples weighted by how close their rays (the pixel
// centre + this frame's jitter) came to it, and trusts them more the closer
// the nearest one is; over the jitter's cycle every picture pixel gets rays
// of its own, and the history keeps what they found.
//
// target 0: the picture, linear HDR
layout(location = 0) out vec4 o_color;

layout(set = 2, binding = 0) uniform sampler2D u_history_d;
layout(set = 2, binding = 1) uniform sampler2D u_history_s;
layout(set = 2, binding = 2) uniform sampler2D u_albedo;
layout(set = 2, binding = 3) uniform sampler2D u_emission;
layout(set = 2, binding = 4) uniform sampler2D u_guide;
layout(set = 2, binding = 5) uniform sampler2D u_depth_motion;
layout(set = 2, binding = 6) uniform sampler2D u_prev;        // last frame's result (filtered)
layout(set = 2, binding = 7) uniform sampler2D u_prev_guide;
layout(set = 2, binding = 8) uniform sampler2D u_diffuse;     // the raw input, for the views
layout(set = 2, binding = 9) uniform sampler2D u_specular;
layout(set = 2, binding = 10) uniform sampler2D u_moments_d;
layout(set = 2, binding = 11) uniform sampler2D u_moments_s;
#include "common.glsl"

vec3 combine(vec3 diffuse, vec3 specular, ivec2 q) {
    vec4 a = texelFetch(u_albedo, q, 0);
    return diffuse * a.rgb * (1.0 - a.a) + specular * mix(vec3(0.04), a.rgb, a.a) + texelFetch(u_emission, q, 0).rgb;
}

vec3 color_at(ivec2 q) {
    q = clamp(q, ivec2(0), ivec2(size.xy) - 1);
    return combine(texelFetch(u_history_d, q, 0).rgb, texelFetch(u_history_s, q, 0).rgb, q);
}

vec3 to_ycocg(vec3 c) {
    return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25)));
}
vec3 from_ycocg(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

// Tone mapped for the blend (Karis): bright pixels don't dominate the average.
vec3 squash(vec3 c) { return c / (1.0 + luminance(c)); }
vec3 unsquash(vec3 c) { return c / max(1.0 - luminance(c), 1e-4); }

vec3 catmull_rom(vec2 uv) {   // five bilinear taps (Jimenez), on last frame's picture
    vec2 texel = 1.0 / picture.xy;
    vec2 pos = uv * picture.xy, c1 = floor(pos - 0.5) + 0.5, f = pos - c1;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2, t12 = (c1 + w2 / w12) * texel;
    vec2 t0 = (c1 - 1.0) * texel, t3 = (c1 + 2.0) * texel;
    vec3 r = texture(u_prev, vec2(t12.x, t0.y)).rgb * (w12.x * w0.y) +
             texture(u_prev, vec2(t0.x, t12.y)).rgb * (w0.x * w12.y) +
             texture(u_prev, t12).rgb * (w12.x * w12.y) +
             texture(u_prev, vec2(t3.x, t12.y)).rgb * (w3.x * w12.y) +
             texture(u_prev, vec2(t12.x, t3.y)).rgb * (w12.x * w3.y);
    float w = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(r / w, vec3(0.0));
}

void main() {
    ivec2 opx = ivec2(gl_FragCoord.xy);   // in the picture
    bool up = picture.x != size.x || picture.y != size.y;
    vec2 scale = size.xy / picture.xy;     // guide pixels per picture pixel (1 or less)
    vec2 gpos = (vec2(opx) + 0.5) * scale;
    ivec2 px = up ? ivec2(gpos) : opx;     // the guide pixel under it
    vec4 dm = texelFetch(u_depth_motion, px, 0);
    int view = int(frame.w + 0.5);
    if (view != 0) {
        vec4 hd = texelFetch(u_history_d, px, 0), hs = texelFetch(u_history_s, px, 0);
        vec4 md = texelFetch(u_moments_d, px, 0), ms = texelFetch(u_moments_s, px, 0);
        vec4 gd = texelFetch(u_guide, px, 0);
        vec3 v = vec3(0.0);
        if (view == 1) v = combine(texelFetch(u_diffuse, px, 0).rgb, texelFetch(u_specular, px, 0).rgb, px);
        if (view == 2) v = vec3(hs.a, hd.a, hs.a) / pass.y;
        if (view == 3) {   // diffuse green, specular magenta, as in the history view
            float nd = sqrt(max(md.y - md.x * md.x, 0.0) / max(hd.a, 1.0)) / (md.x + 0.05);
            float ns = sqrt(max(ms.y - ms.x * ms.x, 0.0) / max(hs.a, 1.0)) / (ms.x + 0.05);
            v = vec3(ns, nd, ns);
        }
        if (view == 4) v = vec3(gd.z > 0.0 ? hit_scale(md.z, gd.z) : 0.0);
        if (view == 5) v = vec3(0.5 + dm.yz * 0.05, 0.5);
        if (view == 6) v = combine(vec3(0.0), hs.rgb, px) - texelFetch(u_emission, px, 0).rgb;
        o_color = vec4(v, 1.0);
        return;
    }

    // This frame: the 3x3 guide pixels around, for the clamp's statistics and
    // (upsampling) the estimate here.
    vec3 m1 = vec3(0.0), m2 = vec3(0.0), sum = vec3(0.0), cs = vec3(0.0);
    float wsum = 0.0, wmax = 0.0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            ivec2 q = px + ivec2(dx, dy);
            vec3 v = to_ycocg(squash(color_at(q)));
            m1 += v, m2 += v * v;
            if (dx == 0 && dy == 0) cs = v;
            if (up) {   // a Gaussian of the distance from its ray to this pixel, in picture pixels
                vec2 d = (vec2(q) + 0.5 + picture.zw - gpos) / scale;
                float w = exp(-2.29 * dot(d, d));
                sum += v * w, wsum += w, wmax = max(wmax, w);
            }
        }
    m1 /= 9.0, m2 /= 9.0;
    vec3 sigma = sqrt(max(m2 - m1 * m1, 0.0));
    float alpha = 0.1;
    if (up) {
        if (wsum > 1e-3) cs = sum / wsum;
        alpha = 0.04 + 0.16 * wmax;   // a ray right here counts most
    }

    vec2 prev = vec2(opx) + 0.5 + dm.yz / scale;   // in last frame's picture
    bool keep = frame.z < 0.5 && all(greaterThanEqual(prev, vec2(0.0))) && all(lessThan(prev, picture.xy));
    if (keep) {   // the same surface there last frame (sky matches sky)
        vec4 gd = texelFetch(u_guide, px, 0), pg = texelFetch(u_prev_guide, ivec2(prev * scale), 0);
        float expect = dm.w > 0.0 ? dm.w : gd.z;
        keep = pg.w == gd.w && (gd.w == 0.0 || abs(pg.z - expect) < 0.05 * expect);
    }
    if (!keep) {
        o_color = vec4(unsquash(from_ycocg(cs)), 1.0);
        return;
    }
    vec3 h = to_ycocg(squash(catmull_rom(prev / picture.xy)));
    h = clamp(h, m1 - 1.25 * sigma, m1 + 1.25 * sigma);
    vec3 r = mix(h, cs, alpha);
    o_color = vec4(unsquash(from_ycocg(r)), 1.0);
}
