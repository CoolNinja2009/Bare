// bare_denoise.glsl: what a trace shader writes for bare_denoise.
//
//   #extension GL_GOOGLE_include_directive : require
//   #include "bare_denoise.glsl"      // declares outputs 0-4 (the guides, in BareDenoiseGuides order)
//   ...
//   BareDenoiseOut o = bare_denoise_out();
//   o.diffuse = light / albedo;        // the light reaching the eye, without the surface's colour
//   o.hit_distance = first_bounce_t;   // how far the first bounce went (0 = nothing)
//   o.normal = hit.normal;  o.id = float(hit.mesh + 1);  o.albedo = albedo;
//   o.depth = dot(hit.position - cam_pos, cam_fwd);
//   o.prev_depth = dot(hit.prev_position - prev_cam_pos, prev_cam_fwd);
//   o.motion = project_with_last_frames_camera(hit.prev_position) - pixel_centre;
//   bare_denoise_write(o);
//
// Write the guides of the surface the denoiser should accumulate on: through
// a mirror or clear glass, the surface seen in it (with the mirror's tint in
// the albedo and the distance travelled as the depth), so it gets a history of
// its own. Pixels that show nothing (sky) keep id 0 and only their emission.
// Divide by the albedo only where it isn't near 0 (bare_denoise_demodulate).
#ifndef BARE_DENOISE_GLSL
#define BARE_DENOISE_GLSL

layout(location = 0) out vec4 bare_guide_diffuse;
layout(location = 1) out vec4 bare_guide_surface;
layout(location = 2) out vec4 bare_guide_depth_motion;
layout(location = 3) out vec4 bare_guide_albedo;
layout(location = 4) out vec4 bare_guide_emission;

struct BareDenoiseOut {
    vec3  diffuse;        // light / albedo
    float hit_distance;   // to what the first bounce hit; 0 = nothing or unknown (treated as far)
    vec3  normal;         // world space, unit length
    float roughness;      // 0 smooth .. 1
    float id;             // which surface: differs across every edge that matters; 0 = nothing here
    float depth;          // view depth: along the camera's forward axis; 0 = nothing here
    float prev_depth;     // the same point's depth in last frame's camera (0 = same as depth)
    vec2  motion;         // pixels from this pixel's centre to where the point was last frame
    vec3  albedo;
    vec3  emission;       // light given off (and anything else not to be filtered)
};

BareDenoiseOut bare_denoise_out() {
    BareDenoiseOut o;
    o.diffuse = vec3(0.0), o.hit_distance = 0.0, o.normal = vec3(0.0, 0.0, 1.0), o.roughness = 1.0, o.id = 0.0;
    o.depth = 0.0, o.prev_depth = 0.0, o.motion = vec2(0.0), o.albedo = vec3(1.0), o.emission = vec3(0.0);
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
    bare_guide_diffuse = vec4(min(o.diffuse, vec3(6e4)), o.hit_distance);
    bare_guide_surface = vec4(bare_oct_encode(o.normal), o.roughness, o.id);
    bare_guide_depth_motion = vec4(o.depth, o.motion, o.prev_depth > 0.0 ? o.prev_depth : o.depth);
    bare_guide_albedo = vec4(o.albedo, 1.0);
    bare_guide_emission = vec4(o.emission, 1.0);
}

#endif
