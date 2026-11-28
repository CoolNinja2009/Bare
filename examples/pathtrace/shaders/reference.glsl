#version 450
// The `ref` mode: every frame's raw sample (the guides recombined, nothing
// filtered) averaged into a running mean, as the true picture to measure the
// denoiser against. Kept in full floats: thousands of frames.
layout(location = 0) out vec4 o_mean;
layout(set = 2, binding = 0) uniform sampler2D u_diffuse;
layout(set = 2, binding = 1) uniform sampler2D u_albedo;
layout(set = 2, binding = 2) uniform sampler2D u_emission;
layout(set = 2, binding = 3) uniform sampler2D u_prev;
layout(set = 3, binding = 0) uniform Params { vec4 count; };   // x frames so far, including this one

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec3 c = texelFetch(u_diffuse, px, 0).rgb * texelFetch(u_albedo, px, 0).rgb + texelFetch(u_emission, px, 0).rgb;
    vec3 prev = count.x > 1.5 ? texelFetch(u_prev, px, 0).rgb : c;
    o_mean = vec4(mix(prev, c, 1.0 / count.x), 1.0);
}
