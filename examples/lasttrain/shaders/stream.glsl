#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// stream.glsl: falling water (a program for bare_draw, additive, behind the
// scene's depth): ribbons of it pouring off the hanging car and down the
// pillars, each a strip turned to face the camera, its texture racing down,
// and a cloud of spray where it meets the water.
//
// Instances: i_top (xyz: where it starts, w: width), i_misc (x: length,
// y: seed, z: brightness, w: 0 a stream, 1 a spray cloud).

#ifdef BARE_VERTEX
layout(location = 0) in vec4 i_top;
layout(location = 1) in vec4 i_misc;
layout(location = 0) out vec2 v_local;
layout(location = 1) out vec3 v_light;
layout(location = 2) out vec4 v_misc;
layout(location = 3) out float v_y;

void main() {
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));
    vec2 c = corners[gl_VertexIndex % 6];
    vec3 cam = uCam.xyz;
    vec3 wp, mid;
    if (i_misc.w < 0.5) {
        mid = i_top.xyz - vec3(0.0, i_misc.x * 0.5, 0.0);
        vec3 view = normalize(vec3(mid.x - cam.x, 0.0, mid.z - cam.z));
        vec3 side = vec3(-view.z, 0.0, view.x);
        float y = i_top.y - (c.y * -0.5 + 0.5) * i_misc.x;
        // streams fan out a little as they fall
        float spread = 1.0 + 1.8 * (i_top.y - y) / max(i_misc.x, 1.0);
        wp = vec3(i_top.x, y, i_top.z) + side * c.x * i_top.w * 0.5 * spread;
        v_y = i_top.y - y;
    } else {
        mid = i_top.xyz;
        vec3 view = normalize(mid - cam);
        vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), view));
        vec3 up = cross(view, side);
        wp = mid + (side * c.x + up * c.y) * i_top.w;
        v_y = 0.0;
    }
    vec3 L = vec3(0.004, 0.005, 0.006);
    int n = int(uCounts.x);
    for (int i = 0; i < n; i++) {
        vec3 d = uLightP[i].xyz - mid;
        float d2 = dot(d, d), r = uLightP[i].w;
        if (d2 > r * r) continue;
        L += uLightC[i].rgb / (d2 + 1.0);
    }
    vec3 bp = vec3(mid.x, mid.y, mid.z);
    L += uBeamCol.rgb * max(beamAt(bp), beamAt(wp)) * 0.3;
    v_light = L * i_misc.z * exp(-0.01 * distance(cam, mid));
    v_local = c;
    v_misc = i_misc;
    gl_Position = project(wp);
}

#else
layout(location = 0) in vec2 v_local;
layout(location = 1) in vec3 v_light;
layout(location = 2) in vec4 v_misc;
layout(location = 3) in float v_y;
layout(location = 0) out vec4 o;

void main() {
    float t = uFwd.w;
    if (v_misc.w < 0.5) {
        float u = v_local.x * 0.5 + 0.5;
        float core = 1.0 - abs(v_local.x);
        float flow = noise2(vec2(u * 7.0 + v_misc.y * 13.0, v_y * 0.9 - t * 7.0)) * 0.6
                   + noise2(vec2(u * 23.0 + v_misc.y * 5.0, v_y * 3.0 - t * 11.0)) * 0.5;
        float a = smoothstep(0.0, 0.6, core) * smoothstep(0.35, 1.0, flow + core * 0.35);
        float fadeTop = smoothstep(0.0, 0.6, v_y);
        float fadeEnd = smoothstep(v_misc.x, v_misc.x - 1.5, v_y);
        o = vec4(v_light * a * fadeTop * fadeEnd * 0.9, 0.0);
    } else {
        float r = length(v_local);
        float puff = (1.0 - smoothstep(0.2, 1.0, r)) * (0.6 + 0.6 * noise2(v_local * 3.0 + vec2(t * 0.7, v_misc.y * 9.0)));
        o = vec4(v_light * puff * 0.12, 0.0);
    }
}
#endif
