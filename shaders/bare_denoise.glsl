// bare_denoise.glsl: what a trace shader writes for bare_denoise.
//
//   #extension GL_GOOGLE_include_directive : require
//   #include "bare_denoise.glsl"      // declares outputs 0-6 (the guides, in BareDenoiseGuides order)
//   ...
//   BareDenoiseOut o = bare_denoise_out();
//   o.diffuse = diffuse_light;          // light the eye sees from the surface's diffuse lobe
//   o.specular = specular_light;        // ... and from its reflection (0 if it has none)
//   o.hit_distance = first_bounce_t;    // how far the first diffuse bounce went (0 = nothing)
//   o.specular_hit_distance = reflection_t;
//   o.normal = hit.normal;  o.id = float(hit.mesh + 1);
//   o.albedo = base_colour;  o.metalness = metal;  o.roughness = r;
//   o.depth = dot(hit.position - cam_pos, cam_fwd);
//   o.prev_depth = dot(hit.prev_position - prev_cam_pos, prev_cam_fwd);
//   o.motion = project_with_last_frames_camera(hit.prev_position) - pixel_centre;
//   o.reflection_motion = ...;          // optional: where what's reflected was last frame
//   bare_denoise_write(o);
//
// The surface model is metal / roughness: diffuse light is divided by
// base x (1 - metalness), specular by F0 = mix(0.04, base, metalness), and the
// denoiser multiplies them back after filtering, so texture detail stays sharp.
// Only light that fits that is separated well: anything else (a coloured
// coat, light seen through glass) can go in `emission`, which isn't filtered,
// or in `diffuse` with metalness 0.
//
// Write the guides of the surface the denoiser should accumulate on: through
// a mirror or clear glass, the surface seen in it (with the mirror's tint in
// the albedo and the distance travelled as the depth), so it gets a history of
// its own. Pixels that show nothing (sky) keep id 0 and only their emission.
#ifndef BARE_DENOISE_GLSL
#define BARE_DENOISE_GLSL

layout(location = 0) out vec4 bare_guide_diffuse;
layout(location = 1) out vec4 bare_guide_specular;
layout(location = 2) out vec4 bare_guide_surface;
layout(location = 3) out vec4 bare_guide_depth_motion;
layout(location = 4) out vec4 bare_guide_albedo;
layout(location = 5) out vec4 bare_guide_emission;
layout(location = 6) out vec4 bare_guide_reflection_motion;

struct BareDenoiseOut {
    vec3  diffuse;                 // diffuse light (as seen, with the surface's colour)
    vec3  specular;                // reflected light (as seen)
    float hit_distance;            // to what the first diffuse bounce hit; 0 = nothing or unknown (far)
    float specular_hit_distance;   // to what the reflection hit; 0 = unknown (far)
    vec3  normal;                  // world space, unit length
    float roughness;               // 0 smooth .. 1
    float metalness;               // 0 dielectric .. 1 metal
    float id;                      // which surface: differs across every edge that matters; 0 = nothing here
    float depth;                   // view depth: along the camera's forward axis; 0 = nothing here
    float prev_depth;              // the same point's depth in last frame's camera (0 = same as depth)
    vec2  motion;                  // pixels from this pixel's centre to where the point was last frame
    vec2  reflection_motion;       // the same for what the surface reflects (default: unknown, use motion)
    vec3  albedo;                  // base colour
    vec3  emission;                // light given off (and anything else not to be filtered)
};

BareDenoiseOut bare_denoise_out() {
    BareDenoiseOut o;
    o.diffuse = vec3(0.0), o.specular = vec3(0.0), o.hit_distance = 0.0, o.specular_hit_distance = 0.0;
    o.normal = vec3(0.0, 0.0, 1.0), o.roughness = 1.0, o.metalness = 0.0, o.id = 0.0;
    o.depth = 0.0, o.prev_depth = 0.0, o.motion = vec2(0.0), o.reflection_motion = vec2(3e4);
    o.albedo = vec3(1.0), o.emission = vec3(0.0);
    return o;
}

// Light divided by albedo, where the albedo isn't too dark to divide by.
vec3 bare_denoise_demodulate(vec3 light, vec3 albedo) { return light / max(albedo, vec3(1e-3)); }

vec2 bare_oct_encode(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return n.xy;
}

void bare_denoise_write(BareDenoiseOut o) {
    float metal = clamp(o.metalness, 0.0, 1.0);
    vec3 d = bare_denoise_demodulate(o.diffuse, o.albedo * (1.0 - metal));
    vec3 s = bare_denoise_demodulate(o.specular, mix(vec3(0.04), o.albedo, metal));
    bare_guide_diffuse = vec4(min(d, vec3(6e4)), o.hit_distance);
    bare_guide_specular = vec4(min(s, vec3(6e4)), o.specular_hit_distance);
    bare_guide_surface = vec4(bare_oct_encode(o.normal), o.roughness, o.id);
    bare_guide_depth_motion = vec4(o.depth, o.motion, o.prev_depth > 0.0 ? o.prev_depth : o.depth);
    bare_guide_albedo = vec4(o.albedo, metal);
    bare_guide_emission = vec4(o.emission, 1.0);
    bare_guide_reflection_motion = vec4(o.reflection_motion, 0.0, 0.0);
}

#endif
