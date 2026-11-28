#version 450
// Every kind of compute binding, for test_spirv's names.
layout(local_size_x = 8, local_size_y = 4) in;
layout(set = 0, binding = 0) uniform sampler2D u_a;
layout(set = 0, binding = 1) uniform sampler2D u_b;
layout(std430, set = 0, binding = 2) readonly buffer Weights { float w[]; };
layout(set = 1, binding = 0, rgba16f) uniform writeonly image2D o_out;
layout(std430, set = 1, binding = 1) buffer Sums { uint sums[]; };
layout(set = 2, binding = 0) uniform Params { vec4 k; };
void main() {
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    imageStore(o_out, p, (texelFetch(u_a, p, 0) + texelFetch(u_b, p, 0)) * k * w[p.x]);
    atomicAdd(sums[0], 1u);
}
