/* lasttrain.c: Last Train · 01:17 AM. A night train stopped somewhere under
 * Tokyo, seen through a MiniDV camcorder, that you can walk around in. After
 * Teddy's three.js short (x.com/teddyaisi, 2026-11-27); built only from boxes,
 * cylinders, tori and quads made in C and lit by Bare canvases.
 *
 *   W A S D        walk (Shift: hurry)
 *   drag           look around (arrow keys too)
 *   wheel          zoom (the camcorder's W-T rocker)
 *   E              the doors: the display changes, the doors open (and close)
 *   F              fly (no walls), Space / Ctrl up and down while flying
 *   H              hide or show the camcorder's display
 *   drop a file    any song or sound: it plays, looping (also: lasttrain sound=path)
 *
 * The car's 48 fluorescent tubes are line lights (diffuse in closed form, the
 * shine from the point on the tube nearest the reflected ray), the lamps are
 * point lights whose glow in the fog is integrated in closed form too, and the
 * beam from the skylight is marched, with the hanging car's shadow in it.
 * Per frame: four draws of instanced shapes into colour + normals + depth, a
 * copy with distances into a mipmapped canvas, a compose pass (ambient
 * occlusion, reflections traced through the picture, haze, mist, glows, the
 * beam), glass, falling water, rain, bloom, and the camcorder's lens and grain.
 *
 * Arguments (for captures with BARE_FIXED_DT): cam=x,y,z,yaw,pitch (degrees)
 *   open=1 (doors open) fly=1 hud=0 fov=62 scale=1 (render scale) time=0 sound=path */
#include "bare.h"
#include "lasttrain_shaders.h"
#include "lt_scene.h"
#include "lt_signs.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI_F 3.14159265f
#define EYE 1.42f
enum { BLOOM_LEVELS = 6, RAIN = 30000 };

static struct {
    float fov, scale, time, debug[4];
    bool hud, fly, open;
    const char *sound;
} cfg = { .fov = 62, .scale = 1, .hud = true };

static struct {
    float x, y, z, yaw, pitch;   /* yaw 0 looks along +x; positive pitch looks up */
    float vx, vz, vy, bob, zoom; /* zoom 0 (wide) .. 1 (tele) */
} cam = { 0, EYE, 8.6f, -PI_F / 2, 0.0f, 0, 0, 0, 0, 0 };

/* "1,2.5,3" into up to n floats; missing ones are left as they were */
static void parse_floats(const char *v, float *out, int n) {
    for (int i = 0; i < n && *v; i++) {
        char *end;
        float f = strtof(v, &end);
        if (end != v) out[i] = f;
        v = *end == ',' ? end + 1 : end;
    }
}

static void parse_args(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        const char *eq = strchr(argv[i], '=');
        if (!eq) continue;
        size_t n = (size_t)(eq - argv[i]);
        const char *v = eq + 1;
        float f = (float)atof(v);
        if (!strncmp(argv[i], "fov", n)) cfg.fov = f;
        else if (!strncmp(argv[i], "scale", n)) cfg.scale = fminf(fmaxf(f, 0.25f), 2);
        else if (!strncmp(argv[i], "time", n)) cfg.time = f;
        else if (!strncmp(argv[i], "hud", n)) cfg.hud = f != 0;
        else if (!strncmp(argv[i], "fly", n)) cfg.fly = f != 0;
        else if (!strncmp(argv[i], "open", n)) cfg.open = f != 0;
        else if (!strncmp(argv[i], "sound", n)) cfg.sound = v;
        else if (!strncmp(argv[i], "debug", n)) parse_floats(v, cfg.debug, 3);
        else if (!strncmp(argv[i], "cam", n)) {
            float c[5] = { cam.x, cam.y, cam.z, cam.yaw * 180 / PI_F, cam.pitch * 180 / PI_F };
            parse_floats(v, c, 5);
            cam.x = c[0], cam.y = c[1], cam.z = c[2], cam.yaw = c[3] * PI_F / 180, cam.pitch = c[4] * PI_F / 180;
        }
    }
}

/* ---- GPU ------------------------------------------------------------------------ */

