#version 450
// For tests/apps/shaders.c: all of the canvas in one colour.
layout(location = 0) out vec4 o_color;
layout(set = 3, binding = 0) uniform Params { vec4 color; };
void main() { o_color = color; }
