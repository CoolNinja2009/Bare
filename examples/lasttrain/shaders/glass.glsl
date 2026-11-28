#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// glass.glsl: windows (a program for bare_draw, quads over the composed scene,
// premultiplied alpha). Each quad is a pane in a rounded rubber seal inside a
// square hole: outside the rounded corners it's the frame's colour, then the
// black rubber, then glass. At night the glass is a dim mirror: from inside a
// car it reflects the car (traced to the car's walls and looked up in the
// picture), the tubes glint in it, and grime and drops catch the light.
//
// Instances as geo.glsl's; i_uv = the pane's width, height (m), corner radius, rubber width.
// Input 0: the scene with distances (copy.glsl).

#ifdef BARE_VERTEX
layout(location = 0) in vec4 i_m0;
layout(location = 1) in vec4 i_m1;
layout(location = 2) in vec4 i_m2;
layout(location = 3) in vec4 i_col;
layout(location = 4) in vec4 i_par;
layout(location = 5) in vec4 i_uv;
layout(location = 0) out vec3 v_pos;
layout(location = 1) out vec3 v_nrm;
layout(location = 2) flat out vec4 v_col;   // per instance: flat, so ids compare exactly
layout(location = 3) flat out vec4 v_par;   // per instance: flat, so ids compare exactly
layout(location = 4) out vec4 v_size;
layout(location = 5) out vec2 v_local;

void main() {
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));
    vec2 c = corners[gl_VertexIndex % 6];
    vec3 p = vec3(c * 0.5, 0.0);
    mat3 m3 = mat3(vec3(i_m0.x, i_m1.x, i_m2.x), vec3(i_m0.y, i_m1.y, i_m2.y), vec3(i_m0.z, i_m1.z, i_m2.z));
    vec3 wp = vec3(dot(i_m0, vec4(p, 1.0)), dot(i_m1, vec4(p, 1.0)), dot(i_m2, vec4(p, 1.0)));
    v_pos = wp;
    v_nrm = normalize(transpose(inverse(m3)) * vec3(0.0, 0.0, 1.0));
    v_col = i_col;
    v_par = i_par;
    v_size = i_uv;
    v_local = c * 0.5;
    gl_Position = project(wp);
}

#else
layout(set = 2, binding = 0) uniform sampler2D uScene;
layout(location = 0) in vec3 v_pos;
layout(location = 1) in vec3 v_nrm;
layout(location = 2) flat in vec4 v_col;   // per instance: flat, so ids compare exactly
layout(location = 3) flat in vec4 v_par;   // per instance: flat, so ids compare exactly
layout(location = 4) in vec4 v_size;
layout(location = 5) in vec2 v_local;
layout(location = 0) out vec4 o;

float roundRect(vec2 p, vec2 half_, float r) {
    vec2 q = abs(p) - half_ + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    vec3 P = v_pos;
    vec3 V = normalize(uCam.xyz - P);
    vec3 N = normalize(v_nrm);
    if (dot(N, V) < 0.0) N = -N;
    vec2 pm = v_local * v_size.xy;
    float d = roundRect(pm, v_size.xy * 0.5, v_size.z);

    Surface s;
    s.P = P; s.N = N; s.V = V;
    if (d > -v_size.w) {
        // the frame's corners and the rubber seal: opaque, lit like everything else
        bool rubber = d <= 0.0;
        s.albedo = rubber ? vec3(0.015) : v_col.rgb;
        s.f0 = vec3(0.04);
        s.rough = rubber ? 0.55 : 0.5;
        vec3 c = trainLight(s) + pointLights(s) + (insideCar(P) > 0.5 ? vec3(0.05) : vec3(0.004)) * s.albedo;
        o = vec4(c, 1.0);
        return;
    }

    // glass
    float NoV = max(dot(N, V), 0.0);
    float F = 0.04 + 0.96 * pow(1.0 - NoV, 5.0);
    vec3 R = reflect(-V, N);
    vec3 refl = vec3(0.0);
    if (insideCar(uCam.xyz) > 0.5) {
        // trace the reflected ray to the car's own walls, floor or ceiling, and look that up
        float car = carOf(uCam.z);
        vec3 lo = vec3(-CAR_IN, 0.0, car * CAR_PITCH - CAR_HALF), hi = vec3(CAR_IN, CAR_ROOF, car * CAR_PITCH + CAR_HALF);
        vec3 inv = 1.0 / (R + vec3(1e-6));
        vec3 t1 = (lo - P) * inv, t2 = (hi - P) * inv;
        vec3 tmax = max(t1, t2);
        float th = min(min(tmax.x, tmax.y), tmax.z);
        vec3 H = P + R * max(th, 0.0);
        vec3 sH = toScreen(H);
        vec3 fallback = vec3(0.05, 0.05, 0.045);
        if (sH.z > uCam.w && sH.x > 0.0 && sH.x < 1.0 && sH.y > 0.0 && sH.y < 1.0) {
            vec2 e = smoothstep(0.0, 0.1, sH.xy) * smoothstep(1.0, 0.9, sH.xy);
            refl = mix(fallback, textureLod(uScene, sH.xy, 1.5).rgb, e.x * e.y);
        } else refl = fallback;
    } else {
        refl = vec3(0.01, 0.012, 0.014);
    }
    // grime on the glass and drops on its outer face
    float grime = fbm2(pm * vec2(6.0, 3.0) + v_pos.z * 3.0) * 0.6 + 0.4 * smoothstep(-0.02, 0.0, d + 0.04);
    vec2 dc = pm * 38.0;
    vec2 cell = floor(dc);
    vec2 h = hash22(cell + floor(v_pos.z * 10.0));
    float drop = (1.0 - smoothstep(0.08, 0.2, length(fract(dc) - 0.2 - 0.6 * h))) * step(0.55, hash21(cell * 1.3)) * v_par.w;

    s.albedo = vec3(0.0);
    s.f0 = vec3(0.04);
    s.rough = 0.035;
    vec3 glint = trainLight(s) + pointLights(s) * 0.6;
    s.rough = 0.25;
    s.albedo = vec3(0.35);
    vec3 dirt = (trainLight(s) + pointLights(s)) * (0.025 * grime + 0.4 * drop);
    float alpha = 0.10 + 0.08 * grime + 0.15 * drop;
    vec3 c = refl * max(F, 0.05) * 1.0 + glint * 0.5 + dirt;
    float fog = exp(-0.006 * distance(uCam.xyz, P));
    o = vec4(c * fog, alpha);
}
#endif
