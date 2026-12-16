/* pathtrace.c: a path traced room, on the GPU's ray tracing hardware (bare_rt).
 *
 * The room is thirteen meshes in one BareScene (seeded rooms add plants and a head of hair); a pass whose shader includes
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
 * Training data (dataset.c, neural/make_dataset.py): `seed=S` a seeded variation of the room on a scripted camera
 * path, `dump=DIR` writes `frames=N` frames of it (the guides and bare_denoise's picture; with `ref`, each frame's
 * mean of `spp=N` samples) and quits, `size=WxH` the window.
 * Built only with -DBARE_RT=ON (it links bare_rt). */
#include "pathtrace.h"
#include "pathtrace_shaders.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const view_names[] = { "denoised", "noisy", "history", "noise left", "hit distance", "motion",
                                             "specular" };

void pt_translate(float t[12], float x, float y, float z, float yaw) {
    float c = cosf(yaw), s = sinf(yaw);
    float m[12] = { c, 0, s, x, 0, 1, 0, y, -s, 0, c, z };
    memcpy(t, m, sizeof m);
}

void pt_transform(float t[12], float x, float y, float z, float yaw, float pitch, float roll) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    /* Ry * Rx * Rz */
    float m[12] = { cy * cr + sy * sp * sr, -cy * sr + sy * sp * cr, sy * cp, x,
                    cp * sr,                cp * cr,                 -sp,     y,
                    -sy * cr + cy * sp * sr, sy * sr + cy * sp * cr, cy * cp, z };
    memcpy(t, m, sizeof m);
}

void pt_hide(BareScene scene, int mesh) {
    float t[12];
    pt_translate(t, 0, PT_HIDDEN_Y, 0, 0);
    bare_scene_move(scene, mesh, t);
}

