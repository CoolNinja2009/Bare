// camera.glsl: the pinhole camera every pass shares (included, not compiled alone).
// A camera is four vec4s: pos (w = tan(fov / 2)), right, up, fwd (unit vectors).
// Pixels count from the top left; `pixel` is a position in pixels (centres at +0.5).

vec3 camera_dir(vec4 pos, vec4 right, vec4 up, vec4 fwd, vec2 pixel, vec2 size) {
    vec2 ndc = pixel / size * 2.0 - 1.0;
    float aspect = size.x / size.y;
    return normalize(fwd.xyz + right.xyz * ndc.x * aspect * pos.w - up.xyz * ndc.y * pos.w);
}

// Where world point p lands on that camera's picture, in pixels; x < 0 if behind it.
vec2 camera_project(vec4 pos, vec4 right, vec4 up, vec4 fwd, vec3 p, vec2 size) {
    vec3 v = p - pos.xyz;
    float z = dot(v, fwd.xyz);
    if (z <= 1e-4) return vec2(-1e9);
    float aspect = size.x / size.y;
    vec2 ndc = vec2(dot(v, right.xyz) / (z * pos.w * aspect), -dot(v, up.xyz) / (z * pos.w));
    return (ndc + 1.0) * 0.5 * size;
}

float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
