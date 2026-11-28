// common.glsl: what Bare's denoiser passes share (src/core/denoise.c queues them).
//
// Every pass draws the whole picture at the guides' size, reads its inputs
// with texelFetch (pixels from the top left) and takes the same params.
// The internal "guide" canvas is (octahedral normal xy, view depth, surface
// id); "grad" is the slope of 1 / depth across the screen (per pixel, x and
// y): 1 / depth is linear in screen space on a plane, so a neighbour lies on
// this pixel's plane if its 1 / depth is where the slope predicts. No camera
// is needed for that, which is why the denoiser never asks for one.
#extension GL_GOOGLE_include_directive : require
#include "bare_noise.glsl"

layout(set = 3, binding = 0) uniform Params {
    vec4 size;    // width, height, 1 / width, 1 / height
    vec4 frame;   // x frame number, y strength, z 1 = forget the history, w the view (BareDenoiseView)
    vec4 pass;    // x blur radius (pixels), y longest history (frames), z 1 = the post-blur
    vec4 picture; // xy the result's size (the resolve draws it; larger = upsampling), zw this frame's jitter
};

const float PI = 3.14159265359;

float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

bool inside(ivec2 q) { return all(greaterThanEqual(q, ivec2(0))) && all(lessThan(q, ivec2(size.xy))); }

vec3 oct_decode(vec2 e) {
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return normalize(n);
}

// How wide light may be blurred here, 0.1 to 1, from the distance it travelled
// to this surface (ReBLUR's rule): light from something 2 cm away changes over
// centimetres (a contact shadow), light from across the room changes slowly.
// 0 = unknown, treated as far.
float hit_scale(float hit, float depth) {
    if (hit <= 0.0) return 1.0;
    return clamp(hit / (hit + 0.25 * depth), 0.1, 1.0);
}

// 1 if a neighbour `offset` pixels away, at depth z, lies on this pixel's
// plane; falls to 0 two percent of the depth off it.
float plane_weight(float inv_depth, vec2 slope, vec2 offset, float z) {
    if (z <= 0.0) return 0.0;
    float predicted = inv_depth + dot(slope, offset);
    float err = abs(predicted - 1.0 / z) / inv_depth;
    return clamp(1.0 - err * 50.0, 0.0, 1.0);
}

// How much a surface of this roughness may be blurred, 0.0025 (a near mirror)
// to 1: a glossy reflection changes as fast as the surface turns.
float gloss_scale(float roughness) {
    float g = mix(0.05, 1.0, clamp(roughness / 0.6, 0.0, 1.0));
    return g * g;
}

float normal_weight(vec3 n, vec3 m, float power) { return pow(clamp(dot(n, m), 0.0, 1.0), power); }

// How sharply neighbours must face the same way: diffuse light changes slowly
// with the normal; a reflection on a smooth surface turns with it.
float normal_power(bool specular, float roughness) {
    return specular ? mix(256.0, 32.0, clamp(roughness / 0.6, 0.0, 1.0)) : 32.0;
}

// How far light of this kind may be blurred here (0..1): hit distance for
// both, the reflection's roughness for specular.
float blur_scale(bool specular, float hit, float depth, float roughness) {
    return hit_scale(hit, depth) * (specular ? gloss_scale(roughness) : 1.0);
}

// A Poisson disk (unit radius), shuffled so any prefix covers the disk.
const int DISK = 12;
const vec2 disk[DISK] = vec2[](
    vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696, 0.457), vec2(-0.203, 0.621),
    vec2(0.962, -0.195), vec2(0.473, -0.480), vec2(0.519, 0.767), vec2(0.185, -0.893),
    vec2(0.507, 0.064), vec2(0.896, 0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));

// A rotation per pixel (blue noise) and per frame, so what the blur leaves
// differs every frame and the temporal passes average it away.
mat2 disk_rotation(sampler2D blue, ivec2 px, int dimension) {
    float a = 2.0 * PI * bare_blue(blue, px, uint(frame.x), dimension);
    float c = cos(a), s = sin(a);
    return mat2(c, s, -s, c);
}