typedef struct Frame {
    float cam[4], right[4], up[4], fwd[4], res[4], state[4], shape[4], beam[4], beam_col[4];
    float hang0[4], hang1[4], hang2[4], hang_size[4], counts[4], debug[4];
    float lp[MAX_LIGHTS][4], lc[MAX_LIGHTS][4], ld[MAX_LIGHTS][4];
} Frame;
typedef struct PostParams { float res[4], look[4], lens[4]; } PostParams;

static struct { BareShader geo, copy, ao, compose, glass, rain, stream, down, up, final; } fx;
static BareImage atlas, scene, gbuf, depth, mip, aomap, hdr, display, bloom[BLOOM_LEVELS];
static int bloom_w[BLOOM_LEVELS], bloom_h[BLOOM_LEVELS], bloom_count, width, height;

static void make_screen(int w, int h) {
    BareImage old[] = { scene, gbuf, depth, mip, aomap, hdr, display };
    for (int i = 0; i < 7; i++) if (old[i]) bare_image_free(old[i]);
    for (int i = 0; i < bloom_count; i++) bare_image_free(bloom[i]);
    scene = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F);
    gbuf = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .nearest = true);
    depth = bare_canvas(.width = w, .height = h, .format = BARE_DEPTH);
    mip = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F, .mipmaps = true);
    aomap = bare_canvas(.width = w, .height = h, .format = BARE_R16F);
    hdr = bare_canvas(.width = w, .height = h, .format = BARE_RGBA16F);
    display = bare_canvas(.width = w, .height = h);
    bloom_count = 0;
    for (int i = 0; i < BLOOM_LEVELS; i++) {
        int lw = w >> (i + 1), lh = h >> (i + 1);
        if (lw < 2 || lh < 2) break;
        bloom[i] = bare_canvas(.width = lw, .height = lh, .format = BARE_RGBA16F);
        bloom_w[i] = lw, bloom_h[i] = lh;
        bloom_count++;
    }
    width = w, height = h;
}

static void render(Frame *f, float t, int frame_no, float exposure, float glitch, float grain) {
    static const float SHAPE[4][3] = { { 0, 0, 0 }, { 1, 16, 0 }, { 2, 24, 8 }, { 3, 0, 0 } };
    static const int VERTS[4] = { 36, 16 * 12, 24 * 8 * 6, 6 };
    bool first = true;
    for (int s = SH_BOX; s <= SH_QUAD; s++) {
        if (!lists[s].n) continue;
        f->shape[0] = SHAPE[s][0], f->shape[1] = SHAPE[s][1], f->shape[2] = SHAPE[s][2];
        bare_draw(.target = scene, .extra_targets = { gbuf }, .depth = depth, .shader = fx.geo, .inputs = { atlas },
                  .clear = first, .clear_color = { 0, 0, 0, 0 }, .clear_depth = first, .depth_clear = BARE_ZERO,
                  .depth_test = BARE_DEPTH_GREATER, .vertex_count = VERTS[s],
                  .instances = lists[s].v, .instance_size = (int)sizeof(Inst), .instance_count = lists[s].n,
                  BARE_PARAMS(*f));
        first = false;
    }
    bare_pass(.target = mip, .shader = fx.copy, .inputs = { scene, depth }, BARE_PARAMS(*f));
    bare_pass(.target = aomap, .shader = fx.ao, .inputs = { gbuf, depth }, BARE_PARAMS(*f));
    bare_pass(.target = hdr, .shader = fx.compose, .inputs = { mip, gbuf, aomap, depth }, BARE_PARAMS(*f));
    if (lists[SH_GLASS].n)
        bare_draw(.target = hdr, .depth = depth, .depth_read_only = true, .depth_test = BARE_DEPTH_GREATER,
                  .shader = fx.glass, .inputs = { mip }, .blend = BARE_BLEND_OVER, .vertex_count = 6,
                  .instances = lists[SH_GLASS].v, .instance_size = (int)sizeof(Inst), .instance_count = lists[SH_GLASS].n,
                  BARE_PARAMS(*f));
    bare_draw(.target = hdr, .depth = depth, .depth_read_only = true, .depth_test = BARE_DEPTH_GREATER,
              .shader = fx.stream, .blend = BARE_BLEND_ADD, .vertex_count = 6, BARE_INSTANCES(streams, stream_count),
              BARE_PARAMS(*f));
    bare_draw(.target = hdr, .depth = depth, .depth_read_only = true, .depth_test = BARE_DEPTH_GREATER,
              .shader = fx.rain, .blend = BARE_BLEND_ADD, .vertex_count = 6, .instance_count = RAIN, BARE_PARAMS(*f));

    BareImage src = hdr;
    int sw = width, sh = height;
    for (int i = 0; i < bloom_count; i++) {
        float texel[2] = { 1.0f / (float)sw, 1.0f / (float)sh };
        bare_pass(.target = bloom[i], .shader = fx.down, .inputs = { src }, BARE_PARAMS(texel));
        src = bloom[i], sw = bloom_w[i], sh = bloom_h[i];
    }
    for (int i = bloom_count - 1; i > 0; i--) {
        float texel[2] = { 1.0f / (float)bloom_w[i], 1.0f / (float)bloom_h[i] };
        bare_pass(.target = bloom[i - 1], .shader = fx.up, .inputs = { bloom[i] }, .blend = BARE_BLEND_ADD, BARE_PARAMS(texel));
    }
    float barrel = 0.09f * (1 - cam.zoom);
    PostParams pp = { { (float)width, (float)height, 1.0f / (float)width, 1.0f / (float)height },
                      { exposure, t, (float)frame_no, glitch }, { barrel, 0.004f, 0.55f, grain } };
    bare_pass(.target = display, .shader = fx.final, .inputs = { hdr, bloom_count ? bloom[0] : hdr }, BARE_PARAMS(pp));
}

