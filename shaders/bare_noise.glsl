// bare_noise.glsl: blue-noise samples for Monte Carlo shaders (any pass, draw
// or compute; ray tracing or not).
//
//   #extension GL_GOOGLE_include_directive : require
//   #include "bare_noise.glsl"
//   layout(set = 2, binding = 3) uniform sampler2D u_blue;   // .inputs[3] = bare_blue_noise()
//   ...
//   vec2 jitter = bare_blue2(u_blue, ivec2(gl_FragCoord.xy), frame, 0);   // dimensions 0 and 1
//   vec2 light  = bare_blue2(u_blue, ivec2(gl_FragCoord.xy), frame, 2);   // 2 and 3
//
// Within a frame, neighbouring pixels' values are spread out (blue noise), so
// the error of a frame comes out high-frequency, which a blur removes far
// better than white noise. Every frame, and every group of four dimensions,
// reads the 64x64 texture at a different random shift: a pixel's values over
// time and its different dimensions are independent, so the average still
// converges to the right answer. (A fixed texture stepped by the golden ratio
// per frame would be better in one dimension, but it moves every dimension in
// step, so a pixel's 2D samples would lie on a line and never converge.)
// Use it for the first bounce or two, where it shows; deeper bounces can use
// bare_random.
#ifndef BARE_NOISE_GLSL
#define BARE_NOISE_GLSL

uint bare_noise_hash(uint v) {   // PCG's output permutation
    uint s = v * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

// One value in [0, 1) for `dimension` of this pixel's sample this frame.
float bare_blue(sampler2D blue, ivec2 pixel, uint frame, int dimension) {
    uint h = bare_noise_hash(frame * 64u + uint(dimension >> 2));
    ivec2 shift = ivec2(h & 63u, (h >> 6) & 63u);
    float v = texelFetch(blue, (pixel + shift) & 63, 0)[dimension & 3];
    return v + 0.5 / 256.0;   // ranks are 1/256 apart: sample their centres
}

vec2 bare_blue2(sampler2D blue, ivec2 pixel, uint frame, int dimension) {
    return vec2(bare_blue(blue, pixel, frame, dimension), bare_blue(blue, pixel, frame, dimension + 1));
}

#endif
