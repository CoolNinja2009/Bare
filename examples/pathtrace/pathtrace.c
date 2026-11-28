/* pathtrace.c: a path traced room, on the GPU's ray tracing hardware (bare_rt).
 *
 * The room is nine meshes in one BareScene; a pass whose shader includes
 * bare_rt.glsl traces it, one sample a pixel a frame. Path traced: full light
 * transport; ray traced: four shadow rays and mirrors, cheaper. The gold ball
 * orbits by bare_scene_move: only the top level of the scene is rebuilt.
 *
 * One sample is mostly grain. The trace writes bare_denoise's guides (the
 * diffuse and reflected light, how far each travelled, normal, depth, motion,
 * colour) and one call
 * makes a clean picture of them, following surfaces as the camera and the ball
 * move (docs/DENOISER.md).
 *
 *   drag      orbit          wheel     closer, further       D   denoiser on / off
 *   Space     path / ray traced        M   move the ball        H   panel
 *   V         the denoiser's views (history, noise, hit distance, motion, specular)
 *
 * Arguments: `ray` starts ray traced, `ball` with the ball moving, `raw`
 * without the denoiser, `spin` orbiting by itself (for recordings), `ref` the
 * plain running mean of every sample (the true picture, for measuring),
 * `nopanel`, `ballt=T` the ball held where it is at T seconds, `view=N`, `merged` all light as one
 * signal (no separate specular: how phase 2 of docs/DENOISER.md denoised it), `scale=S` traces S of the
 * window's pixels on each axis (0.5 = a quarter of the rays) and lets the denoiser upsample.
 * Built only with -DBARE_RT=ON (it links bare_rt). */
#include "bare.h"
#include "pathtrace_shaders.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MESHES = 9, LIGHT = 5, BALL = 8, MAX_VERTS = 4096 };

typedef struct Camera { float pos[4], right[4], up[4], fwd[4]; } Camera;   /* camera.glsl */

typedef struct Params {   /* trace.glsl */
    Camera cam, prev;
    float frame[4], size[4];
    float light_corner[4], light_u[4], light_v[4];
    float albedo[MESHES][4];
    float emission[MESHES][4];
    float shape[MESHES][4];
} Params;

static const char *const view_names[] = { "denoised", "noisy", "history", "noise left", "hit distance", "motion",
                                             "specular" };

/* Mesh building: positions, indices and (for the spheres) normals. */
typedef struct Mesh { float pos[MAX_VERTS * 3], nrm[MAX_VERTS * 3]; uint32_t idx[MAX_VERTS * 6]; int nv, ni; } Mesh;
static Mesh meshes[MESHES];

static void quad(Mesh *m, const float a[3], const float u[3], const float v[3]) {
    for (int k = 0; k < 4; k++)
        for (int c = 0; c < 3; c++) m->pos[(m->nv + k) * 3 + c] = a[c] + (k & 1 ? u[c] : 0) + (k & 2 ? v[c] : 0);
    const uint32_t q[6] = { 0, 1, 3, 0, 3, 2 };
    for (int k = 0; k < 6; k++) m->idx[m->ni++] = (uint32_t)m->nv + q[k];
    m->nv += 4;
}

static void box(Mesh *m, float sx, float sy, float sz) {   /* centred on x and z, standing on y = 0 */
    float x = sx / 2, z = sz / 2;
    quad(m, (float[]){ -x, 0, z }, (float[]){ sx, 0, 0 }, (float[]){ 0, sy, 0 });
    quad(m, (float[]){ -x, 0, -z }, (float[]){ sx, 0, 0 }, (float[]){ 0, sy, 0 });
    quad(m, (float[]){ -x, 0, -z }, (float[]){ 0, 0, sz }, (float[]){ 0, sy, 0 });
    quad(m, (float[]){ x, 0, -z }, (float[]){ 0, 0, sz }, (float[]){ 0, sy, 0 });
    quad(m, (float[]){ -x, sy, -z }, (float[]){ sx, 0, 0 }, (float[]){ 0, 0, sz });
}

static void sphere(Mesh *m, float r) {   /* centred on the origin, smooth normals */
    enum { SEG = 48, RINGS = 24 };
    for (int j = 0; j <= RINGS; j++)
        for (int i = 0; i <= SEG; i++) {
            float th = (float)j / RINGS * 3.14159265f, ph = (float)i / SEG * 6.2831853f;
            float n[3] = { sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph) };
            for (int c = 0; c < 3; c++) m->nrm[m->nv * 3 + c] = n[c], m->pos[m->nv * 3 + c] = n[c] * r;
            m->nv++;
        }
    for (int j = 0; j < RINGS; j++)
        for (int i = 0; i < SEG; i++) {
            uint32_t a = (uint32_t)(j * (SEG + 1) + i), b = a + SEG + 1;
            const uint32_t t[6] = { a, b, a + 1, a + 1, b, b + 1 };
            for (int k = 0; k < 6; k++) m->idx[m->ni++] = t[k];
        }
}