/* ---- walking --------------------------------------------------------------------- */

static bool can_stand(float x, float z, float open) {
    for (int i = 0; i < area_count; i++) {
        Area *a = &areas[i];
        if (a->needs_doors && open < 0.95f) continue;
        if (x >= a->x0 && x <= a->x1 && z >= a->z0 && z <= a->z1) return true;
    }
    return false;
}

static void move(float dt, BareState view, BareVec2 *last_mouse, float open) {
    BareVec2 m = bare_mouse();
    float sens = 0.0038f * (1 - 0.7f * cam.zoom);
    if (view.pressed) {
        cam.yaw += (m.x - last_mouse->x) * sens;
        cam.pitch -= (m.y - last_mouse->y) * sens;
    }
    *last_mouse = m;
    float turn = 1.4f * dt;
    if (bare_key_down(BARE_KEY_LEFT)) cam.yaw -= turn;
    if (bare_key_down(BARE_KEY_RIGHT)) cam.yaw += turn;
    if (bare_key_down(BARE_KEY_UP)) cam.pitch += turn;
    if (bare_key_down(BARE_KEY_DOWN)) cam.pitch -= turn;
    cam.pitch = fminf(fmaxf(cam.pitch, -1.45f), 1.45f);
    float wheel = bare_wheel().y;
    if (wheel != 0 && view.hovered) cam.zoom = fminf(fmaxf(cam.zoom - wheel / 1000.0f, 0), 1);

    float cy = cosf(cam.yaw), sy = sinf(cam.yaw);
    float ws = (float)bare_key_down(BARE_KEY_W) - (float)bare_key_down(BARE_KEY_S);
    float ad = (float)bare_key_down(BARE_KEY_D) - (float)bare_key_down(BARE_KEY_A);
    float speed = (bare_key_down(BARE_KEY_SHIFT) ? 3.2f : 1.4f) * (cfg.fly ? 3.0f : 1.0f);
    float tx, tz, ty = 0;
    if (cfg.fly) {
        float cp = cosf(cam.pitch), sp = sinf(cam.pitch);
        tx = (cy * cp * ws - sy * ad) * speed, tz = (sy * cp * ws + cy * ad) * speed;
        ty = (sp * ws + (float)bare_key_down(BARE_KEY_SPACE) - (float)bare_key_down(BARE_KEY_CTRL)) * speed;
    } else {
        tx = (cy * ws - sy * ad) * speed, tz = (sy * ws + cy * ad) * speed;
    }
    float k = 1 - expf(-dt * 7);
    cam.vx += (tx - cam.vx) * k, cam.vz += (tz - cam.vz) * k, cam.vy += (ty - cam.vy) * k;
    float nx = cam.x + cam.vx * dt, nz = cam.z + cam.vz * dt;
    if (cfg.fly) {
        cam.x = nx, cam.z = nz, cam.y += cam.vy * dt;
    } else {
        if (can_stand(nx, cam.z, open)) cam.x = nx; else cam.vx = 0;
        if (can_stand(cam.x, nz, open)) cam.z = nz; else cam.vz = 0;
        float sp = sqrtf(cam.vx * cam.vx + cam.vz * cam.vz);
        cam.bob += dt * sp * 5.5f;
        float floor_y = cam.x > CAR_OUT ? PLAT_TOP : 0;
        cam.y += (floor_y + EYE - cam.y) * (1 - expf(-dt * 10));
    }
}

