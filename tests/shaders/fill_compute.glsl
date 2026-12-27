#version 450
// For tests/apps/shaders.c: the same with a compute shader.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 1, binding = 0, rgba8) uniform writeonly image2D o_canvas;
layout(set = 2, binding = 0) uniform Params { vec4 color; };
void main() { imageStore(o_canvas, ivec2(gl_GlobalInvocationID.xy), color); }
