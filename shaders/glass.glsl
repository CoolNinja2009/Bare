#version 450
// glass.glsl: liquid glass (BARE_CMD_GLASS). One quad per glass command,
// covering its shapes plus their shadow. The fragment shader samples a copy of
// everything drawn so far (u_backdrop, with mipmaps for frost) and bends it
// through a curved rim.
//
// Model: each shape is a slab of glass whose edge is rounded over `depth`
// pixels with a squircle profile: flat for most of its width, then a steep
// shoulder. A ray that enters the shoulder bends by Snell's law, so the
// backdrop is compressed in a narrow band at the edge and the middle is clear.
// Red, green and blue bend by slightly different amounts (dispersion). Light
// from the top left leaves a thin line on the edge that faces it, and a second
// one where it leaves the glass on the far side (shine); the sides between
// stay almost dark. Shapes melt together with a smooth minimum of their
// distance fields (merge). Zoom magnifies the backdrop about the centre of the
// nearest shape, like a loupe; amount fades the glass (not its shadow) so it
// can condense out of the backdrop and dissolve back into it. Fade dissolves
// the lowest part of the glass, for a bar that content scrolls under.
//
// Liquid: a slab can be filled to a level. The surface is the sum of the first
// two standing waves of a tank (slosh and ripple) and climbs a little at the
// walls. We look at it slightly from above, so its far edge shows as a second,
// fainter line with a lit sliver of surface between the two.
//
// Units: physical pixels, y down. SDL3 GPU SPIR-V bindings: vertex uniforms
// set 1, fragment samplers set 2, fragment uniforms set 3.

#ifdef BARE_VERTEX

layout(set = 1, binding = 0) uniform Quad {
    vec4 u_viewport;   // width, height
    vec4 u_bounds;     // x, y, w, h
};

layout(location = 0) out vec2 v_pos;

void main() {
    vec2 corner = vec2(float(gl_VertexIndex & 1), float((gl_VertexIndex >> 1) & 1));
    vec2 p = u_bounds.xy + corner * u_bounds.zw;
    v_pos = p;
    gl_Position = vec4(p.x / u_viewport.x * 2.0 - 1.0, 1.0 - p.y / u_viewport.y * 2.0, 0.0, 1.0);
}

#endif

#ifdef BARE_FRAGMENT

layout(location = 0) in vec2 v_pos;
layout(location = 0) out vec4 o_color;   // premultiplied alpha

layout(set = 2, binding = 0) uniform sampler2D u_backdrop;

layout(set = 3, binding = 0) uniform Glass {
    vec4 u_shapes[8];      // x, y, w, h
    vec4 u_radii[2];       // radius of shape i = u_radii[i / 4][i % 4]
    vec4 u_p0;             // count, merge, depth, refraction
    vec4 u_p1;             // blur, dispersion, shine, opacity
    vec4 u_tint;           // rgb, strength
    vec4 u_shadow;         // offset x, offset y, blur, spread
    vec4 u_shadow_color;   // straight alpha
    vec4 u_target;         // backdrop width, height
    vec4 u_p2;             // amount, zoom, light angle (radians clockwise), fade
    vec4 u_p3;             // level, slosh, ripple, 0
    vec4 u_liquid;         // rgb, strength
};

