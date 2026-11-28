#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// compose.glsl: the lit scene made whole. Ambient occlusion from the depth
// (things nestle into corners), reflections traced through the picture (the
// wet floor, the puddles, the black water), then the air: haze in the car,
// mist on the water and fog in the hall, glowing around every lamp (each
// lamp's light scattered along the ray, in closed form), and the beam from the
// skylight marched through, with the hanging car's shadow cut out of it.
//
// Inputs: 0 the scene (rgb) and its distance along the view axis (a), mipmapped;
// 1 normal, roughness, reflectance (geo.glsl's second output); 2 ambient occlusion (ao.glsl); 3 the depth buffer.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o;
layout(set = 2, binding = 0) uniform sampler2D uScene;
layout(set = 2, binding = 1) uniform sampler2D uGbuf;
layout(set = 2, binding = 2) uniform sampler2D uAO;
layout(set = 2, binding = 3) uniform sampler2D uDepth;

// Distances from the depth buffer itself: the scene's alpha is only a half float.
float sceneZ(vec2 uv) { float d = textureLod(uDepth, uv, 0.0).r; return d > 0.0 ? uCam.w / d : 6.0e4; }

// The air's density (per metre).
float density(vec3 p, float inside) {
    if (inside > 0.5) return 0.006;
    float wl = uHangSize.w;
    float mist = exp(-max(p.y - wl, 0.0) / 0.9) * (0.35 + 0.9 * noise3(vec3(p.xz * 0.18, uFwd.w * 0.05) + vec3(uFwd.w * 0.04, 0.0, 0.0)));
    return 0.006 + 0.09 * mist;
}

float hg(float c, float g) { return (1.0 - g * g) / (4.0 * PI * pow(1.0 + g * g - 2.0 * g * c, 1.5)); }

