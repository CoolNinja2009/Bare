// common.glsl: what every Last Train shader shares (included, not compiled
// alone): the frame's params (camera, lights, the beam, the hanging car), noise,
// the camera's projection, the train's tube lights and the lighting itself.
//
// The camera has no matrices: points are projected on its basis directly, with
// reversed infinite depth (near / distance: 1 at the near plane, 0 at infinity),
// drawn against a depth canvas cleared to 0 with BARE_DEPTH_GREATER.
#ifndef LT_COMMON
#define LT_COMMON

#define MAX_LIGHTS 56
#define PI 3.14159265
#define TAU 6.28318531

layout(set = BARE_PARAMS_SET, binding = 0) uniform Frame {
    vec4 uCam;      // xyz, w: near plane (m)
    vec4 uRight;    // xyz, w: tan(horizontal fov / 2)
    vec4 uUp;       // xyz, w: tan(vertical fov / 2)
    vec4 uFwd;      // xyz, w: time (s)
    vec4 uRes;      // target size, 1 / size
    vec4 uState;    // x: platform doors open (0..1), y: line display (0 ???, 1 Tokyo), z: frame, w: glitch (0..1)
    vec4 uShape;    // x: shape (0 box, 1 cylinder, 2 torus, 3 quad), y: segments around, z: segments along
    vec4 uBeam;     // the skylight: xyz its centre on the ceiling, w: beam radius at the top
    vec4 uBeamCol;  // rgb: its light, w: beam radius at the water
    vec4 uHang0;    // the hanging car, world to its own frame: three rows of an affine matrix
    vec4 uHang1;
    vec4 uHang2;
    vec4 uHangSize; // xyz: its half size, w: water level (m)
    vec4 uCounts;   // x: point lights, y: rain (0..1), z: exposure, w: the station's lamps (0 off .. 1 on)
    vec4 uDebug;    // 1 turns off: x reflections, y ambient occlusion, z the air, w -
    vec4 uLightP[MAX_LIGHTS];   // xyz, w: range (m)
    vec4 uLightC[MAX_LIGHTS];   // rgb: intensity (candela-ish), w: spot's outer cosine (0: a point light)
    vec4 uLightD[MAX_LIGHTS];   // xyz: spot direction, w: spot's inner cosine
};

/* ---- the train's layout (kept equal to lt_scene.h) ------------------------- */

#define CAR_PITCH 20.6      // car centres along z
#define CAR_HALF 10.0       // half a car's length
#define CAR_IN 1.42         // inner wall, |x|
#define CAR_OUT 1.49        // outer skin, |x|
#define CAR_ROOF 2.38       // ceiling height
#define TUBES 8             // tubes a row, a car
#define TUBE_X 0.72
#define TUBE_Y 2.235
#define TUBE_LEN 2.0
#define TUBE_STEP 2.45
#define SEAT_TOP 0.44
#define SEAT_FRONT 0.93
#define PLAT_X 1.5          // the platform side is +x

const float DOOR_Z[4] = float[](-7.4, -2.47, 2.47, 7.4);

/* ---- noise ------------------------------------------------------------------- */

float hash11(float p) { p = fract(p * 0.1031); p *= p + 33.33; p *= p + p; return fract(p); }
float hash21(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }
float hash31(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }

float noise2(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), u.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), u.x), u.y);
}
float noise3(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    float a = mix(mix(hash31(i), hash31(i + vec3(1, 0, 0)), u.x), mix(hash31(i + vec3(0, 1, 0)), hash31(i + vec3(1, 1, 0)), u.x), u.y);
    float b = mix(mix(hash31(i + vec3(0, 0, 1)), hash31(i + vec3(1, 0, 1)), u.x), mix(hash31(i + vec3(0, 1, 1)), hash31(i + vec3(1, 1, 1)), u.x), u.y);
    return mix(a, b, u.z);
}
float fbm2(vec2 p) {
    float s = 0.0, a = 0.5;
    for (int i = 0; i < 5; i++) { s += a * noise2(p); p = p * 2.03 + 17.1; a *= 0.5; }
    return s;
}
float fbm3(vec3 p) {
    float s = 0.0, a = 0.5;
    for (int i = 0; i < 4; i++) { s += a * noise3(p); p = p * 2.03 + 17.1; a *= 0.5; }
    return s;
}

