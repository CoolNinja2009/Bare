#version 450
// Blur and post-blur (pass.z = 1): a rotated Poisson disk over the pixel's own
// surface. The radius shrinks as history grows (at 64 frames there is little
// left to remove), near contacts (hit distance) and, for specular, on smooth
// surfaces (a sharp reflection must stay sharp). No luminance edge-stopping
// at the wide radius, which is what turns noise into blotches; the post-blur,
// half as wide, stops mildly at differences beyond the noise. The post-blur's
// result is next frame's history.
//
// targets 0, 1: radiance (rgb), frames of history (a): diffuse, specular
layout(location = 0) out vec4 o_diffuse;
layout(location = 1) out vec4 o_specular;

layout(set = 2, binding = 0) uniform sampler2D u_source_d;
layout(set = 2, binding = 1) uniform sampler2D u_source_s;
layout(set = 2, binding = 2) uniform sampler2D u_guide;
layout(set = 2, binding = 3) uniform sampler2D u_grad;
layout(set = 2, binding = 4) uniform sampler2D u_moments_d;
layout(set = 2, binding = 5) uniform sampler2D u_moments_s;
layout(set = 2, binding = 6) uniform sampler2D u_blue;
#include "common.glsl"

vec4 blur(sampler2D source, sampler2D moments, bool specular, ivec2 px, vec4 gd, vec4 gr) {
    vec4 c = texelFetch(source, px, 0);
    bool post = pass.z > 0.5;
    vec4 mom = texelFetch(moments, px, 0);
    float len = max(c.a, 1.0);
    float radius = pass.x * blur_scale(specular, mom.z, gd.z, gr.z) * inversesqrt(len);
    if (radius < 0.75) return c;
    float inv = 1.0 / gd.z, power = normal_power(specular, gr.z);
    vec3 n = oct_decode(gd.xy);
    // The noise left in the accumulated value, for the post-blur's luminance stop.
    float sigma = sqrt(max(mom.y - mom.x * mom.x, 0.0) / len);
    float lc = luminance(c.rgb);
    mat2 rot = disk_rotation(u_blue, px, (post ? 1 : 0) + (specular ? 4 : 0));
    vec3 sum = c.rgb;
    float wsum = 1.0;
    for (int i = 0; i < DISK; i++) {
        vec2 d = rot * disk[i];
        ivec2 q = px + ivec2(round(d * radius));
        if (q == px || !inside(q)) continue;
        vec4 gq = texelFetch(u_guide, q, 0);
        if (gq.w != gd.w) continue;
        float w = plane_weight(inv, gr.xy, vec2(q - px), gq.z) * normal_weight(n, oct_decode(gq.xy), power);
        w *= exp(-1.5 * dot(d, d));   // a soft edge to the kernel
        if (specular) {   // a reflection's sharpness follows roughness: don't mix rough with smooth
            float rq = texelFetch(u_grad, q, 0).z;
            w *= exp(-abs(rq - gr.z) * 10.0);
        }
        if (w <= 0.0) continue;
        vec3 v = texelFetch(source, q, 0).rgb;
        if (post) w *= exp(-abs(luminance(v) - lc) / (3.0 * sigma + 0.05 * lc + 1e-4));
        sum += v * w;
        wsum += w;
    }
    return vec4(sum / wsum, c.a);
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 gd = texelFetch(u_guide, px, 0);
    if (gd.z <= 0.0 || gd.w == 0.0) {
        o_diffuse = texelFetch(u_source_d, px, 0), o_specular = texelFetch(u_source_s, px, 0);
        return;
    }
    vec4 gr = texelFetch(u_grad, px, 0);
    o_diffuse = blur(u_source_d, u_moments_d, false, px, gd, gr);
    o_specular = blur(u_source_s, u_moments_s, true, px, gd, gr);
}
