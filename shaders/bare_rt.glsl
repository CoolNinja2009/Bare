// bare_rt.glsl: ray queries against the .scene of a pass or draw (bare_rt only).
//
//   #version 460
//   #extension GL_GOOGLE_include_directive : require
//   #include "bare_rt.glsl"
//   ...
//   BareHit hit;
//   if (bare_trace(origin, dir, 1e-4, 1e9, hit)) colour = albedo[hit.mesh] * max(dot(hit.normal, light), 0.0);
//   bool shadowed = bare_occluded(hit.position + hit.normal * 1e-3, light, 0.0, 1e9);
//
// bare_add_shaders sees this include and compiles the shader for Vulkan only
// (SPIR-V 1.5 with ray queries): such shaders run on bare_rt, and passes with
// a .scene are skipped elsewhere. Bindings 16-19 of the stage's resource set
// are the scene's: inputs keep 0-15.
#ifndef BARE_RT_GLSL
#define BARE_RT_GLSL
#extension GL_EXT_ray_query : require

#ifdef BARE_VERTEX
#define BARE_RT_SET 0
#else
#define BARE_RT_SET 2
#endif

layout(set = BARE_RT_SET, binding = 16) uniform accelerationStructureEXT bare_scene;
// Per triangle, object space: three positions then three normals (w = 0).
layout(std430, set = BARE_RT_SET, binding = 17) readonly buffer BareTriangles { vec4 bare_triangles[]; };
// Per mesh: x = its first triangle in bare_triangles, y = its triangle count.
layout(std430, set = BARE_RT_SET, binding = 18) readonly buffer BareMeshes { uvec4 bare_meshes[]; };
// Per mesh: the three rows of its transform last frame (before this frame's bare_scene_move).
layout(std430, set = BARE_RT_SET, binding = 19) readonly buffer BareMotion { vec4 bare_prev_transforms[]; };

struct BareHit {
    float t;             // distance along the (unnormalised) direction
    int   mesh;          // index into the meshes given to bare_scene
    int   triangle;      // within that mesh
    vec3  position;      // world space
    vec3  prev_position; // where that point of the mesh was last frame (motion vectors; = position if it didn't move)
    vec3  normal;        // world space, unit, interpolated (the face's if the mesh had no normals), facing the ray
    vec3  face_normal;   // world space, unit, from the winding (counter-clockwise = front), facing the ray
    vec2  barycentrics;  // weights of vertices 1 and 2 (vertex 0: 1 - x - y)
    bool  front;         // the ray hit the front (counter-clockwise) side
};

// The nearest hit between tmin and tmax; false (hit untouched) on a miss.
bool bare_trace(vec3 origin, vec3 dir, float tmin, float tmax, out BareHit hit) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, bare_scene, gl_RayFlagsOpaqueEXT, 0xFF, origin, tmin, dir, tmax);
    while (rayQueryProceedEXT(q)) {}
    if (rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionTriangleEXT) return false;
    hit.t = rayQueryGetIntersectionTEXT(q, true);
    hit.mesh = rayQueryGetIntersectionInstanceCustomIndexEXT(q, true);
    hit.triangle = rayQueryGetIntersectionPrimitiveIndexEXT(q, true);
    hit.barycentrics = rayQueryGetIntersectionBarycentricsEXT(q, true);
    hit.position = origin + dir * hit.t;
    vec3 local = rayQueryGetIntersectionWorldToObjectEXT(q, true) * vec4(hit.position, 1.0);
    int row = hit.mesh * 3;
    hit.prev_position = vec3(dot(bare_prev_transforms[row], vec4(local, 1.0)),
                             dot(bare_prev_transforms[row + 1], vec4(local, 1.0)),
                             dot(bare_prev_transforms[row + 2], vec4(local, 1.0)));
    mat3 to_world_normal = mat3(rayQueryGetIntersectionWorldToObjectEXT(q, true));   // n' = n * W2O = (W2O)^T n
    int at = int(bare_meshes[hit.mesh].x + uint(hit.triangle)) * 6;
    vec3 p0 = bare_triangles[at].xyz, p1 = bare_triangles[at + 1].xyz, p2 = bare_triangles[at + 2].xyz;
    vec3 n0 = bare_triangles[at + 3].xyz, n1 = bare_triangles[at + 4].xyz, n2 = bare_triangles[at + 5].xyz;
    vec3 b = vec3(1.0 - hit.barycentrics.x - hit.barycentrics.y, hit.barycentrics);
    vec3 fn = normalize(cross(p1 - p0, p2 - p0) * to_world_normal);
    vec3 n = normalize((n0 * b.x + n1 * b.y + n2 * b.z) * to_world_normal);
    hit.front = dot(fn, dir) < 0.0;
    hit.face_normal = hit.front ? fn : -fn;
    hit.normal = dot(n, hit.face_normal) < 0.0 ? -n : n;
    return true;
}

// Whether anything lies between tmin and tmax along the ray (shadows, visibility).
bool bare_occluded(vec3 origin, vec3 dir, float tmin, float tmax) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, bare_scene, gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT, 0xFF, origin,
                          tmin, dir, tmax);
    while (rayQueryProceedEXT(q)) {}
    return rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}

// Random numbers for path tracing: a PCG hash. Seed from the pixel and frame,
// e.g. uint seed = bare_seed(uvec2(gl_FragCoord.xy), frame).
uint bare_hash(uint v) {
    uint s = v * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}
uint bare_seed(uvec2 pixel, uint frame) { return bare_hash(pixel.x + bare_hash(pixel.y + bare_hash(frame))); }
float bare_random(inout uint seed) {   // [0, 1)
    seed = bare_hash(seed);
    return float(seed >> 8) * (1.0 / 16777216.0);
}

// A direction about unit normal n, cosine-weighted (diffuse bounces: pdf = cos / pi).
vec3 bare_cosine_dir(vec3 n, inout uint seed) {
    float u = bare_random(seed), v = bare_random(seed);
    float r = sqrt(u), phi = 6.28318530718 * v;
    vec3 t = normalize(abs(n.x) > 0.5 ? cross(n, vec3(0, 1, 0)) : cross(n, vec3(1, 0, 0)));
    vec3 s = cross(n, t);
    return normalize(t * (r * cos(phi)) + s * (r * sin(phi)) + n * sqrt(max(0.0, 1.0 - u)));
}

#endif