/* ---- the camera -------------------------------------------------------------- */

vec4 project(vec3 p) {
    vec3 v = p - uCam.xyz;
    return vec4(dot(v, uRight.xyz) / uRight.w, dot(v, uUp.xyz) / uUp.w, uCam.w, dot(v, uFwd.xyz));
}
// The ray through a pixel (fragment coordinates, y down), 1 along the view axis.
vec3 pixelRay(vec2 frag) {
    vec2 ndc = vec2(frag.x * uRes.z * 2.0 - 1.0, 1.0 - frag.y * uRes.w * 2.0);
    return uFwd.xyz + ndc.x * uRight.w * uRight.xyz + ndc.y * uUp.w * uUp.xyz;
}
// A world point to texture coordinates (0..1, y down) and its distance along the view axis.
vec3 toScreen(vec3 p) {
    vec4 c = project(p);
    return vec3(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5, c.w);
}

vec2 octEncode(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    vec2 e = n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return e;
}
vec3 octDecode(vec2 e) {
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return normalize(n);
}

/* ---- where things are -------------------------------------------------------- */

// Which car a point is beside (-1, 0, 1) and its z within that car.
float carOf(float z) { return clamp(floor(z / CAR_PITCH + 0.5), -1.0, 1.0); }

// 1 inside a car's body, 0 outside it (soft at the walls).
float insideCar(vec3 p) {
    float lz = p.z - carOf(p.z) * CAR_PITCH;
    return step(abs(p.x), CAR_OUT) * step(abs(lz), CAR_HALF + 0.05) * step(-0.1, p.y) * step(p.y, CAR_ROOF + 0.2);
}

// How brightly a tube burns now: most steady, a few flicker, one is dead.
float tubeLevel(float car, float side, float i) {
    float h = hash31(vec3(car * 7.0 + 3.0, side * 13.0 + 5.0, i * 3.0 + 1.0));
    float t = uFwd.w;
    float level = 0.92 + 0.16 * h;
    if (h > 0.93) {   // a failing starter: dark spells, stutters back
        float k = floor(t * 14.0);
        float on = step(0.35, noise2(vec2(t * 1.3, h * 40.0))) ;
        on = max(on, step(0.8, hash11(k + h * 91.0)));
        level *= mix(0.04, 1.0, on);
    }
    if (h < 0.035) level = 0.0;   // dead
    return level;
}

// Tube i of a car's row on one side: its two ends.
void tubeEnds(float car, float side, float i, out vec3 a, out vec3 b) {
    float zc = car * CAR_PITCH + (i - 0.5 * float(TUBES - 1)) * TUBE_STEP;
    a = vec3(side * TUBE_X, TUBE_Y, zc - 0.5 * TUBE_LEN);
    b = vec3(side * TUBE_X, TUBE_Y, zc + 0.5 * TUBE_LEN);
}

// The tube under a point on a tube's diffuser (for its glow), or -1.
float tubeAt(vec3 p) {
    float car = carOf(p.z);
    float side = p.x > 0.0 ? 1.0 : -1.0;
    float i = floor((p.z - car * CAR_PITCH) / TUBE_STEP + 0.5 * float(TUBES - 1) + 0.5);
    if (i < 0.0 || i > float(TUBES - 1)) return 0.0;
    return tubeLevel(car, side, i);
}

/* ---- light ------------------------------------------------------------------- */

float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float d = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
float V_Smith(float NoV, float NoL, float a) {
    float k = a * 0.5;
    return 0.25 / ((NoV * (1.0 - k) + k) * (NoL * (1.0 - k) + k));
}
vec3 F_Schlick(vec3 f0, float VoH) { return f0 + (1.0 - f0) * pow(1.0 - VoH, 5.0); }

