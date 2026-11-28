#version 460
// A ray-query shader for test_spirv: compiled by bare_add_shaders for Vulkan
// only, then named for Diligent (bare_scene, bare_sb17-19, bare_t0, bare_ub).
#extension GL_GOOGLE_include_directive : require
#include "bare_rt.glsl"
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 2, binding = 0) uniform sampler2D u_prev;
layout(set = 3, binding = 0) uniform Params { vec4 origin; };
void main() {
    BareHit hit;
    uint seed = bare_seed(uvec2(gl_FragCoord.xy), 1u);
    vec3 dir = bare_cosine_dir(vec3(0.0, 1.0, 0.0), seed);
    o_color = texture(u_prev, v_uv);
    if (bare_trace(origin.xyz, dir, 0.0, 1e9, hit)) o_color.rgb += hit.normal + hit.prev_position * origin.w;
    if (bare_occluded(origin.xyz, dir, 0.0, 1.0)) o_color *= 0.5;
}