/* The room; the plants and the head (seed's styles) wait below it until a shot places them. */
static BareScene build_scene(int seed) {
    static Mesh meshes[MESHES];
    mesh_quad(&meshes[0], (float[]){ -1, 0, -1 }, (float[]){ 2, 0, 0 }, (float[]){ 0, 0, 2 });   /* floor */
    mesh_quad(&meshes[1], (float[]){ -1, 2, -1 }, (float[]){ 2, 0, 0 }, (float[]){ 0, 0, 2 });   /* ceiling */
    mesh_quad(&meshes[2], (float[]){ -1, 0, -1 }, (float[]){ 2, 0, 0 }, (float[]){ 0, 2, 0 });   /* back */
    mesh_quad(&meshes[3], (float[]){ -1, 0, -1 }, (float[]){ 0, 0, 2 }, (float[]){ 0, 2, 0 });   /* left, red */
    mesh_quad(&meshes[4], (float[]){ 1, 0, -1 }, (float[]){ 0, 0, 2 }, (float[]){ 0, 2, 0 });    /* right, green */
    mesh_quad(&meshes[LIGHT], (float[]){ -0.3f, 1.985f, -0.3f }, (float[]){ 0.6f, 0, 0 }, (float[]){ 0, 0, 0.6f });
    mesh_box(&meshes[BOX], 0.55f, 1.15f, 0.55f);
    mesh_sphere(&meshes[SPHERE], 0.36f);
    mesh_sphere(&meshes[BALL], 0.17f);
    prop_plant(&meshes[PLANT], seed * 2);
    prop_plant(&meshes[PLANT2], seed * 2 + 1);
    prop_hair(&meshes[HEAD], &meshes[HAIR], seed, PT_HEAD_RADIUS);
    BareMesh m[MESHES];
    for (int k = 0; k < MESHES; k++)
        m[k] = (BareMesh){ .positions = meshes[k].pos, .vertex_count = meshes[k].nv, .indices = meshes[k].idx,
                           .index_count = meshes[k].ni, .normals = k >= SPHERE ? meshes[k].nrm : NULL };
    pt_translate(m[BOX].transform, -0.38f, 0, -0.3f, 0.33f);
    pt_translate(m[SPHERE].transform, 0.4f, 0.36f, 0.25f, 0);
    pt_translate(m[BALL].transform, 0, 0.6f, 0.5f, 0);
    for (int k = PLANT; k <= HAIR; k++) pt_translate(m[k].transform, 0, PT_HIDDEN_Y, 0, 0);
    BareScene scene = bare_scene(m, MESHES);   /* copied */
    for (int k = 0; k < MESHES; k++) mesh_free(&meshes[k]);
    return scene;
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
Camera pt_orbit(float yaw, float pitch, float dist) {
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

void pt_place_ball(BareScene scene, float t) {
    float tr[12];
    pt_translate(tr, 0.62f * sinf(t * 0.9f), 0.6f + 0.25f * sinf(t * 1.7f), 0.35f * cosf(t * 0.9f), 0);
    bare_scene_move(scene, BALL, tr);
}

int main(int argc, char **argv) {
    bool ray_mode = false, move_ball = false, merged = false, denoise = true, spin = false, reference = false, panel = true;
    float ball_at = -1, trace_scale = 1;
    int view = 0, seed = -1, dump_frames = 32, spp = 256, win_w = 1280, win_h = 800;
    const char *dump_dir = NULL;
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
        if (!strncmp(argv[i], "seed=", 5)) seed = abs(atoi(argv[i] + 5));
        if (!strncmp(argv[i], "dump=", 5)) dump_dir = argv[i] + 5;
        if (!strncmp(argv[i], "frames=", 7)) dump_frames = abs(atoi(argv[i] + 7));
        if (!strncmp(argv[i], "spp=", 4)) spp = abs(atoi(argv[i] + 4));
        if (!strncmp(argv[i], "size=", 5)) sscanf(argv[i] + 5, "%dx%d", &win_w, &win_h);
    }
    if (dump_dir && seed < 0) seed = 0;
    if (spp < 1) spp = 1;
    if (!bare_window(win_w, win_h, "Bare: path tracing")) return 1;
    bool rt = bare_ray_tracing();
    if (dump_dir && !rt) {
        fprintf(stderr, "pathtrace: dump needs a GPU that traces rays\n");
        bare_quit();
        return 1;
    }
    BareScene scene = rt ? build_scene(seed < 0 ? 0 : seed) : 0;
    if (scene && ball_at >= 0) pt_place_ball(scene, ball_at);
    /* seed=S: a seeded variation of the room on a scripted camera path (dataset.c); dump=DIR writes
     * `frames` frames of it: the guides and bare_denoise's picture, or with `ref` the mean of `spp`
     * samples of each frame. The shot's clock is the frame number / 60, whatever the real one says. */
    bool seeded = seed >= 0 && scene, ref_dump = dump_dir && reference;
    Shot shot;
    int shot_frame = 0, sub = 0;   /* the frame being dumped; with ref, the sample within it */
    if (seeded) panel = false;
    if (dump_dir) dump_open(dump_dir, seed, ref_dump ? spp : 1, win_w, win_h);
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
    if (seeded) shot_make(&shot, seed, &p, scene);
    Camera prev_cam = seeded ? shot_camera(&shot, 0) : pt_orbit(yaw, pitch, dist);

    while (bare_frame()) {
        if (dump_dir && shot_frame >= dump_frames) break;   /* the last frame's reads arrived in bare_frame */
        BareVec2 win = bare_window_size();
        float scale = bare_pixel_scale();
        int w = (int)lroundf(win.x * scale), h = (int)lroundf(win.y * scale);
        if (dump_dir) w = win_w, h = win_h;   /* the dump keeps its size whatever happens to the window */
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

        float shot_t = dump_dir ? (float)shot_frame / 60.0f : (float)bare_time();
        if (seeded) shot_animate(&shot, scene, shot_t);
        else if (move_ball) pt_place_ball(scene, (float)bare_time());
        Camera cam = seeded ? shot_camera(&shot, shot_t) : pt_orbit(yaw, pitch, dist);
        bool still = !memcmp(&cam, &prev_cam, sizeof cam) && !move_ball && !seeded;
        frames = still && !forget ? frames + 1 : 1;
        BareImage shown = 0;
        BareVec2 jitter = { 0, 0 };
        bool upsample = tw != w || th != h;
        /* A reference takes many samples a presented frame: presenting has a floor of a few ms here. */
        int samples = ref_dump ? (spp - sub < 32 ? spp - sub : 32) : 1;
        for (int s = 0; s < samples; s++) {
            if (ref_dump) forget = sub == 0, frames = sub + 1;   /* each frame's mean starts afresh */
            p.cam = cam, p.prev = forget ? cam : prev_cam;
            p.frame[0] = (float)(frame_no & 0xffffff), p.frame[1] = ray_mode ? 1.f : 0.f, p.frame[2] = 8;
            p.frame[3] = merged ? 1.f : 0.f;
            jitter = bare_denoise_jitter(frame_no);
            p.size[0] = (float)tw, p.size[1] = (float)th;
            p.size[2] = upsample ? jitter.x : -2, p.size[3] = upsample ? jitter.y : 0;
            bare_pass(BARE_DENOISE_TARGETS(g), .shader = trace, .inputs = { blue }, .scene = scene, BARE_PARAMS(p));
            if (reference) {   /* the running mean of every frame since the camera last moved */
                float count[4] = { (float)frames, 0, 0, 0 };
                int k = frames & 1;
                bare_pass(.target = ref[k], .shader = mean,
                          .inputs = { g.diffuse, g.specular, g.albedo, g.emission, ref[1 - k] }, BARE_PARAMS(count));
                shown = ref[k];
            }
            if (ref_dump) sub++;
            if (s + 1 < samples) frame_no++;
        }
        if (!reference)
            shown = bare_denoise(.guides = g, .reset = forget, .width = w, .height = h,
                                 .jitter = { upsample ? jitter.x : 0, upsample ? jitter.y : 0 },
                                 .view = denoise ? (BareDenoiseView)view : BARE_DENOISE_NOISY);
        float look[4] = { 1.0f, denoise && view >= 2 && view != BARE_DENOISE_SPECULAR && !reference ? 1.f : 0.f, 0, 0 };
        if (shown) bare_pass(.target = display, .shader = show, .inputs = { shown }, BARE_PARAMS(look));
        if (dump_dir && ref_dump) {
            if (sub == spp) {
                dump_read(shown, "reference", shot_frame);
                dump_frame_info(shot_frame, shot_t, &p);
                sub = 0, shot_frame++;
            }
        } else if (dump_dir) {
            static const char *const names[7] = { "diffuse", "specular", "surface", "depth_motion", "albedo",
                                                  "emission", "reflection_motion" };
            const BareImage *guide = &g.diffuse;
            for (int k = 0; k < 7; k++) dump_read(guide[k], names[k], shot_frame);
            if (shown) dump_read(shown, "bare_denoise", shot_frame);
            dump_frame_info(shot_frame, shot_t, &p);
            shot_frame++;
        }
        prev_cam = cam, forget = false, frame_no++;
        bare_continuous(dump_dir || seeded || ray_mode || move_ball || spin || frames < (reference ? 1 << 20 : 256));   /* idle once settled */
    }
    if (dump_dir && !dump_close()) {
        fprintf(stderr, "pathtrace: the dump in %s is incomplete\n", dump_dir);
        bare_quit();
        return 1;
    }
    bare_quit();
}
