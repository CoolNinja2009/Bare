/* compute.c: reaction-diffusion (Gray-Scott) run by compute shaders.
 *
 * Each frame, `step` runs 12 times, ping-ponging between two storage canvases;
 * its last run also counts the cells chemical B covers, into a read-write
 * buffer. `show` colours the state through a palette in a read-only buffer
 * and draws that count as a bar along the bottom. Drag to paint B.
 *
 * Every kind of compute binding is used: sampled inputs, read-only buffers,
 * storage outputs and a read-write buffer (bare.h "Compute shaders"). */
#include "bare.h"
#include "compute_shaders.h"
#include <string.h>

enum { W = 512, H = 320, STEPS = 12 };

typedef struct StepParams { float rates[4], brush[4]; int size[4]; } StepParams;
typedef struct ShowParams { int size[4]; } ShowParams;

int main(void) {
    if (!bare_window(1024, 640, "Bare: compute shaders")) return 1;
    BareShader step = bare_shader(&step_shader), show = bare_shader(&show_shader);
    BareImage state[2], image = bare_canvas(.width = W, .height = H, .storage = true);
    for (int k = 0; k < 2; k++)
        state[k] = bare_canvas(.width = W, .height = H, .format = BARE_RGBA16F, .nearest = true, .storage = true);
    static const float palette[8][4] = {
        { 0.02f, 0.03f, 0.06f, 1 }, { 0.05f, 0.10f, 0.22f, 1 }, { 0.10f, 0.30f, 0.45f, 1 }, { 0.20f, 0.55f, 0.55f, 1 },
        { 0.55f, 0.80f, 0.55f, 1 }, { 0.95f, 0.90f, 0.55f, 1 }, { 1.00f, 0.60f, 0.35f, 1 }, { 1.00f, 0.95f, 0.90f, 1 },
    };
    BareBuffer colours = bare_buffer(sizeof palette, palette), stats = bare_buffer(4, NULL);
    int cur = 0;
    bool seeded = false, first = true;
    while (bare_frame()) {
        BareState view = bare_box(.width = BARE_GROW, .height = BARE_GROW, .image = image, .cursor = BARE_CURSOR_HAND);
        BareVec2 m = bare_mouse();
        float bx = -1, by = -1, br = 0;
        if (!seeded) bx = W * 0.5f, by = H * 0.5f, br = 24, seeded = true;   /* a first drop in the middle */
        else if (view.pressed && view.rect.w > 0) {
            bx = (m.x - view.rect.x) / view.rect.w * W, by = (m.y - view.rect.y) / view.rect.h * H, br = 6;
        }
        static const unsigned zero = 0;
        bare_buffer_update(stats, 0, &zero, 4);
        for (int i = 0; i < STEPS; i++) {
            StepParams p = { { 0.037f, 0.06f, 1.0f, 0.5f }, { bx, by, i == 0 ? br : 0, 0 }, { W, H, i == STEPS - 1, first && i == 0 } };
            bare_compute(.shader = step, .inputs = { state[cur] }, .outputs = { state[1 - cur] }, .rw_buffers = { stats },
                         BARE_PARAMS(p));
            cur = 1 - cur;
        }
        first = false;
        ShowParams sp = { { W, H, 0, 0 } };
        bare_compute(.shader = show, .inputs = { state[cur] }, .buffers = { colours, stats }, .outputs = { image },
                     BARE_PARAMS(sp));
        bare_continuous(true);
    }
    bare_quit();
}
