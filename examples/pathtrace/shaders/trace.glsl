#version 460
// One sample for every pixel, written as bare_denoise's guides: the diffuse
// and the reflected light leaving the surface the pixel shows, how far each
// travelled, the surface's normal, roughness, depth, id and motion since last
// frame, where its reflection was last frame, its colour, metalness and
// anything it emits.
//
// Glass is seen through: the camera ray refracts through the glass ball and
// the guides describe the surface behind it (the ball's tint in the albedo,
// the distance travelled as the depth), so the denoiser accumulates that
// surface like any other; the light the ball reflects goes in as emission.
// Ray traced, mirrors are seen through the same way (the gold ball is one).
//
// Materials: diffuse, rough metal, glass, a glossy coat over diffuse (the
// floor, hair) and leaves (diffuse on both sides, letting some light through).
// Colours can carry a pattern (checks, stripes, blotches in world space, or a
// tint per group of triangles: a leaf, a strand). Path traced (mode 0): next-event estimation on the ceiling light,
// Russian roulette after three bounces. Ray traced (mode 1): four light
// samples + shadow rays per diffuse hit, mirrors and glass followed, a flat
// ambient instead of bounced light. The first bounce takes its random numbers
// from blue noise; deeper ones from PCG.
#extension GL_GOOGLE_include_directive : require
#include "bare_rt.glsl"
#include "bare_noise.glsl"
#include "bare_denoise.glsl"

layout(set = 2, binding = 0) uniform sampler2D u_blue;

#define MESHES 13
#define LIGHT_MESH 5
layout(set = 3, binding = 0) uniform Params {
    vec4 cam_pos;      // xyz, w = tan(fov / 2)
    vec4 cam_right, cam_up, cam_fwd;
    vec4 prev_pos, prev_right, prev_up, prev_fwd;   // last frame's camera
    vec4 frame;        // x frame number, y mode, z bounces, w 1 = all light as diffuse (phase 2's way)
    vec4 size;         // xy pixels, zw this frame's jitter for every pixel (upsampling; z < -1: blue noise)
    vec4 light_corner, light_u, light_v;   // the area light: a parallelogram
    vec4 albedo[MESHES];                   // rgb, w = kind (0 diffuse, 1 metal, 2 glass, 3 coated, 4 leaf)
    vec4 emission[MESHES];                 // rgb radiance, w = roughness (metal, coat)
    vec4 shape[MESHES];                    // x radius of curvature (0 = flat), y pattern, z its scale, w transmission
    vec4 albedo2[MESHES];                  // the pattern's second colour
};
#include "camera.glsl"

const float PI = 3.14159265359;
const vec3 SKY = vec3(0.02, 0.022, 0.03);

vec3 sample_light(vec3 p, vec3 n, vec2 u) {
    vec3 q = light_corner.xyz + light_u.xyz * u.x + light_v.xyz * u.y;
    vec3 to = q - p;
    float d2 = dot(to, to), d = sqrt(d2);
    vec3 l = to / d;
    float cos_s = dot(n, l);
    vec3 ln = cross(light_u.xyz, light_v.xyz);
    float area = length(ln);
    float cos_l = abs(dot(ln / area, l));
    if (cos_s <= 0.0 || bare_occluded(p, l, 1e-3, d - 2e-3)) return vec3(0);
    return emission[LIGHT_MESH].rgb * cos_s * cos_l * area / d2;
}

