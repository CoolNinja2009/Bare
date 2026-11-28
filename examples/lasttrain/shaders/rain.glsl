#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// rain.glsl: water leaking from the hall's ceiling, 45 m up (a program for
// bare_draw, additive, behind the scene's depth). No vertex data: each drop is
// an instance whose place comes from its index, falling through a box that
// travels with the camera, drawn as a streak as long as the camera's shutter
// sees it fall. A drop is only as bright as what lights it: dark in the hall,
// sparks by the lamps, a curtain of silver in the beam.

#ifdef BARE_VERTEX
layout(location = 0) out vec2 v_local;
layout(location = 1) out vec3 v_light;

void main() {
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));
    vec2 c = corners[gl_VertexIndex % 6];
    float id = float(gl_InstanceIndex);
    vec3 h = vec3(hash11(id * 1.37 + 0.5), hash11(id * 2.91 + 7.0), hash11(id * 0.73 + 3.0));
    float speed = 8.0 + 3.0 * hash11(id * 5.1);
    const vec3 B = vec3(30.0, 22.0, 30.0);
    vec3 cam = uCam.xyz;
    vec3 p0 = h * B + vec3(0.0, -uFwd.w * speed, 0.0) + vec3(uFwd.w * 0.4, 0.0, 0.0);
    vec3 p = cam + mod(p0 - cam, B) - B * 0.5 + vec3(0.0, 4.0, 0.0);
    vec3 vel = vec3(0.4, -speed, 0.15);
    vec3 axis = normalize(vel);
    float len = speed / 60.0 * 1.6;

    // only out in the hall: not in the train, nor in the tunnel beside it, nor under water
    bool hidden = p.x < PLAT_X + 0.05 || p.y < uHangSize.w || p.y > 44.0;
    float dist = distance(p, cam);
    vec3 view = normalize(p - cam);
    vec3 side = normalize(cross(axis, view));
    float width = max(0.0025, dist * 0.0011);
    vec3 wp = p + axis * c.y * len * 0.5 + side * c.x * width;

    // light at the drop
    vec3 L = vec3(0.004, 0.005, 0.006);
    int n = int(uCounts.x);
    for (int i = 0; i < n; i++) {
        vec3 d = uLightP[i].xyz - p;
        float d2 = dot(d, d), r = uLightP[i].w;
        if (d2 > r * r) continue;
        float cone = 1.0;
        if (uLightC[i].w > 0.0) cone = smoothstep(uLightC[i].w, uLightD[i].w, dot(-normalize(d), uLightD[i].xyz));
        L += uLightC[i].rgb * cone / (d2 + 1.0);
    }
    L += uBeamCol.rgb * beamAt(p) * (1.0 - hangShadow(p)) * 0.35;
    // thin drops look fainter: spread the same light over the wider streak
    v_light = hidden ? vec3(0.0) : L * 0.0008 / width * exp(-0.012 * dist) * (dist < 0.4 ? 0.0 : 1.0);
    v_local = c;
    gl_Position = hidden ? vec4(0.0, 0.0, -1.0, 1.0) : project(wp);
}

#else
layout(location = 0) in vec2 v_local;
layout(location = 1) in vec3 v_light;
layout(location = 0) out vec4 o;

void main() {
    float across = 1.0 - abs(v_local.x);
    float along = smoothstep(1.0, 0.3, abs(v_local.y));
    float a = across * across * along;
    o = vec4(v_light * a, 0.0);
}
#endif
