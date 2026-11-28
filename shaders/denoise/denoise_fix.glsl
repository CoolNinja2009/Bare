#version 450
// History fix: a pixel with fewer than four frames of history (it was just
// uncovered, or the lighting changed) borrows from its own surface around it,
// preferring neighbours with long histories, so it isn't raw noise for the
// frames it takes to catch up. Older pixels pass through. Diffuse and
// specular each by their own history (specular: narrower on smooth surfaces).
//
// targets 0, 1: radiance (rgb), frames of history (a): diffuse, specular
layout(location = 0) out vec4 o_diffuse;
layout(location = 1) out vec4 o_specular;

layout(set = 2, binding = 0) uniform sampler2D u_accum_d;
layout(set = 2, binding = 1) uniform sampler2D u_accum_s;
layout(set = 2, binding = 2) uniform sampler2D u_guide;
layout(set = 2, binding = 3) uniform sampler2D u_grad;
layout(set = 2, binding = 4) uniform sampler2D u_moments_d;
layout(set = 2, binding = 5) uniform sampler2D u_moments_s;
layout(set = 2, binding = 6) uniform sampler2D u_blue;
#include "common.glsl"

vec4 fix(sampler2D accum, sampler2D moments, bool specular, ivec2 px, vec4 gd, vec4 gr) {
    vec4 a = texelFetch(accum, px, 0);
    if (a.a >= 4.0) return a;
    float radius = 30.0 * blur_scale(specular, texelFetch(moments, px, 0).z, gd.z, gr.z) * frame.y;
    if (radius < 1.0) return a;
    float inv = 1.0 / gd.z, power = 0.5 * normal_power(specular, gr.z);
    vec3 n = oct_decode(gd.xy);
    mat2 rot = disk_rotation(u_blue, px, specular ? 7 : 3);
    vec3 sum = a.rgb;
    float wsum = 1.0;
    for (int ring = 0; ring < 2; ring++)   // two rings: near and far
        for (int i = 0; i < DISK; i++) {
            vec2 o = rot * disk[i] * radius * (ring == 0 ? 0.4 : 1.0);
            ivec2 q = px + ivec2(round(o));
            if (q == px || !inside(q)) continue;
            vec4 gq = texelFetch(u_guide, q, 0);
            if (gq.w != gd.w) continue;
            float w = plane_weight(inv, gr.xy, vec2(q - px), gq.z) * normal_weight(n, oct_decode(gq.xy), power);
            if (w <= 0.0) continue;
            vec4 v = texelFetch(accum, q, 0);
            w *= v.a;   // a neighbour with history knows more
            sum += v.rgb * w;
            wsum += w;
        }
    vec3 filled = sum / wsum;
    return vec4(mix(filled, a.rgb, clamp((a.a - 1.0) / 3.0, 0.0, 1.0)), a.a);
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 gd = texelFetch(u_guide, px, 0);
    if (gd.z <= 0.0 || gd.w == 0.0) {
        o_diffuse = texelFetch(u_accum_d, px, 0), o_specular = texelFetch(u_accum_s, px, 0);
        return;
    }
    vec4 gr = texelFetch(u_grad, px, 0);
    o_diffuse = fix(u_accum_d, u_moments_d, false, px, gd, gr);
    o_specular = fix(u_accum_s, u_moments_s, true, px, gd, gr);
}