struct Surface {
    vec3 P, N, V;
    vec3 albedo;    // diffuse colour (0 for metals)
    vec3 f0;        // specular colour at normal incidence
    float rough;    // perceptual roughness
};

// A light of irradiance E from direction L (unit), with a lobe widened by `widen`.
vec3 brdf(Surface s, vec3 L, vec3 E, float widen) {
    float NoL = dot(s.N, L);
    if (NoL <= 0.0) return vec3(0.0);
    vec3 H = normalize(L + s.V);
    float NoV = max(dot(s.N, s.V), 1e-3), NoH = max(dot(s.N, H), 0.0), VoH = max(dot(s.V, H), 0.0);
    float a = max(s.rough * s.rough, 0.002);
    float a2 = clamp(a + widen, 0.0, 1.0);
    vec3 spec = D_GGX(NoH, a2) * (a / a2) * V_Smith(NoV, NoL, a) * F_Schlick(s.f0, VoH);
    return E * (s.albedo / PI + spec);
}

// A tube (a line light from a to b, `power` per metre): Picott's irradiance
// for the diffuse, the point on the tube nearest the reflected ray for the shine.
vec3 tubeLight(Surface s, vec3 ta, vec3 tb, vec3 power) {
    vec3 L0 = ta - s.P, L1 = tb - s.P;
    float l0 = length(L0), l1 = length(L1);
    float len = distance(ta, tb);
    float NoL = 0.5 * (dot(s.N, L0) / l0 + dot(s.N, L1) / l1);
    float E = 2.0 * len / (l0 * l1 + dot(L0, L1) + 1e-3);
    vec3 diffuse = s.albedo / PI * power * E * max(NoL, 0.0);
    vec3 R = reflect(-s.V, s.N), Ld = L1 - L0;
    float RoLd = dot(R, Ld);
    float t = clamp((dot(R, L0) * RoLd - dot(L0, Ld)) / max(dot(Ld, Ld) - RoLd * RoLd, 1e-4), 0.0, 1.0);
    vec3 Lp = L0 + t * Ld;
    float dp = length(Lp);
    vec3 L = Lp / dp;
    float NoLp = dot(s.N, L);
    if (NoLp <= 0.0) return diffuse;
    vec3 H = normalize(L + s.V);
    float NoV = max(dot(s.N, s.V), 1e-3), NoH = max(dot(s.N, H), 0.0), VoH = max(dot(s.V, H), 0.0);
    float a = max(s.rough * s.rough, 0.002);
    float a2 = clamp(a + 0.035 / dp, 0.0, 1.0);   // the tube's 3.5 cm width widens the highlight
    vec3 spec = D_GGX(NoH, a2) * (a / a2) * V_Smith(NoV, NoLp, a) * F_Schlick(s.f0, VoH);
    return diffuse + spec * power * E * NoLp;
}

// What shields a point from the tubes: the seats over the floor beneath them.
float tubeShade(vec3 p, float car) {
    float lz = p.z - car * CAR_PITCH;
    float under = smoothstep(SEAT_FRONT - 0.12, SEAT_FRONT + 0.04, abs(p.x)) * (1.0 - smoothstep(0.30, 0.37, p.y));
    float nearDoor = 0.0;
    for (int d = 0; d < 4; d++) nearDoor = max(nearDoor, 1.0 - smoothstep(0.66, 0.78, abs(lz - DOOR_Z[d])));
    under *= 1.0 - nearDoor;
    under *= 1.0 - smoothstep(9.7, 9.9, abs(lz));
    return 1.0 - 0.88 * under;
}

