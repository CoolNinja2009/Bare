#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// copy.glsl: the scene's colour with its distance along the view axis in alpha,
// into a mipmapped canvas: reflections read blurred levels of it, and every
// later pass reads distances from it rather than from the depth buffer.
// Inputs: 0 the scene, 1 its depth (reversed: near / distance).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o;
layout(set = 2, binding = 0) uniform sampler2D uScene;
layout(set = 2, binding = 1) uniform sampler2D uDepth;

void main() {
    float d = textureLod(uDepth, v_uv, 0.0).r;
    float z = d > 0.0 ? min(uCam.w / d, 6.0e4) : 6.0e4;   // (half floats stop at 65504)
    o = vec4(textureLod(uScene, v_uv, 0.0).rgb, z);
}