static void translate(float t[12], float x, float y, float z, float yaw) {
    float c = cosf(yaw), s = sinf(yaw);
    float m[12] = { c, 0, s, x, 0, 1, 0, y, -s, 0, c, z };
    memcpy(t, m, sizeof m);
}

static BareScene build_scene(void) {
    quad(&meshes[0], (float[]){ -1, 0, -1 }, (float[]){ 2, 0, 0 }, (float[]){ 0, 0, 2 });   /* floor */
    quad(&meshes[1], (float[]){ -1, 2, -1 }, (float[]){ 2, 0, 0 }, (float[]){ 0, 0, 2 });   /* ceiling */
    quad(&meshes[2], (float[]){ -1, 0, -1 }, (float[]){ 2, 0, 0 }, (float[]){ 0, 2, 0 });   /* back */
    quad(&meshes[3], (float[]){ -1, 0, -1 }, (float[]){ 0, 0, 2 }, (float[]){ 0, 2, 0 });   /* left, red */
    quad(&meshes[4], (float[]){ 1, 0, -1 }, (float[]){ 0, 0, 2 }, (float[]){ 0, 2, 0 });    /* right, green */
    quad(&meshes[LIGHT], (float[]){ -0.3f, 1.985f, -0.3f }, (float[]){ 0.6f, 0, 0 }, (float[]){ 0, 0, 0.6f });
    box(&meshes[6], 0.55f, 1.15f, 0.55f);
    sphere(&meshes[7], 0.36f);
    sphere(&meshes[BALL], 0.17f);
    BareMesh m[MESHES];
    for (int k = 0; k < MESHES; k++)
        m[k] = (BareMesh){ .positions = meshes[k].pos, .vertex_count = meshes[k].nv, .indices = meshes[k].idx,
                           .index_count = meshes[k].ni, .normals = k >= 7 ? meshes[k].nrm : NULL };
    translate(m[6].transform, -0.38f, 0, -0.3f, 0.33f);
    translate(m[7].transform, 0.4f, 0.36f, 0.25f, 0);
    translate(m[BALL].transform, 0, 0.6f, 0.5f, 0);
    return bare_scene(m, MESHES);
}

static void materials(Params *p) {
    static const float albedo[MESHES][4] = {
        { 0.73f, 0.71f, 0.68f, 3 }, { 0.73f, 0.71f, 0.68f, 0 }, { 0.73f, 0.71f, 0.68f, 0 },
        { 0.63f, 0.065f, 0.05f, 0 }, { 0.14f, 0.45f, 0.091f, 0 }, { 0, 0, 0, 0 },
        { 0.73f, 0.71f, 0.68f, 0 }, { 0.98f, 0.98f, 0.98f, 2 }, { 1.0f, 0.71f, 0.29f, 1 },
    };
    memcpy(p->albedo, albedo, sizeof albedo);
    memset(p->emission, 0, sizeof p->emission);
    p->emission[LIGHT][0] = 17, p->emission[LIGHT][1] = 12, p->emission[LIGHT][2] = 4;
    p->emission[BALL][3] = 0.18f;   /* the ball's roughness */
    p->emission[0][3] = 0.12f;      /* the floor's coat */
    memset(p->shape, 0, sizeof p->shape);
    p->shape[7][0] = 0.36f, p->shape[BALL][0] = 0.17f;   /* radii: reflections in them are close behind */
    float lc[4] = { -0.3f, 1.985f, -0.3f, 0 }, lu[4] = { 0.6f, 0, 0, 0 }, lv[4] = { 0, 0, 0.6f, 0 };
    memcpy(p->light_corner, lc, sizeof lc), memcpy(p->light_u, lu, sizeof lu), memcpy(p->light_v, lv, sizeof lv);
}

/* Orbiting the middle of the room. */
static Camera orbit(float yaw, float pitch, float dist) {
    float fwd[3] = { -sinf(yaw) * cosf(pitch), -sinf(pitch), -cosf(yaw) * cosf(pitch) };
    float right[3] = { cosf(yaw), 0, -sinf(yaw) };
    Camera c = { { -fwd[0] * dist, 1 - fwd[1] * dist, -fwd[2] * dist, tanf(0.5f * 0.75f) },
                 { right[0], right[1], right[2], 0 },
                 { right[1] * fwd[2] - right[2] * fwd[1], right[2] * fwd[0] - right[0] * fwd[2],
                   right[0] * fwd[1] - right[1] * fwd[0], 0 },
                 { fwd[0], fwd[1], fwd[2], 0 } };
    return c;
}

