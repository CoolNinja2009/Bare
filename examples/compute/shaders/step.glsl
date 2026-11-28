#version 450
// One step of Gray-Scott reaction-diffusion: chemicals A and B in .rg, with
// a 3x3 Laplacian, wrapping at the edges. Also counts the cells B has taken
// over (an atomic add into a read-write buffer the display step reads).
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D u_state;
layout(set = 1, binding = 0, rgba16f) uniform writeonly image2D o_state;
layout(std430, set = 1, binding = 1) buffer Stats { uint covered; };
layout(set = 2, binding = 0) uniform Params {
    vec4 rates;   // x feed, y kill, z diffusion A, w diffusion B
    vec4 brush;   // xy centre in cells, z radius (0 = none)
    ivec4 size;   // xy cells, z 1 = count this step, w 1 = start over (all A, no B)
};

void main() {
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(p, size.xy))) return;
    vec2 c = size.w == 1 ? vec2(1.0, 0.0) : texelFetch(u_state, p, 0).rg, lap = -c;
    const float w[3] = float[3](0.05, 0.2, 0.05);
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            if (x == 0 && y == 0) continue;
            ivec2 q = (p + ivec2(x, y) + size.xy) % size.xy;
            lap += (size.w == 1 ? vec2(1.0, 0.0) : texelFetch(u_state, q, 0).rg) * (x == 0 || y == 0 ? w[1] : w[0]);
        }
    float abb = c.r * c.g * c.g;
    vec2 n = c + vec2(rates.z * lap.r - abb + rates.x * (1.0 - c.r),
                      rates.w * lap.g + abb - (rates.x + rates.y) * c.g);
    if (brush.z > 0.0 && distance(vec2(p), brush.xy) < brush.z) n.g = 0.9;
    n = clamp(n, 0.0, 1.0);
    imageStore(o_state, p, vec4(n, 0.0, 1.0));
    if (size.z == 1 && n.g > 0.25) atomicAdd(covered, 1u);
}
