#version 450
// Prepass: the guides repacked for the passes after it, the slope of 1 / depth,
// the hit distance averaged over the 3x3 neighbourhood (one sample's is noisy),
// and a small blur sized by it so the history starts from less noise.
// Fireflies aren't clamped against the neighbours here: at one sample a pixel
// a caustic or a glossy highlight is a firefly too, and clamping them lost
// that light (measured with bench/denoise_eval.py); the temporal pass bounds
// only what's far outside a pixel's own recent history.
//
// target 0: radiance (rgb), hit distance (a; unknown becomes "far")
// target 1: the guide (octahedral normal xy, view depth, id)
// target 2: the slope of 1 / depth (xy), roughness
layout(location = 0) out vec4 o_pre;
layout(location = 1) out vec4 o_guide;
layout(location = 2) out vec4 o_grad;

layout(set = 2, binding = 0) uniform sampler2D u_diffuse;
layout(set = 2, binding = 1) uniform sampler2D u_surface;
layout(set = 2, binding = 2) uniform sampler2D u_depth_motion;
layout(set = 2, binding = 3) uniform sampler2D u_blue;
#include "common.glsl"

// Depth of a neighbour on the same surface, else 0.
float depth_on(ivec2 q, float id) {
    if (!inside(q) || texelFetch(u_surface, q, 0).w != id) return 0.0;
    return texelFetch(u_depth_motion, q, 0).x;
}

// The one-sided difference of 1 / depth that is smaller (the other may cross an edge).
float slope(ivec2 px, ivec2 axis, float inv, float id) {
    float a = depth_on(px - axis, id), b = depth_on(px + axis, id);
    float da = a > 0.0 ? inv - 1.0 / a : 1e9, db = b > 0.0 ? 1.0 / b - inv : 1e9;
    float d = abs(da) < abs(db) ? da : db;
    return abs(d) < 1e8 ? d : 0.0;
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 s = texelFetch(u_surface, px, 0);
    float z = texelFetch(u_depth_motion, px, 0).x, id = s.w;
    o_guide = vec4(s.xy, z, id);
    if (z <= 0.0 || id == 0.0) {   // nothing here (sky): only its emission is shown
        o_pre = vec4(0.0);
        o_grad = vec4(0.0);
        return;
    }
    float inv = 1.0 / z;
    vec2 g = vec2(slope(px, ivec2(1, 0), inv, id), slope(px, ivec2(0, 1), inv, id));
    o_grad = vec4(g, s.z, 0.0);
    vec3 n = oct_decode(s.xy);

    float hit = 0.0, hits = 0.0;
    vec4 c = texelFetch(u_diffuse, px, 0);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            ivec2 q = px + ivec2(dx, dy);
            if (!inside(q) || texelFetch(u_surface, q, 0).w != id) continue;
            float a = texelFetch(u_diffuse, q, 0).a;
            if (a > 0.0) hit += a, hits += 1.0;
        }
    hit = hits > 0.0 ? hit / hits : 0.0;

    // A small blur: 1 to 3 pixels, less near contacts.
    float radius = 3.0 * hit_scale(hit, z) * gloss_scale(s.z) * frame.y;
    mat2 rot = disk_rotation(u_blue, px, 2);
    vec3 sum = c.rgb;
    float wsum = 1.0;
    for (int i = 0; i < 8; i++) {
        vec2 o = rot * disk[i] * radius;
        ivec2 q = px + ivec2(round(o));
        if (q == px || !inside(q)) continue;
        vec4 sq = texelFetch(u_surface, q, 0);
        if (sq.w != id) continue;
        float w = plane_weight(inv, g, vec2(q - px), texelFetch(u_depth_motion, q, 0).x) *
                  normal_weight(n, oct_decode(sq.xy), 32.0);
        if (w <= 0.0) continue;
        sum += texelFetch(u_diffuse, q, 0).rgb * w;
        wsum += w;
    }
    o_pre = vec4(min(sum / wsum, vec3(6e4)), hit > 0.0 ? hit : 4.0 * z);
}