static void panel_ui(bool rt, bool *ray_mode, bool *denoise, bool *move_ball, int frames, float fps, int view) {
    bare_column(.position = BARE_ABSOLUTE, .x = 18, .y = 18, .width = 430, .padding = 18, .gap = 10, .radius = 20,
                .glass = BARE_GLASS_FROSTED, .color = BARE_RGBA(16, 16, 22, 110), .border = 1,
                .border_color = BARE_RGBA(255, 255, 255, 30), .text_color = BARE_RGBA(240, 240, 245, 255)) {
        bare_row(.width = BARE_GROW, .align = BARE_CENTER) {
            bare_text(*ray_mode ? "Ray traced" : "Path traced", .size = 17, .weight = BARE_SEMIBOLD);
            bare_box(.width = BARE_GROW);
            bare_textf("%.0f fps", (double)fps);
        }
        if (!rt) {
            bare_text("This GPU can't trace rays (it needs Vulkan ray queries).", .size = 13);
        } else {
            const char *what = *ray_mode ? "shadow rays, mirrors, glass" : "light bouncing up to 8 times";
            bare_textf("%s \xC2\xB7 1 sample a pixel \xC2\xB7 %s%s", what, *denoise ? view_names[view] : "noisy",
                       frames > 1 && *denoise && view == 0 ? (frames < 64 ? ", settling" : ", settled") : "");
            bare_row(.gap = 14, .align = BARE_CENTER) {
                if (bare_button(*ray_mode ? "Path trace" : "Ray trace").clicked) *ray_mode = !*ray_mode;
                bare_checkbox("Denoise", denoise);
                bare_checkbox("Move the ball", move_ball);
            }
        }
        bare_text("drag orbit \xC2\xB7 wheel zoom \xC2\xB7 Space mode \xC2\xB7 D denoise \xC2\xB7 V view \xC2\xB7 M ball "
                  "\xC2\xB7 H panel", .size = 11.5f, .color = BARE_RGBA(220, 220, 230, 160));
    }
}

static void place_ball(BareScene scene, float t) {
    float tr[12];
    translate(tr, 0.62f * sinf(t * 0.9f), 0.6f + 0.25f * sinf(t * 1.7f), 0.35f * cosf(t * 0.9f), 0);
    bare_scene_move(scene, BALL, tr);
}