/* ---- sound -------------------------------------------------------------------------- */

static float frand(void) { return (float)rand() / (float)RAND_MAX * 2 - 1; }

static BareSound synth_chime(void) {   /* two soft bell tones, the doors' warning */
    enum { RATE = 48000, LEN = RATE * 2 };
    static float s[LEN];
    for (int i = 0; i < LEN; i++) {
        float t = (float)i / RATE, v = 0;
        float f[2] = { 932.3f, 739.99f };
        for (int n = 0; n < 2; n++) {
            float tn = t - 0.55f * (float)n;
            if (tn < 0) continue;
            float env = expf(-tn * 3.2f) * fminf(tn * 200, 1);
            v += env * (sinf(2 * PI_F * f[n] * tn) + 0.35f * sinf(2 * PI_F * f[n] * 2.76f * tn) * expf(-tn * 6));
        }
        s[i] = v * 0.22f;
    }
    return bare_sound(s, LEN, 1, RATE);
}
static BareSound synth_doors(void) {   /* a pneumatic hiss and a thud */
    enum { RATE = 48000, LEN = RATE * 2 };
    static float s[LEN];
    float lp = 0, lp2 = 0;
    for (int i = 0; i < LEN; i++) {
        float t = (float)i / RATE;
        float hiss = frand() * expf(-t * 2.2f) * fminf(t * 30, 1);
        lp += (hiss - lp) * 0.35f;
        lp2 += (lp - lp2) * 0.5f;
        float thud = t > 1.7f ? sinf(2 * PI_F * 70 * (t - 1.7f)) * expf(-(t - 1.7f) * 22) : 0;
        s[i] = (lp - lp2) * 0.9f + thud * 0.5f + lp2 * 0.15f;
    }
    return bare_sound(s, LEN, 1, RATE);
}
static BareSound synth_rain(void) {   /* a loop of distant rain and near drips */
    enum { RATE = 48000, LEN = RATE * 6 };
    static float s[LEN];
    float lp = 0, hp = 0;
    for (int i = 0; i < LEN; i++) {
        float n = frand();
        lp += (n - lp) * 0.08f;
        hp = n - lp;
        s[i] = lp * 0.35f + hp * 0.05f;
    }
    for (int k = 0; k < 90; k++) {   /* drips: short pitched plinks */
        int at = rand() % (LEN - RATE / 4);
        float f = 900 + 1600 * (float)rand() / RAND_MAX, a = 0.05f + 0.15f * (float)rand() / RAND_MAX;
        for (int i = 0; i < RATE / 4; i++) {
            float t = (float)i / RATE;
            s[at + i] += a * sinf(2 * PI_F * f * t * (1 + t * 3)) * expf(-t * 40);
        }
    }
    for (int i = 0; i < RATE / 10; i++) {   /* the loop's seam: crossfade its ends */
        float a = (float)i / (RATE / 10);
        s[i] = s[i] * a + s[LEN - RATE / 10 + i] * (1 - a);
    }
    return bare_sound(s, LEN - RATE / 10, 1, RATE);
}

/* ---- the camcorder's display ------------------------------------------------------- */

