#version 450
// final.glsl: the camcorder. A wide lens (barrel distortion, colour fringes at
// the edges, darker corners), bloom, the exposure riding on what it sees, a
// filmic curve, a MiniDV grade (shadows that sink to green-black, warm
// highlights, a little desaturated), CCD grain that grows in the dark, and
// tape trouble when the line display glitches.
// Inputs: 0 the scene, 1 the bloom.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o;
layout(set = 2, binding = 0) uniform sampler2D uScene;
layout(set = 2, binding = 1) uniform sampler2D uBloom;
layout(set = 3, binding = 0) uniform Params {
    vec4 uRes;    // size, 1 / size
    vec4 uLook;   // x: exposure, y: time, z: frame, w: glitch (0..1)
    vec4 uLens;   // x: barrel, y: fringe, z: vignette, w: grain
};

float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float srgb(float c) { return c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }

vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }

void main() {
    vec2 uv = v_uv;
    float t = uLook.y;
    // tape trouble: lines torn sideways, for a moment
    if (uLook.w > 0.0) {
        float band = floor(uv.y * 90.0);
        float tear = step(0.82, hash12(vec2(band, floor(t * 30.0)))) * (hash12(vec2(band * 1.7, floor(t * 60.0))) - 0.5);
        uv.x += tear * 0.05 * uLook.w;
        uv.y += (hash12(vec2(floor(t * 20.0), 3.0)) - 0.5) * 0.01 * uLook.w;
    }
    // the wide lens: the picture is rendered a little wider and bent back in
    vec2 p = uv * 2.0 - 1.0;
    float aspect = uRes.x * uRes.w;
    float r2 = (p.x * p.x * aspect * aspect + p.y * p.y) / (aspect * aspect + 1.0);
    float k = uLens.x;
    vec2 base = p * (1.0 - k * (1.0 - r2));
    float f = uLens.y * r2;
    vec3 c;
    c.r = texture(uScene, (base * (1.0 + f)) * 0.5 + 0.5).r;
    c.g = texture(uScene, base * 0.5 + 0.5).g;
    c.b = texture(uScene, (base * (1.0 - f)) * 0.5 + 0.5).b;
    vec3 bloom = texture(uBloom, base * 0.5 + 0.5).rgb;
    c += bloom * 0.045;

    c *= uLook.x;
    c = aces(c);
    // the grade: green-black shadows, warm highlights, a little less colour
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(l), c, 0.86);
    c += vec3(-0.002, 0.003, 0.001) * (1.0 - smoothstep(0.0, 0.25, l));
    c *= mix(vec3(1.0), vec3(1.05, 1.0, 0.92), smoothstep(0.35, 1.0, l));
    c = max(c, 0.0);
    // corners
    float vig = 1.0 - uLens.z * smoothstep(0.25, 1.15, r2 * 1.6);
    c *= vig;
    vec3 outc = vec3(srgb(c.r), srgb(c.g), srgb(c.b));
    // CCD grain: luma and a little chroma, heavier in the dark
    float g = hash12(gl_FragCoord.xy + vec2(uLook.z * 17.0, uLook.z * 3.1)) - 0.5;
    vec3 gc = vec3(hash12(gl_FragCoord.xy * 1.3 + uLook.z), hash12(gl_FragCoord.xy * 0.7 + uLook.z * 2.0), hash12(gl_FragCoord.xy * 1.9 + uLook.z * 5.0)) - 0.5;
    float dark = 1.0 - smoothstep(0.0, 0.6, srgb(l));
    outc += (g * 0.8 + gc * 0.12) * uLens.w * (0.3 + 0.7 * dark);
    // the glitch bleeds the colour sideways
    if (uLook.w > 0.0) outc += vec3(0.08, -0.03, 0.06) * uLook.w * step(0.9, hash12(vec2(floor(uv.y * 60.0), floor(t * 25.0))));
    o = vec4(outc, 1.0);
}
