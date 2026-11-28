#version 450
// History fix: a pixel with fewer than four frames of history (it was just
// uncovered, or the lighting changed) borrows from its own surface around it,
// preferring neighbours with long histories, so it isn't raw noise for the
// frames it takes to catch up. Older pixels pass through.
//
// target 0: radiance (rgb), frames of history (a)
layout(location = 0) out vec4 o_color;

layout(set = 2, binding = 0) uniform sampler2D u_accum;
layout(set = 2, binding = 1) uniform sampler2D u_guide;
layout(set = 2, binding = 2) uniform sampler2D u_grad;
layout(set = 2, binding = 3) uniform sampler2D u_moments;
layout(set = 2, binding = 4) uniform sampler2D u_blue;
#include "common.glsl"

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 a = texelFetch(u_accum, px, 0);
    vec4 gd = texelFetch(u_guide, px, 0);
    if (a.a >= 4.0 || gd.z <= 0.0 || gd.w == 0.0) {
        o_color = a;
        return;
    }
    float inv = 1.0 / gd.z;
    vec3 n = oct_decode(gd.xy);
    vec4 gr = texelFetch(u_grad, px, 0);
    vec2 g = gr.xy;
    float radius = 30.0 * hit_scale(texelFetch(u_moments, px, 0).z, gd.z) * gloss_scale(gr.z) * frame.y;
    if (radius < 1.0) {
        o_color = a;
        return;
    }
    mat2 rot = disk_rotation(u_blue, px, 3);
    vec3 sum = a.rgb;
    float wsum = 1.0;
    for (int ring = 0; ring < 2; ring++)   // two rings: near and far
        for (int i = 0; i < DISK; i++) {
            vec2 o = rot * disk[i] * radius * (ring == 0 ? 0.4 : 1.0);
            ivec2 q = px + ivec2(round(o));
            if (q == px || !inside(q)) continue;
            vec4 gq = texelFetch(u_guide, q, 0);
            if (gq.w != gd.w) continue;
            float w = plane_weight(inv, g, vec2(q - px), gq.z) * normal_weight(n, oct_decode(gq.xy), 16.0);
            if (w <= 0.0) continue;
            vec4 v = texelFetch(u_accum, q, 0);
            w *= v.a;   // a neighbour with history knows more
            sum += v.rgb * w;
            wsum += w;
        }
    vec3 filled = sum / wsum;
    o_color = vec4(mix(filled, a.rgb, clamp((a.a - 1.0) / 3.0, 0.0, 1.0)), a.a);
}