static void hud(float k, double clock, const char *mode, BareColor mode_color, int battery) {
    BareFont fnt = font_jp;
    BareColor white = BARE_RGBA(240, 240, 236, 235);
    BareShadow sh = { 0, 1 * k, 2 * k, 0, BARE_RGBA(0, 0, 0, 120) };
    float sz = 15.5f * k, m = 30 * k;
    int secs = (int)clock, frames = (int)((clock - secs) * 30);
    bare_column(.position = BARE_ABSOLUTE, .x = m, .y = 18 * k, .gap = 3 * k, .text_color = white) {
        bare_row(.gap = 6 * k, .align = BARE_CENTER) {
            bare_box(.width = 8 * k, .height = 8 * k, .radius = 4 * k, .color = BARE_RGB(230, 40, 40));
            bare_text("\xE9\x8C\xB2\xE7\x94\xBB", .font = fnt, .size = sz, .shadow = sh);   /* 録画 */
            bare_row(.pad = { .left = 3 * k, .right = 3 * k }, .border = 1.5f * k, .border_color = white) {
                bare_text("SP", .font = fnt, .size = sz * 0.95f, .shadow = sh);
            }
        }
        bare_row(.gap = 6 * k, .align = BARE_CENTER) {
            bare_row(.width = 20 * k, .height = 9 * k, .border = 1.2f * k, .border_color = white, .padding = 1.5f * k, .gap = 1.2f * k) {
                for (int i = 0; i < 4; i++) bare_box(.width = BARE_GROW, .height = BARE_GROW, .color = white);
            }
            char b[32];
            snprintf(b, sizeof b, "\xE6\xAE\x8B%d\xE5\x88\x86", battery);   /* 残42分 */
            bare_text(b, .font = fnt, .size = sz, .shadow = sh);
        }
    }
    char tc[32];
    snprintf(tc, sizeof tc, "%d:%02d:%02d:%02d", secs / 3600, secs / 60 % 60, secs % 60, frames);
    bare_column(.position = BARE_ABSOLUTE, .anchor = BARE_TOP_RIGHT, .x = -m, .y = 18 * k, .align = BARE_END,
                .text_color = white) {
        bare_text(tc, .font = fnt, .size = sz, .shadow = sh);
        bare_text(mode, .font = fnt, .size = sz, .shadow = sh, .color = mode_color);
    }
    int at = 17 * 60 + 0 + secs;   /* 01:17:00 when the tape started */
    char date[32];
    snprintf(date, sizeof date, "AM %02d:%02d:%02d", 1 + at / 3600, at / 60 % 60, at % 60);
    bare_column(.position = BARE_ABSOLUTE, .anchor = BARE_BOTTOM_LEFT, .x = m, .y = -18 * k, .gap = 2 * k, .text_color = white) {
        bare_text("2026.11.27", .font = fnt, .size = sz, .shadow = sh);
        bare_text(date, .font = fnt, .size = sz, .shadow = sh);
    }
    char zoom[32] = "W [==---------] T";
    int pos = 3 + (int)lroundf(cam.zoom * 9);
    for (int i = 3; i < 14; i++) zoom[i] = i < pos ? '=' : '-';
    zoom[pos] = '|';
    bare_text(zoom, .font = fnt, .size = sz, .shadow = sh, .color = white, .position = BARE_ABSOLUTE,
              .anchor = BARE_BOTTOM_RIGHT, .x = -m, .y = -18 * k);
}

/* ---- the app --------------------------------------------------------------------------- */

