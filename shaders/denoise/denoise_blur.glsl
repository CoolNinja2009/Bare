#version 450
// Blur and post-blur (pass.z = 1): a rotated Poisson disk over the pixel's own
// surface. The radius shrinks as history grows (at 64 frames there is little
// left to remove) and near contacts (hit distance). No luminance edge-stopping
// at the wide radius, which is what turns noise into blotches; the post-blur,
// half as wide, stops mildly at differences beyond the noise. The post-blur's
// result is next frame's history.
//
// target 0: radiance (rgb), frames of history (a)
layout(location = 0) out vec4 o_color;

layout(set = 2, binding = 0) uniform sampler2D u_source;
layout(set = 2, binding = 1) uniform sampler2D u_guide;
layout(set = 2, binding = 2) uniform sampler2D u_grad;
layout(set = 2, binding = 3) uniform sampler2D u_moments;
layout(set = 2, binding = 4) uniform sampler2D u_blue;
#include "common.glsl"

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 c = texelFetch(u_source, px, 0);
    vec4 gd = texelFetch(u_guide, px, 0);
    if (gd.z <= 0.0 || gd.w == 0.0) {
        o_color = c;
        return;
    }
    bool post = pass.z > 0.5;
    vec4 mom = texelFetch(u_moments, px, 0);
    float len = max(c.a, 1.0);
    vec4 gr = texelFetch(u_grad, px, 0);
    float radius = pass.x * hit_scale(mom.z, gd.z) * inversesqrt(len) * gloss_scale(gr.z);
    if (radius < 0.75) {
        o_color = c;
        return;
    }
    float inv = 1.0 / gd.z;
    vec2 g = gr.xy;
    vec3 n = oct_decode(gd.xy);
    // The noise left in the accumulated value, for the post-blur's luminance stop.
    float sigma = sqrt(max(mom.y - mom.x * mom.x, 0.0) / len);
    float lc = luminance(c.rgb);
    mat2 rot = disk_rotation(u_blue, px, post ? 1 : 0);
    vec3 sum = c.rgb;
    float wsum = 1.0;
    for (int i = 0; i < DISK; i++) {
        vec2 d = rot * disk[i];
        ivec2 q = px + ivec2(round(d * radius));
        if (q == px || !inside(q)) continue;
        vec4 gq = texelFetch(u_guide, q, 0);
        if (gq.w != gd.w) continue;
        float w = plane_weight(inv, g, vec2(q - px), gq.z) * normal_weight(n, oct_decode(gq.xy), 32.0);
        w *= exp(-1.5 * dot(d, d));   // a soft edge to the kernel
        if (w <= 0.0) continue;
        vec3 v = texelFetch(u_source, q, 0).rgb;
        if (post) w *= exp(-abs(luminance(v) - lc) / (3.0 * sigma + 0.05 * lc + 1e-4));
        sum += v * w;
        wsum += w;
    }
    o_color = vec4(sum / wsum, c.a);
}