float sd_round_box(vec2 p, vec2 h, float r) {
    vec2 q = abs(p) - h + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

// Polynomial smooth minimum: melts a and b together over k pixels.
float smin(float a, float b, float k) {
    if (k <= 0.0) return min(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * k * 0.25;
}

// Signed distance to the merged glass surface, shapes grown by `grow`.
float field(vec2 p, float grow) {
    int count = int(u_p0.x + 0.5);
    float d = 1e6;
    for (int i = 0; i < 8; i++) {
        if (i >= count) break;
        vec4 s = u_shapes[i];
        vec2 h = s.zw * 0.5;
        float r = min(u_radii[i / 4][i % 4], min(h.x, h.y));
        d = smin(d, sd_round_box(p - (s.xy + h), max(h + grow, vec2(0.0)), max(r + grow, 0.0)), u_p0.y);
    }
    return d;
}

// Centre of the shape nearest to p (the loupe magnifies about it).
vec2 nearest_centre(vec2 p) {
    int count = int(u_p0.x + 0.5);
    float best = 1e6;
    vec2 c = p;
    for (int i = 0; i < 8; i++) {
        if (i >= count) break;
        vec4 s = u_shapes[i];
        vec2 h = s.zw * 0.5;
        float r = min(u_radii[i / 4][i % 4], min(h.x, h.y));
        float d = sd_round_box(p - (s.xy + h), h, r);
        if (d < best) { best = d; c = s.xy + h; }
    }
    return c;
}

float erf_approx(float x) {
    float s = sign(x), a = abs(x);
    float t = 1.0 + (0.278393 + (0.230389 + 0.078108 * (a * a)) * a) * a;
    t *= t;
    return s - s / (t * t);
}

// Frosted backdrop: taps on a golden-angle disc, each from a mip level that
// fills the space between them, so a large blur has no blocks and no rings.
vec3 backdrop(vec2 p, float blur, int taps) {
    vec2 px = 1.0 / u_target.xy;
    if (blur < 0.5) return textureLod(u_backdrop, p * px, 0.0).rgb;
    float lod = max(log2(blur) - (taps > 6 ? 1.2 : 0.6), 0.0);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 12; i++) {
        if (i >= taps) break;
        float r = sqrt((float(i) + 0.5) / float(taps)) * blur, a = float(i) * 2.39996323;
        sum += textureLod(u_backdrop, (p + r * vec2(cos(a), sin(a))) * px, lod).rgb;
    }
    return sum / float(taps);
}

// How far the backdrop shifts at x = 0 (edge) .. 1 (flat top), as a part of
// the depth: the angle of the squircle there, bent by glass of index 1.5, over
// the height of glass that the ray still crosses.
float lens(float t) {
    float x = 1.0 - t, x4 = x * x * x * x;
    float h = sqrt(sqrt(max(1.0 - x4, 0.0)));
    float slope = x * x * x / max(h * h * h, 0.02);
    float s1 = slope / sqrt(1.0 + slope * slope), s2 = s1 / 1.5;
    float bend = tan(asin(min(s1, 0.9999)) - asin(s2));
    return bend * (h * 0.75 + 0.25);
}

// The colour of the glass where it holds liquid. s: the slab.
vec3 filled(vec3 col, vec2 p, vec4 s, float inside, float shine) {
    float u = clamp((p.x - s.x) / s.z, 0.0, 1.0), pi = 3.14159265;
    float wall = min(5.0, s.w * 0.06) * exp(-max(inside, 0.0) / 5.0) * step(p.y, s.y + s.w - 12.0);
    float wave = u_p3.y * cos(pi * u) + u_p3.z * cos(2.0 * pi * u);
    float level = s.y + s.w * (1.0 - u_p3.x);
    float near = level - wave - wall;                                      // the front edge of the surface
    float far = level + wave * 0.6 - wall * 0.6 - min(min(s.z * 0.03, 8.0), s.w * 0.08) * sin(pi * u);   // the back edge
    float top = min(near, far), under = smoothstep(-0.8, 0.8, p.y - near);
    float sheet = smoothstep(-0.8, 0.8, p.y - top) * (1.0 - under);
    // The body: brighter just under the surface, where the light comes in.
    float down = max(p.y - near, 0.0);
    float a = u_liquid.a * (0.34 + 0.66 * exp(-down / 110.0));
    vec3 body = mix(col, u_liquid.rgb, a) + u_liquid.rgb * u_liquid.a * 0.22 * exp(-down / 16.0);
    vec3 lit = mix(u_liquid.rgb, vec3(1.0), 0.35);
    col = mix(col, body, under);
    col = mix(col, lit, sheet * u_liquid.a * 0.9);
    float front = exp(-pow((p.y - near) / 0.9, 2.0)), back = exp(-pow((p.y - far) / 0.8, 2.0));
    return mix(col, lit, clamp((front * 0.75 + back * 0.28) * min(shine, 1.0), 0.0, 1.0));
}

void main() {
    vec2 p = v_pos;
    float merge = u_p0.y, depth = max(u_p0.z, 1.0), refraction = u_p0.w;
    float blur = u_p1.x, dispersion = u_p1.y, shine = u_p1.z, opacity = u_p1.w;
    float amount = u_p2.x, zoom = max(u_p2.y, 0.01), angle = u_p2.z, fade = u_p2.w;

    // Shadow from the merged shape, not drawn under the glass itself.
    vec4 shadow = vec4(0.0);
    if (u_shadow_color.a > 0.0) {
        float sigma = max(u_shadow.z * 0.5, 0.5);
        float ds = field(p - u_shadow.xy, u_shadow.w);
        float a = u_shadow_color.a * (0.5 - 0.5 * erf_approx(ds / (sigma * 1.41421356)));
        shadow = vec4(u_shadow_color.rgb * a, a);
    }

    float d = field(p, 0.0);
    float cover = clamp(0.5 - d, 0.0, 1.0);
    if (cover <= 0.0) {
        o_color = shadow * opacity;
        return;
    }

    // Surface normal (in the screen plane) from the distance field's gradient.
    const float e = 0.75;
    vec2 g = vec2(field(p + vec2(e, 0.0), 0.0) - field(p - vec2(e, 0.0), 0.0),
                  field(p + vec2(0.0, e), 0.0) - field(p - vec2(0.0, e), 0.0));
    vec2 n = dot(g, g) > 1e-8 ? normalize(g) : vec2(0.0);

    // t = 0 at the edge, 1 where the shoulder meets the flat top.
    float t = clamp(-d / depth, 0.0, 1.0);
    float bend = t < 1.0 ? refraction * depth * lens(t) : 0.0;

    // Magnify about the shape's centre, then pull the backdrop inward along
    // the normal. The colours part only where the glass bends the light.
    vec2 c = nearest_centre(p);
    vec2 q = c + (p - c) / zoom;
    float spread = 0.09 * dispersion;
    vec3 col;
    if (bend * spread > 0.35) {
        col.r = backdrop(q - n * bend * (1.0 + spread), blur, 6).r;
        col.g = backdrop(q - n * bend, blur, 6).g;
        col.b = backdrop(q - n * bend * (1.0 - spread), blur, 6).b;
    } else col = backdrop(q - n * bend, blur, 12);

    // Frost scatters light: a soft blur keeps more of the colour behind it.
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = max(mix(vec3(luma), col, 1.12 + 0.25 * smoothstep(4.0, 24.0, blur)), vec3(0.0));
    vec3 behind = col;
    col = mix(col, u_tint.rgb, u_tint.a);
    if (u_p3.x > 0.0) col = filled(col, p, u_shapes[0], -d, shine);

    // The edge: a line about one pixel wide. It is bright where the light
    // comes in (top left) and where it leaves (bottom right).
    float ca = cos(angle), sa = sin(angle);
    vec2 light = normalize(vec2(-0.55, -0.85));
    light = vec2(light.x * ca - light.y * sa, light.x * sa + light.y * ca);   // clockwise on screen (y down)
    float along = dot(n, light);
    float facing = pow(max(along, 0.0), 2.0), away = pow(max(-along, 0.0), 3.0);
    float line = smoothstep(1.7, 0.3, -d);
    float spec = line * (0.07 + 0.42 * facing + 0.24 * away);
    // A faint light inside the glass, just under the lit edge.
    spec += exp(d / max(depth * 0.22, 1.0)) * (0.045 * facing + 0.03 * away);
    // The light takes some colour from what is behind, and it never clips.
    vec3 glow = mix(vec3(1.0), clamp(behind * 1.6 + 0.25, 0.0, 1.0), 0.3);
    col += (glow - col) * clamp(shine * spec, 0.0, 1.0);

    // Glass away from the light is a little darker at its edge: the slab has
    // a thickness, without a second outline.
    float x = 1.0 - t;
    col *= 1.0 - 0.07 * min(refraction, 1.5) * x * x * x * x * (1.0 - facing);

    // Half a step of noise: large dark gradients show no bands.
    col += (fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;

    if (fade > 0.0) {
        vec4 s = u_shapes[0];
        float k = clamp((s.y + s.w - p.y) / fade, 0.0, 1.0);
        amount *= k * k * (3.0 - 2.0 * k);
    }
    vec4 glass = vec4(clamp(col, 0.0, 1.0) * cover, cover) * amount;
    o_color = (glass + shadow * (1.0 - glass.a)) * opacity;
}

#endif
