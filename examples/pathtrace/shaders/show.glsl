#version 450
// The denoised picture (linear HDR) to display values: exposure, ACES, gamma.
layout(location = 0) out vec4 o_color;
layout(set = 2, binding = 0) uniform sampler2D u_picture;
layout(set = 3, binding = 0) uniform Params { vec4 look; };   // x exposure, y 1 = show as is (a debug view)

vec3 aces(vec3 x) { return clamp(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }

void main() {
    vec3 c = texelFetch(u_picture, ivec2(gl_FragCoord.xy), 0).rgb;
    o_color = vec4(look.y > 0.5 ? clamp(c, 0.0, 1.0) : pow(aces(c * look.x), vec3(1.0 / 2.2)), 1.0);
}