int main(int argc, char **argv) {
    bool ray_mode = false, move_ball = false, merged = false, denoise = true, spin = false, reference = false, panel = true;
    float ball_at = -1, trace_scale = 1;
    int view = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "ray")) ray_mode = true;
        if (!strcmp(argv[i], "ball")) move_ball = true;
        if (!strcmp(argv[i], "raw")) denoise = false;
        if (!strcmp(argv[i], "spin")) spin = true;
        if (!strcmp(argv[i], "ref")) reference = true;
        if (!strcmp(argv[i], "nopanel")) panel = false;
        if (!strncmp(argv[i], "ballt=", 6)) ball_at = (float)atof(argv[i] + 6);
        if (!strncmp(argv[i], "view=", 5)) view = abs(atoi(argv[i] + 5)) % 7;
        if (!strcmp(argv[i], "merged")) merged = true;
        if (!strncmp(argv[i], "scale=", 6)) trace_scale = fmaxf(0.25f, fminf(1, (float)atof(argv[i] + 6)));
    }
    if (!bare_window(1280, 800, "Bare: path tracing")) return 1;
    bool rt = bare_ray_tracing();
    BareScene scene = rt ? build_scene() : 0;
    if (scene && ball_at >= 0) place_ball(scene, ball_at);
    BareShader trace = bare_shader(&trace_shader), show = bare_shader(&show_shader);
    BareShader mean = bare_shader(&reference_shader);
    BareDenoiseGuides g = { 0 };
    BareImage display = 0, ref[2] = { 0, 0 };
    BareImage blue = bare_blue_noise();
    int cw = 0, ch = 0, frames = 0;
    unsigned frame_no = 0;
    float yaw = 0, pitch = 0.08f, dist = 3.9f, fps = 60;
    bool forget = true;
    BareVec2 last_mouse = bare_mouse();
    Params p;
    memset(&p, 0, sizeof p);
    materials(&p);
    Camera prev_cam = orbit(yaw, pitch, dist);

    while (bare_frame()) {
        BareVec2 win = bare_window_size();
        float scale = bare_pixel_scale();
        int w = (int)lroundf(win.x * scale), h = (int)lroundf(win.y * scale);
        if (w < 1 || h < 1) continue;
        int tw = (int)lroundf((float)w * trace_scale), th = (int)lroundf((float)h * trace_scale);
        if (w != cw || h != ch) {
            bare_denoise_guides(&g, tw, th);
            if (display) bare_image_free(display), bare_image_free(ref[0]), bare_image_free(ref[1]);
            display = bare_canvas(.width = w, .height = h, .nearest = true);
            ref[0] = bare_canvas(.width = tw, .height = th, .format = BARE_RGBA32F, .nearest = true);
            ref[1] = bare_canvas(.width = tw, .height = th, .format = BARE_RGBA32F, .nearest = true);
            cw = w, ch = h, forget = true;
        }
        float dt = fminf(bare_dt(), 0.1f);
        if (dt > 0) fps += (1 / fmaxf(dt, 1e-4f) - fps) * 0.05f;

        BareState box = { 0 };
        bool was_ray = ray_mode;
        bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
            box = bare_box(.width = BARE_GROW, .height = BARE_GROW, .image = display, .color = BARE_RGB(8, 8, 10),
                           .cursor = BARE_CURSOR_MOVE);
            if (panel) panel_ui(rt, &ray_mode, &denoise, &move_ball, frames, fps, view);
        }
        if (bare_key_pressed(BARE_KEY_H)) panel = !panel;
        if (bare_key_pressed(BARE_KEY_SPACE)) ray_mode = !ray_mode;
        if (bare_key_pressed(BARE_KEY_M)) move_ball = !move_ball;
        if (bare_key_pressed(BARE_KEY_D)) denoise = !denoise;
        if (bare_key_pressed(BARE_KEY_V)) view = (view + 1) % 7;
        if (ray_mode != was_ray) forget = true;   /* all the light changed at once: a cut */
        BareVec2 m = bare_mouse(), wheel = bare_wheel();
        if (box.pressed && (m.x != last_mouse.x || m.y != last_mouse.y)) {
            yaw -= (m.x - last_mouse.x) * 0.005f;
            pitch = fmaxf(-0.6f, fminf(0.9f, pitch + (m.y - last_mouse.y) * 0.005f));
        }
        last_mouse = m;
        if (wheel.y != 0) dist = fmaxf(1.5f, fminf(8, dist * powf(1.1f, wheel.y / 100)));
        if (spin) yaw = 0.3f * sinf((float)bare_time() * 0.6f);
        if (!rt) continue;

        if (move_ball) place_ball(scene, (float)bare_time());
        Camera cam = orbit(yaw, pitch, dist);
        bool still = !memcmp(&cam, &prev_cam, sizeof cam) && !move_ball;
        frames = still && !forget ? frames + 1 : 1;

        p.cam = cam, p.prev = forget ? cam : prev_cam;
        p.frame[0] = (float)(frame_no & 0xffffff), p.frame[1] = ray_mode ? 1.f : 0.f, p.frame[2] = 8;
        p.frame[3] = merged ? 1.f : 0.f;
        BareVec2 jitter = bare_denoise_jitter(frame_no);
        bool upsample = tw != w || th != h;
        p.size[0] = (float)tw, p.size[1] = (float)th;
        p.size[2] = upsample ? jitter.x : -2, p.size[3] = upsample ? jitter.y : 0;
        bare_pass(BARE_DENOISE_TARGETS(g), .shader = trace, .inputs = { blue }, .scene = scene, BARE_PARAMS(p));

        BareImage shown;
        if (reference) {   /* the running mean of every frame since the camera last moved */
            float count[4] = { (float)frames, 0, 0, 0 };
            int k = frames & 1;
            bare_pass(.target = ref[k], .shader = mean, .inputs = { g.diffuse, g.specular, g.albedo, g.emission, ref[1 - k] },
                      BARE_PARAMS(count));
            shown = ref[k];
        } else {
            shown = bare_denoise(.guides = g, .reset = forget, .width = w, .height = h,
                                 .jitter = { upsample ? jitter.x : 0, upsample ? jitter.y : 0 },
                                 .view = denoise ? (BareDenoiseView)view : BARE_DENOISE_NOISY);
        }
        float look[4] = { 1.0f, denoise && view >= 2 && view != BARE_DENOISE_SPECULAR && !reference ? 1.f : 0.f, 0, 0 };
        if (shown) bare_pass(.target = display, .shader = show, .inputs = { shown }, BARE_PARAMS(look));
        prev_cam = cam, forget = false, frame_no++;
        bare_continuous(ray_mode || move_ball || spin || frames < (reference ? 1 << 20 : 256));   /* idle once settled */
    }
    bare_quit();
}