int main(int argc, char **argv) {
    parse_args(argc, argv);
    if (!bare_window(1600, 900, "Last Train \xC2\xB7 01:17 AM")) return 1;
    bare_background(BARE_RGB(0, 0, 0));
    fx.geo = bare_shader(&geo_shader);
    fx.copy = bare_shader(&copy_shader);
    fx.ao = bare_shader(&ao_shader);
    fx.compose = bare_shader(&compose_shader);
    fx.glass = bare_shader(&glass_shader);
    fx.rain = bare_shader(&rain_shader);
    fx.stream = bare_shader(&stream_shader);
    fx.down = bare_shader(&down_shader);
    fx.up = bare_shader(&up_shader);
    fx.final = bare_shader(&final_shader);
    atlas = build_atlas();

    srand(17);
    for (int c = -1; c <= 1; c++) build_car((float)c * CAR_PITCH, c);
    build_world();
    build_static_streams();
    for (int s = 0; s < SH_COUNT; s++) lists[s].fixed = lists[s].n;
    int fixed_lights = light_count, fixed_streams = stream_count;

    BareSound chime = synth_chime(), doors = synth_doors(), rain = synth_rain(), music = 0;
    if (cfg.sound) music = bare_sound_load(cfg.sound);
    if (!music) {
        const char *names[] = { "lasttrain.mp3", "lasttrain.wav", "lasttrain.m4a", "lasttrain.mp4" };
        for (int i = 0; i < 4 && !music; i++) {
            FILE *fp = fopen(names[i], "rb");
            if (fp) fclose(fp), music = bare_sound_load(names[i]);
        }
    }
    if (music) bare_sound_loop(music, 0.9f);
    bare_sound_loop(rain, 0.0f);

    /* the doors: 0 shut, 1 the train arrives (the display glitches to Tokyo, the chime), 2 opening, 3 open, 4 closing */
    int door_state = cfg.open ? 3 : 0;
    float door_t = 0, open = cfg.open ? 1.0f : 0.0f, lcd = cfg.open ? 1.0f : 0.0f;
    float station = cfg.open ? 1.0f : 0.0f;
    float exposure = 0.75f, grain = 0.04f, rain_vol = 0;
    int frame_no = 0;
    BareVec2 last_mouse = bare_mouse();
    double next_glitch = 14;
    while (bare_frame()) {
        BareVec2 win = bare_window_size();
        float pscale = bare_pixel_scale();
        int w = (int)lroundf(win.x * pscale * cfg.scale), h = (int)lroundf(win.y * pscale * cfg.scale);
        if (w < 1 || h < 1) continue;
        if (w != width || h != height) make_screen(w, h);
        float dt = fminf(bare_dt(), 0.1f);
        double now = bare_time() + cfg.time;
        float t = (float)now;

        const char *dropped = bare_file_dropped();
        if (dropped) {
            BareSound s = bare_sound_load(dropped);
            if (s) {
                if (music) bare_sound_stop(music), bare_sound_free(music);
                music = s;
                bare_sound_loop(music, 0.9f);
            }
        }

        /* the doors' sequence */
        bool inside = fabsf(cam.x) < CAR_OUT && fabsf(cam.z) < CAR_HALF;
        float glitch = 0;
        if (bare_key_pressed(BARE_KEY_E) || (door_state == 0 && now > 45)) {
            if (door_state == 0) door_state = 1, door_t = 0;
            else if (door_state == 3 && !(cam.x > 1.1f && cam.x < 1.8f)) door_state = 4, door_t = 0, bare_sound_play(doors, 0.7f);
        }
        door_t += dt;
        if (door_state == 1) {
            glitch = door_t < 1.4f ? 0.6f + 0.4f * sinf(door_t * 37) : 0;
            if (door_t > 0.9f) lcd = 1;
            /* the station's lamps stutter on */
            float on = door_t < 0.7f ? 0 : door_t > 2.6f ? 1 : (float)(rand() % 100 < 45 + (int)(door_t * 20));
            station = on;
            if (door_t > 1.5f && door_t - dt <= 1.5f) bare_sound_play(chime, 0.8f);
            if (door_t > 3.2f) door_state = 2, door_t = 0, bare_sound_play(doors, 0.8f);
        } else if (door_state == 2) {
            float u = fminf(door_t / 2.2f, 1);
            open = u * u * (3 - 2 * u);
            if (u >= 1) door_state = 3;
        } else if (door_state == 4) {
            float u = fminf(door_t / 2.0f, 1);
            open = 1 - u * u * (3 - 2 * u);
            if (u >= 1) door_state = 0;
        }
        if (now > next_glitch && door_state != 1) {   /* the tape stutters now and then */
            float g = (float)(now - next_glitch);
            glitch = g < 0.25f ? 0.5f : 0;
            if (g > 0.25f) next_glitch = now + 18 + 20 * (double)rand() / RAND_MAX;
        }
        if (bare_key_pressed(BARE_KEY_F)) cfg.fly = !cfg.fly;
        if (bare_key_pressed(BARE_KEY_H)) cfg.hud = !cfg.hud;

        /* what the camcorder shows; the overlay */
        const char *mode = "AUTO";
        BareColor mode_color = BARE_RGBA(240, 240, 236, 235);
        float lcd_d = sqrtf((cam.x - 1.3f) * (cam.x - 1.3f) + (cam.z - DOOR_Z[2]) * (cam.z - DOOR_Z[2]));
        if (!inside) mode = "LOW LUX", mode_color = BARE_RGBA(235, 205, 120, 240);
        else if (lcd_d < 2.6f && cosf(cam.yaw) > 0.6f) mode = "AF +0.7EV";
        BareState view = { 0 };
        bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
            view = bare_box(.width = BARE_GROW, .height = BARE_GROW, .image = display, .color = BARE_RGB(0, 0, 0),
                            .cursor = BARE_CURSOR_MOVE);
            if (cfg.hud) hud(win.y / 720.0f, now, mode, mode_color, 42 - (int)(now / 600));
        }
        move(dt, view, &last_mouse, open);

        /* the moving parts */
        for (int s = 0; s < SH_COUNT; s++) lists[s].n = lists[s].fixed;
        light_count = fixed_lights;
        for (int c = -1; c <= 1; c++) build_doors((float)c * CAR_PITCH, open);
        build_straps(t);
        build_hanging(t, fixed_streams);
        V3 tail = m_point(hang_m, v3(0, -1.4f, HANG_HALF.z + 0.4f));
        point_light(tail, 8, 1.0f, 0.05f, 0.03f, 2.0f);
        V3 lit = m_point(hang_m, v3(0, 0.3f, 0));
        point_light(lit, 6, 0.6f, 0.8f, 0.75f, 0.6f);

        /* exposure, grain and rain follow where you are */
        float k = 1 - expf(-dt * 1.5f);
        exposure += ((inside ? 0.75f : 1.8f) - exposure) * k;
        grain += ((inside ? 0.035f : 0.07f) - grain) * k;
        float want_rain = music ? 0 : (inside ? 0.12f + 0.25f * open : 0.6f);
        rain_vol += (want_rain - rain_vol) * k;
        bare_sound_volume(rain, rain_vol);

        Frame f;
        memset(&f, 0, sizeof f);
        float shake_y = 0.006f * sinf(t * 1.1f) + 0.004f * sinf(t * 2.7f + 1) + (cfg.fly ? 0 : 0.012f * sinf(cam.bob));
        float yaw = cam.yaw + 0.004f * sinf(t * 0.7f) + 0.003f * sinf(t * 1.9f);
        float pitch = cam.pitch + 0.003f * sinf(t * 0.9f + 2) + (cfg.fly ? 0 : 0.004f * sinf(cam.bob * 2));
        float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
        float fov = (cfg.fov - (cfg.fov - 18) * cam.zoom) * PI_F / 180, aspect = (float)width / (float)height;
        float ex = cfg.fly ? 0 : 0.01f * sinf(cam.bob * 0.5f);
        float cpos[3] = { cam.x - sy * ex, cam.y + shake_y, cam.z + cy * ex };
        memcpy(f.cam, cpos, sizeof cpos);
        f.cam[3] = 0.04f;
        float fw[4] = { cy * cp, sp, sy * cp, t }, rt[4] = { -sy, 0, cy, tanf(fov / 2) * aspect },
              upv[4] = { -cy * sp, cp, -sy * sp, tanf(fov / 2) };
        memcpy(f.fwd, fw, sizeof fw), memcpy(f.right, rt, sizeof rt), memcpy(f.up, upv, sizeof upv);
        float res[4] = { (float)width, (float)height, 1.0f / (float)width, 1.0f / (float)height };
        memcpy(f.res, res, sizeof res);
        f.state[0] = open, f.state[1] = lcd, f.state[2] = (float)frame_no, f.state[3] = glitch;
        float beam[4] = { 44, HALL_TOP, -1, 3.0f }, beam_col[4] = { 0.55f * 6.0f, 0.66f * 6.0f, 0.85f * 6.0f, 6.8f };
        memcpy(f.beam, beam, sizeof beam), memcpy(f.beam_col, beam_col, sizeof beam_col);
        M34 inv = m_rigid_inverse(hang_m);
        memcpy(f.hang0, inv.r[0], 16), memcpy(f.hang1, inv.r[1], 16), memcpy(f.hang2, inv.r[2], 16);
        f.hang_size[0] = HANG_HALF.x, f.hang_size[1] = HANG_HALF.y + 0.9f, f.hang_size[2] = HANG_HALF.z, f.hang_size[3] = WATER_Y;
        f.counts[0] = (float)light_count, f.counts[1] = 1, f.counts[2] = exposure;
        f.counts[3] = station;
        memcpy(f.debug, cfg.debug, sizeof f.debug);
        for (int i = 0; i < light_count; i++) {
            memcpy(f.lp[i], lights[i].p, 16), memcpy(f.lc[i], lights[i].c, 16), memcpy(f.ld[i], lights[i].d, 16);
            if (lights[i].group) for (int c = 0; c < 3; c++) f.lc[i][c] *= station;
        }
        render(&f, t, frame_no, exposure, glitch, grain);
        frame_no++;
        bare_continuous(true);
    }
    bare_quit();
}