uint hash_u(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float hash3(ivec3 c) { return float(hash_u(uint(c.x) * 73856093u ^ hash_u(uint(c.y) * 19349663u ^ hash_u(uint(c.z))))) / 4294967295.0; }
float value_noise(vec3 p) {
    ivec3 c = ivec3(floor(p));
    vec3 f = fract(p), u = f * f * (3.0 - 2.0 * f);
    float n = 0.0;
    for (int k = 0; k < 8; k++) {
        ivec3 o = ivec3(k & 1, (k >> 1) & 1, k >> 2);
        vec3 w = mix(1.0 - u, u, vec3(o));
        n += w.x * w.y * w.z * hash3(c + o);
    }
    return n;
}

// The surface's colour where the ray hit it: the mesh's, or its pattern. Off
// by a fraction of a cell so no cell edge falls exactly on a wall.
vec3 surface_colour(BareHit h) {
    vec3 c = albedo[h.mesh].rgb;
    int pattern = int(shape[h.mesh].y + 0.5);
    if (pattern == 0) return c;
    float s = shape[h.mesh].z, m;
    vec3 p = h.position / s + 0.2513;
    if (pattern == 1) m = mod(floor(p.x) + floor(p.y) + floor(p.z), 2.0);
    else if (pattern == 2) m = step(0.5, fract(p.x + 0.6 * p.z + 0.3 * p.y));
    else if (pattern == 3) m = smoothstep(0.4, 0.6, 0.6 * value_noise(p) + 0.4 * value_noise(p * 2.7));
    else m = float(hash_u(uint(h.triangle) / uint(max(s, 1.0)) + uint(h.mesh) * 7919u) & 1023u) / 1023.0;
    return mix(c, albedo2[h.mesh].rgb, m);
}

vec3 sphere_dir(vec2 u) {
    float z = u.x * 2.0 - 1.0, a = u.y * 2.0 * PI;
    return vec3(sqrt(1.0 - z * z) * vec2(cos(a), sin(a)), z);
}

vec3 cosine_dir(vec3 n, vec2 u) {
    vec3 t = normalize(cross(abs(n.x) > 0.5 ? vec3(0, 1, 0) : vec3(1, 0, 0), n)), b = cross(n, t);
    float r = sqrt(u.x), a = 2.0 * PI * u.y;
    return normalize(t * (r * cos(a)) + b * (r * sin(a)) + n * sqrt(max(1.0 - u.x, 0.0)));
}

float fresnel(float c) { return 0.04 + 0.96 * pow(1.0 - clamp(c, 0.0, 1.0), 5.0); }   // ior 1.5 (Schlick)

// A path from o along d: the light coming back. `emissive` says whether light
// sources it hits count (not after a diffuse bounce, which sampled them
// directly). `first` is the distance to its first hit (0 if it escaped).
vec3 path(vec3 o, vec3 d, bool emissive, int depth, inout uint seed, out float first) {
    first = 0.0;
    bool rt = frame.y > 0.5;
    int bounces = int(frame.z);
    vec3 L = vec3(0), tp = vec3(1);
    for (int b = depth; b < 16 && b <= bounces; b++) {
        BareHit h;
        if (!bare_trace(o, d, 1e-4, 1e4, h)) {
            L += tp * SKY;
            break;
        }
        if (b == depth) first = h.t;
        vec4 a = vec4(surface_colour(h), albedo[h.mesh].w), e = emission[h.mesh];
        if (emissive || h.mesh != LIGHT_MESH) L += tp * e.rgb;   // only the ceiling light is sampled directly
        if (dot(e.rgb, e.rgb) > 0.0) break;   // lights don't reflect
        vec3 p = h.position, lp = p + h.face_normal * 1e-4, dn = normalize(d);
        int kind = int(a.w + 0.5);
        // The coat reflects F of the light (its share of the paths) and lets
        // the rest through to the diffuse layer under it.
        float F = kind == 3 ? fresnel(-dot(dn, h.normal)) : 0.0;
        bool diffuse = kind == 0 || kind == 4 || (kind == 3 && (rt || bare_random(seed) >= F));
        if (diffuse) {
            // A leaf is diffuse on both sides and lets `trans` as much through.
            float trans = kind == 4 ? shape[h.mesh].w : 0.0;
            vec3 bp = p - h.face_normal * 1e-4;
            if (rt) {
                vec3 direct = vec3(0);
                for (int k = 0; k < 4; k++) direct += sample_light(lp, h.normal, vec2(bare_random(seed), bare_random(seed)));
                if (trans > 0.0)
                    for (int k = 0; k < 4; k++) direct += trans * sample_light(bp, -h.normal, vec2(bare_random(seed), bare_random(seed)));
                L += tp * (1.0 - F) * a.rgb * (direct * 0.25 / PI + 0.06 * (1.0 + trans));   // + ambient for the bounces it doesn't trace
                if (kind != 3) break;
                tp *= F;   // and on as the coat's mirror reflection
                o = lp, d = reflect(dn, h.normal), emissive = true;
            } else {
                vec3 direct = sample_light(lp, h.normal, vec2(bare_random(seed), bare_random(seed)));
                if (trans > 0.0) direct += trans * sample_light(bp, -h.normal, vec2(bare_random(seed), bare_random(seed)));
                L += tp * a.rgb / PI * direct;
                // Cosine sampling: brdf * cos / pdf = albedo; a leaf picks a side by its share.
                bool through = trans > 0.0 && bare_random(seed) * (1.0 + trans) >= 1.0;
                tp *= a.rgb * (1.0 + trans);
                o = through ? bp : lp, d = bare_cosine_dir(through ? -h.normal : h.normal, seed), emissive = false;
            }
        } else if (kind == 1 || kind == 3) {
            vec3 r = reflect(dn, h.normal) + (rt ? 0.0 : e.w) * sphere_dir(vec2(bare_random(seed), bare_random(seed)));
            if (dot(r, h.face_normal) <= 0.0) break;
            if (kind == 1) tp *= a.rgb;
            o = lp, d = normalize(r), emissive = true;
        } else {
            vec3 t = refract(dn, h.normal, h.front ? 1.0 / 1.5 : 1.5);
            if (dot(t, t) == 0.0 || bare_random(seed) < fresnel(-dot(dn, h.normal))) {
                d = reflect(dn, h.normal);
                o = lp;
            } else {
                d = t;
                o = p - h.face_normal * 1e-4;
            }
            tp *= a.rgb;
            emissive = true;
        }
        if (b >= 3 && !rt) {   // Russian roulette keeps long paths unbiased and cheap
            float keep = clamp(max(tp.r, max(tp.g, tp.b)), 0.05, 0.95);
            if (bare_random(seed) > keep) break;
            tp /= keep;
        }
    }
    return L;
}

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    uint seed = bare_seed(uvec2(px), uint(frame.x));
    uint fr = uint(frame.x);
    bool rt = frame.y > 0.5, merged = frame.w > 0.5;
    // Antialiasing: the resolve averages the jitter over frames. Upsampling
    // needs the same offset in every pixel (the resolve knows where rays went).
    vec2 jitter = size.z < -1.0 ? bare_blue2(u_blue, px, fr, 0) : size.zw + 0.5;
    vec2 at = vec2(px) + jitter;
    vec3 d0 = camera_dir(cam_pos, cam_right, cam_up, cam_fwd, at, size.xy);
    // Through curved glass a tiny change of ray lands far away, so jittered
    // rays would see a different surface every frame and never build a
    // history: a pixel whose ray meets glass (or, ray traced, a curved
    // mirror) first looks through its centre.
    BareHit h;
    if (bare_trace(cam_pos.xyz, d0, 1e-4, 1e4, h)) {
        int k0 = int(albedo[h.mesh].w + 0.5);
        if (k0 == 2 || (rt && k0 == 1 && shape[h.mesh].x > 0.0)) {
            at = vec2(px) + 0.5;
            d0 = camera_dir(cam_pos, cam_right, cam_up, cam_fwd, at, size.xy);
        }
    }
    BareDenoiseOut o = bare_denoise_out();

    // Follow the camera ray through glass (refraction only: the reflection is
    // traced on its own and added as emission) and, ray traced, mirrors, to
    // the surface seen in them.
    vec3 org = cam_pos.xyz, d = d0, tp = vec3(1.0), extra = vec3(0.0);
    float travelled = 0.0;
    int chain = 0;
    bool hit = false, mirrored = false;
    for (; chain < 8; chain++) {
        hit = bare_trace(org, d, 1e-4, 1e4, h);
        if (!hit) break;
        travelled += h.t;
        int kind = int(albedo[h.mesh].w + 0.5);
        vec3 side = h.face_normal * 1e-4;
        if (rt && kind == 1 && !merged) {   // a mirror: what it shows has a history of its own
            tp *= albedo[h.mesh].rgb;
            org = h.position + side;
            d = reflect(d, h.normal);
            mirrored = true;
            continue;
        }
        if (kind != 2) break;
        vec3 t = refract(d, h.normal, h.front ? 1.0 / 1.5 : 1.5);
        float f = dot(t, t) == 0.0 ? 1.0 : fresnel(-dot(d, h.normal));
        vec3 r = reflect(d, h.normal);
        // Follow whichever way most of the light goes (through, or reflected at
        // grazing angles and inside the ball); trace the other once as emission.
        bool through = f < 0.5;
        float ignored, w = through ? f : 1.0 - f;
        if (w > 0.0) extra += tp * w * albedo[h.mesh].rgb *
                              path(h.position + (through ? side : -side), through ? r : t, true, chain + 1, seed, ignored);
        tp *= (1.0 - w) * albedo[h.mesh].rgb;
        org = h.position + (through ? -side : side);
        d = through ? t : r;
    }
    if (!hit) {   // sky (the room is closed, so only through glass at a grazing angle)
        o.emission = extra + (chain < 8 ? tp * SKY : vec3(0.0));
        bare_denoise_write(o);
        return;
    }

    // Where the surface was last frame: through glass or a mirror, the point
    // that far along the camera ray (exact for flat ones, close for the
    // balls); seen directly, the hit point carried by its mesh's last transform.
    vec3 p = h.position, n = h.normal;
    vec3 seen = chain == 0 ? p : cam_pos.xyz + d0 * travelled;
    vec3 prev = chain == 0 ? h.prev_position : seen;
    o.depth = dot(seen - cam_pos.xyz, cam_fwd.xyz);
    o.prev_depth = dot(prev - prev_pos.xyz, prev_fwd.xyz);
    o.motion = camera_project(prev_pos, prev_right, prev_up, prev_fwd, prev, size.xy) - at;
    o.normal = n;
    o.id = float(h.mesh + 1 + 16 * chain);

    vec4 a = vec4(surface_colour(h), albedo[h.mesh].w), e = emission[h.mesh];
    int kind = int(a.w + 0.5);
    vec3 base = tp * a.rgb;
    o.emission = extra + tp * e.rgb;
    if (dot(e.rgb, e.rgb) > 0.0) {   // the light itself
        bare_denoise_write(o);
        return;
    }
    vec3 lp = p + h.face_normal * 1e-4;
    float F = kind == 3 ? fresnel(-dot(d, n)) : 0.0;
    vec3 diffuse = vec3(0.0), specular = vec3(0.0);
    float hit_dist = 0.0, spec_dist = 0.0;
    if (kind == 0 || kind == 3 || kind == 4) {
        vec3 light = vec3(0.0);
        float trans = kind == 4 ? shape[h.mesh].w : 0.0;
        vec3 bp = p - h.face_normal * 1e-4;   // a leaf's other side
        if (rt) {
            for (int k = 0; k < 4; k++) light += sample_light(lp, n, bare_blue2(u_blue, px, fr, 4 + 2 * k)) / PI * 0.25;
            if (trans > 0.0)
                for (int k = 0; k < 4; k++)
                    light += trans * sample_light(bp, -n, vec2(bare_random(seed), bare_random(seed))) / PI * 0.25;
            light += vec3(0.06) * (1.0 + trans);
        } else {
            light = sample_light(lp, n, bare_blue2(u_blue, px, fr, 2)) / PI;
            if (trans > 0.0) light += trans * sample_light(bp, -n, vec2(bare_random(seed), bare_random(seed))) / PI;
            bool through = trans > 0.0 && bare_random(seed) * (1.0 + trans) >= 1.0;
            light += (1.0 + trans) * path(through ? bp : lp, cosine_dir(through ? -n : n, bare_blue2(u_blue, px, fr, 4)),
                                          false, chain + 1, seed, hit_dist);
        }
        // Direct light changes over about the distance to the light (steeply
        // right beside it), so that bounds how far it may be blurred too.
        vec3 lc = light_corner.xyz + 0.5 * (light_u.xyz + light_v.xyz);
        float to_light = max(distance(p, lc) - 0.5 * length(light_u.xyz), 0.01);
        hit_dist = hit_dist > 0.0 ? min(hit_dist, to_light) : to_light;
        diffuse = light * base * (1.0 - F);
    }
    float roughness = kind == 0 ? 1.0 : rt ? 0.0 : e.w;
    if (kind == 1 || kind == 3) {   // the reflection: glossy (rough metal, the coat), a mirror ray traced
        vec2 u = bare_blue2(u_blue, px, fr, kind == 1 ? 2 : 8);
        vec3 r = reflect(d, n) + roughness * sphere_dir(u);
        if (dot(r, h.face_normal) > 0.0) specular = path(lp, normalize(r), true, chain + 1, seed, spec_dist);
        specular *= kind == 1 ? base : tp * F;
    }
    // Only to keep half floats finite; the denoiser bounds fireflies itself.
    diffuse = min(diffuse, vec3(64.0)), specular = min(specular, vec3(64.0));

    if (merged) {   // phase 2's way: all of it one signal, by the surface's colour
        o.diffuse = diffuse + specular;
        o.hit_distance = kind == 1 ? spec_dist : hit_dist;
        o.albedo = base;
    } else {
        o.diffuse = diffuse, o.specular = specular;
        o.hit_distance = hit_dist, o.specular_hit_distance = spec_dist;
        o.albedo = base, o.metalness = kind == 1 ? 1.0 : 0.0;
        // Where the reflection was last frame: the reflected point's image
        // behind the mirror (as far behind as it is in front for a flat one;
        // within half the radius for a convex one), moving with the surface.
        if (spec_dist > 0.0) {
            float R = shape[h.mesh].x, v = R > 0.0 ? spec_dist * 0.5 * R / (spec_dist + 0.5 * R) : spec_dist;
            vec3 image = cam_pos.xyz + d0 * (travelled + v);
            vec3 was = image + (chain == 0 ? h.prev_position - p : vec3(0.0));
            o.reflection_motion = camera_project(prev_pos, prev_right, prev_up, prev_fwd, was, size.xy) - at;
        }
    }
    o.roughness = roughness;
    bare_denoise_write(o);
}
