#version 450
// The state to colours, through a palette from a read-only buffer, and a bar
// along the bottom as long as the share of cells B covers (the step's count).
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D u_state;
layout(std430, set = 0, binding = 1) readonly buffer Palette { vec4 palette[8]; };
layout(std430, set = 0, binding = 2) readonly buffer Stats { uint covered; };
layout(set = 1, binding = 0, rgba8) uniform writeonly image2D o_image;
layout(set = 2, binding = 0) uniform Params { ivec4 size; };   // xy cells

void main() {
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(p, size.xy))) return;
    float b = clamp(texelFetch(u_state, p, 0).g * 2.6, 0.0, 0.999) * 7.0;
    int i = int(b);
    vec3 col = mix(palette[i].rgb, palette[i + 1].rgb, fract(b));
    float share = float(covered) / float(size.x * size.y);
    if (p.y >= size.y - 6) col = float(p.x) < share * float(size.x) * 2.0 ? vec3(1.0, 0.85, 0.4) : col * 0.4;
    imageStore(o_image, p, vec4(col, 1.0));
}