// The car's tubes on a surface: inside, all of its car's; outside, what leaks out of the windows.
vec3 trainLight(Surface s) {
    float car = carOf(s.P.z);
    float inside = insideCar(s.P);
    float ax = abs(s.P.x);
    if (inside < 0.5 && ax > 9.0) return vec3(0.0);
    float leak = inside > 0.5 ? 1.0 : 0.22 * (1.0 - smoothstep(2.0, 9.0, ax));
    // through the open doors, more of it reaches the platform
    if (inside < 0.5 && s.P.x > 0.0) {
        float lz = s.P.z;
        leak += 0.5 * uState.x * (1.0 - smoothstep(0.5, 3.0, abs(lz - DOOR_Z[2]))) * (1.0 - smoothstep(2.0, 6.0, ax));
    }
    vec3 colour = vec3(0.97, 1.0, 0.88) * 0.10;   // an old fluorescent, gone a little yellow
    vec3 sum = vec3(0.0);
    for (int side = 0; side < 2; side++) {
        float sd = side == 0 ? -1.0 : 1.0;
        for (int i = 0; i < TUBES; i++) {
            float lv = tubeLevel(car, sd, float(i));
            if (lv <= 0.0) continue;
            vec3 a, b;
            tubeEnds(car, sd, float(i), a, b);
            sum += tubeLight(s, a, b, colour * lv);
        }
    }
    // the fittings shade the ceiling above them
    float above = inside > 0.5 ? mix(1.0, 0.55, smoothstep(TUBE_Y - 0.03, TUBE_Y + 0.06, s.P.y)) : 1.0;
    return sum * leak * above * (inside > 0.5 ? tubeShade(s.P, car) : 1.0);
}

// The point and spot lights (all outside the train): through its windows when inside.
vec3 pointLights(Surface s) {
    float inside = insideCar(s.P);
    float lz = s.P.z;
    float atDoor = uState.x * (1.0 - smoothstep(0.6, 2.2, abs(lz - DOOR_Z[2])));
    float through = inside > 0.5 ? (s.P.x > 0.0 ? 0.06 + 0.94 * atDoor : 0.06) : 1.0;
    vec3 sum = vec3(0.0);
    int n = int(uCounts.x);
    for (int i = 0; i < n; i++) {
        vec3 d = uLightP[i].xyz - s.P;
        float d2 = dot(d, d), r = uLightP[i].w;
        if (d2 > r * r) continue;
        float dist = sqrt(d2);
        vec3 L = d / dist;
        float win = 1.0 - d2 * d2 / (r * r * r * r);
        float att = win * win / (d2 + 0.05);
        if (uLightC[i].w > 0.0) att *= smoothstep(uLightC[i].w, uLightD[i].w, dot(-L, uLightD[i].xyz));
        sum += brdf(s, L, uLightC[i].rgb * att, 0.02 / max(dist, 0.1));
    }
    return sum * through;
}

/* ---- the beam from the skylight --------------------------------------------- */

// The hanging car, as a box: does a ray from p straight up hit it?
float hangShadow(vec3 p) {
    vec3 lp = vec3(dot(uHang0, vec4(p, 1.0)), dot(uHang1, vec4(p, 1.0)), dot(uHang2, vec4(p, 1.0)));
    vec3 ld = vec3(uHang0.y, uHang1.y, uHang2.y);   // world up in the car's frame
    vec3 inv = 1.0 / (ld + vec3(1e-6));
    vec3 t0 = (-uHangSize.xyz - lp) * inv, t1 = (uHangSize.xyz - lp) * inv;
    vec3 tmin = min(t0, t1), tmax = max(t0, t1);
    float a = max(max(tmin.x, tmin.y), tmin.z), b = min(min(tmax.x, tmax.y), tmax.z);
    return (b > max(a, 0.0)) ? 1.0 : 0.0;
}

// How much of the beam a point is in (0..1): its radius narrows to the top.
float beamAt(vec3 p) {
    float top = uBeam.y, wl = uHangSize.w;
    float k = clamp((p.y - wl) / (top - wl), 0.0, 1.0);
    float r = mix(uBeamCol.w, uBeam.w, k);
    float d = length(p.xz - uBeam.xz);
    return (1.0 - smoothstep(r * 0.55, r, d)) * step(p.y, top);
}

// The beam's light on a surface (it shines straight down).
vec3 beamLight(Surface s) {
    float b = beamAt(s.P);
    if (b <= 0.0) return vec3(0.0);
    b *= 1.0 - hangShadow(s.P);
    return brdf(s, vec3(0.0, 1.0, 0.0), uBeamCol.rgb * b, 0.0);
}

#endif