void main() {
    vec2 frag = gl_FragCoord.xy;
    vec4 sm = textureLod(uScene, v_uv, 0.0);
    vec3 col = sm.rgb;
    float z = sceneZ(v_uv);
    vec4 gb = texture(uGbuf, v_uv);
    vec3 ray = pixelRay(frag);
    float rl = length(ray);
    vec3 dir = ray / rl;
    vec3 cam = uCam.xyz;
    vec3 P = cam + ray * z;
    float dist = z * rl;
    bool sky = z > 4000.0;
    float jitter = hash21(frag + fract(uState.z * 0.618) * 97.0);

    if (!sky) {
        vec3 N = octDecode(gb.xy);
        float rough = gb.z, f0 = gb.w;
        bool emissive = rough > 1.5;

        // ambient occlusion (ao.glsl), blurred over 4x4 pixels of similar depth
        if (!emissive && uDebug.y < 0.5) {
            float sum = 0.0, wsum = 0.0;
            for (int j = -2; j < 2; j++)
                for (int i = -2; i < 2; i++) {
                    vec2 q = v_uv + (vec2(i, j) + 0.5) * uRes.zw;
                    float zq = sceneZ(q);
                    float w = exp(-abs(zq - z) / (0.02 * z + 0.02));
                    sum += texture(uAO, q).r * w;
                    wsum += w;
                }
            float ao = sum / max(wsum, 1e-4);
            col *= mix(1.0, ao * ao, 0.8);
        }

        // reflections traced through the picture
        if (f0 > 0.0 && rough < 0.6 && uDebug.x < 0.5) {
            vec3 R = reflect(dir, N);
            float stepLen = 0.03 + 0.002 * dist;
            float tt = stepLen * jitter;
            vec3 start = P + N * 0.02;
            vec2 hit = vec2(-1.0);
            float prevT = 0.0;
            for (int i = 0; i < 72; i++) {
                prevT = tt;
                tt += stepLen;
                stepLen *= 1.06;
                vec3 s = toScreen(start + R * tt);
                if (s.z < uCam.w || s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0) break;
                float d = s.z - sceneZ(s.xy);
                if (d > 0.0 && d < max(0.12, stepLen * 2.0)) {
                    float lo = prevT, hi = tt;
                    for (int k = 0; k < 6; k++) {
                        float mid = 0.5 * (lo + hi);
                        vec3 sm2 = toScreen(start + R * mid);
                        if (sm2.z - sceneZ(sm2.xy) > 0.0) hi = mid; else lo = mid;
                    }
                    vec3 sh = toScreen(start + R * hi);
                    hit = sh.xy;
                    break;
                }
            }
            float NoV = max(dot(N, -dir), 0.0);
            float F = f0 + (1.0 - f0) * pow(1.0 - NoV, 5.0);
            // a traced ray is one sharp sample: on rough surfaces its hits and misses band, so
            // only near-mirrors (wet patches, glass, chrome) get it; the lights' shine covers the rest
            F *= (1.0 - rough) * (1.0 - rough) * (1.0 - smoothstep(0.08, 0.20, rough));
            if (hit.x >= 0.0) {
                vec2 edge = smoothstep(0.0, 0.08, hit) * smoothstep(1.0, 0.92, hit);
                float lod = clamp(1.0 + rough * 14.0 + log2(1.0 + tt * 0.5), 0.0, 7.0);
                vec3 refl = textureLod(uScene, hit, lod).rgb;
                float hitEmissive = texture(uGbuf, hit).z > 1.5 ? 0.6 : 1.0;
                col += refl * F * edge.x * edge.y * hitEmissive;
            }
        }
    }

    // ---- the air ----
    float far = sky ? 400.0 : dist;
    float inside0 = insideCar(cam);
    // optical depth by a short march (the mist varies)
    float tau = 0.0;
    for (int i = 0; i < 8; i++) {
        float tt = far * (float(i) + 0.5) / 8.0;
        vec3 p = cam + dir * tt;
        tau += density(p, insideCar(p)) * far / 8.0;
    }
    float T = exp(-tau);
    vec3 inscatter = vec3(0.0);
    // ambient light in the air: the car's own glow inside, a cold dark outside
    float meanSigma = tau / max(far, 1e-3);
    vec3 ambAir = inside0 > 0.5 ? vec3(0.06, 0.065, 0.06) : vec3(0.006, 0.008, 0.01);
    inscatter += ambAir * (1.0 - T);

    // each lamp's glow: the light scattered towards the eye along the ray, in closed form
    int n = int(uCounts.x);
    for (int i = 0; i < n; i++) {
        vec3 lp = uLightP[i].xyz;
        vec3 oc = lp - cam;
        float b = dot(oc, dir);
        float h2 = max(dot(oc, oc) - b * b, 1e-4);
        float h = sqrt(h2);
        float a1 = atan((far - b) / h), a0 = atan(-b / h);
        float integral = (a1 - a0) / h;
        float bc = clamp(b, 0.0, far);
        vec3 pc = cam + dir * bc;
        float sig = density(pc, insideCar(pc));
        float cone = 1.0;
        if (uLightC[i].w > 0.0) cone = smoothstep(uLightC[i].w, uLightD[i].w, dot(normalize(pc - lp), uLightD[i].xyz));
        float reach = 1.0 - smoothstep(uLightP[i].w * 0.5, uLightP[i].w * 1.5, distance(pc, lp));
        inscatter += uLightC[i].rgb * sig * integral * cone * reach * exp(-meanSigma * bc) / (4.0 * PI);
    }

    // the beam, marched where the ray crosses its column
    {
        vec2 o2 = cam.xz - uBeam.xz, d2 = dir.xz;
        float R = uBeamCol.w * 1.05;
        float A = dot(d2, d2), B = dot(o2, d2), C = dot(o2, o2) - R * R;
        float disc = B * B - A * C;
        if (disc > 0.0 && A > 1e-6) {
            float s = sqrt(disc);
            float t0 = max((-B - s) / A, 0.0), t1 = min((-B + s) / A, far);
            if (t1 > t0) {
                const int STEPS = 28;
                float dt = (t1 - t0) / float(STEPS);
                float phase = hg(dir.y, 0.45) * 4.0 * PI;
                vec3 acc = vec3(0.0);
                for (int i = 0; i < STEPS; i++) {
                    vec3 p = cam + dir * (t0 + (float(i) + jitter) * dt);
                    float bm = beamAt(p);
                    if (bm <= 0.0) continue;
                    float shafts = 0.45 + 0.75 * noise3(vec3(p.x * 2.2, p.y * 0.05 - uFwd.w * 0.3, p.z * 2.2))
                                 + 0.4 * noise3(vec3(p.x * 9.0, p.y * 0.15 + uFwd.w * 2.5, p.z * 9.0));
                    float sh = 1.0 - hangShadow(p);
                    float sig = density(p, 0.0) * 0.7 + 0.004;
                    acc += bm * shafts * sh * sig * exp(-meanSigma * (t0 + float(i) * dt)) * dt;
                }
                inscatter += uBeamCol.rgb * acc * phase / (4.0 * PI);
            }
        }
    }

    if (uDebug.z < 0.5) col = col * T + inscatter;
    o = vec4(col, 1.0);
}
