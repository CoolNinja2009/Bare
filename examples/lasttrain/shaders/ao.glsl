#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// ao.glsl: ambient occlusion from the distances: points in a hemisphere around
// each pixel's surface, turned by a 4x4 pattern (compose.glsl blurs it out
// over the same 4x4 pixels), and how many of them are buried behind what's drawn.
// Inputs: 0 normals (geo.glsl), 1 the depth buffer.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o;
layout(set = 2, binding = 0) uniform sampler2D uGbuf;
layout(set = 2, binding = 1) uniform sampler2D uDepth;

float sceneZ(vec2 uv) { float d = textureLod(uDepth, uv, 0.0).r; return d > 0.0 ? uCam.w / d : 6.0e4; }

void main() {
    float z = sceneZ(v_uv);
    vec4 gb = texture(uGbuf, v_uv);
    if (z > 4000.0 || gb.z > 1.5) { o = vec4(1.0); return; }
    vec3 N = octDecode(gb.xy);
    vec3 ray = pixelRay(gl_FragCoord.xy);
    vec3 P = uCam.xyz + ray * z;
    float dist = z * length(ray);
    ivec2 c = ivec2(gl_FragCoord.xy) & 3;
    const float bayer[16] = float[](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    float rot = (bayer[c.y * 4 + c.x] + 0.5) / 16.0;
    vec3 t1 = normalize(cross(N, abs(N.y) < 0.9 ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 t2 = cross(N, t1);
    float radius = clamp(0.05 * dist, 0.15, 0.7);
    float occ = 0.0;
    const int K = 12;
    for (int i = 0; i < K; i++) {
        float a = (float(i) / float(K) + rot) * TAU * 2.0;
        float r = sqrt((float(i) + rot) / float(K));
        vec3 q = P + (t1 * cos(a) * r + t2 * sin(a) * r + N * (0.3 + 0.7 * fract(rot + float(i) * 0.618))) * radius;
        vec3 s = toScreen(q);
        if (s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0) continue;
        float diff = s.z - sceneZ(s.xy);
        occ += step(0.015, diff) * (1.0 - smoothstep(radius, radius * 2.5, diff));
    }
    o = vec4(1.0 - occ / float(K));
}
