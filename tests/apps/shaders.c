/* What only a GPU can do: a canvas that a pass fills green, one that a compute shader fills blue, and both read back. It writes down what
 * the reads brought (log.h). With `second` it opens another window, with the blue one alone. With `late` it reads once Space is pressed.
 * With `third` it has none of this but in its third start with the same home. */
#include "bare.h"
#include "log.h"
#include "fill_shaders.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIDE 64

static void got(void *user, const BarePixels *p) {
    const unsigned char *px = p->pixels;
    if (!px) { say("%s: nothing", (const char *)user); return; }
    px += p->pitch * (p->height - 1) + (p->width - 1) * 4;
    say("%s: %dx%d, the last pixel is %d %d %d", (const char *)user, p->width, p->height, px[0], px[1], px[2]);
}

/* How often it was started, from a file in the home. */
static int starts(void) {
    char path[2048];
    snprintf(path, sizeof path, "%s/starts", getenv("HOME") ? getenv("HOME") : ".");
    FILE *f = fopen(path, "ab");
    if (!f) return 0;
    fputc('x', f);
    fseek(f, 0, SEEK_END);
    int n = (int)ftell(f);
    fclose(f);
    return n;
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "third") && starts() != 3) {
        if (!bare_window(200, 100, "Shaders")) return 1;
        while (bare_frame()) bare_box(.width = SIDE, .height = SIDE, .color = BARE_RGB(0, 255, 0));
        bare_quit();
        return 0;
    }
    log_open(argc, argv);
    if (!bare_window(200, 100, "Shaders")) return 1;
    BareWindow second = argc > 1 && !strcmp(argv[1], "second") ? bare_window_new(.width = 120, .height = 80, .title = "Second") : 0;
    bool late = argc > 1 && !strcmp(argv[1], "late");
    BareImage green = bare_canvas(.width = SIDE, .height = SIDE), blue = bare_canvas(.width = SIDE, .height = SIDE, .storage = true);
    BareShader fill = bare_shader(&fill_shader), compute = bare_shader(&fill_compute_shader);
    for (bool first = true; bare_frame(); first = false) {
        if (first) {
            struct { float color[4]; } g = { { 0, 1, 0, 1 } }, b = { { 0, 0, 1, 1 } };
            bare_pass(.target = green, .shader = fill, BARE_PARAMS(g));
            bare_compute(.shader = compute, .outputs = { blue }, BARE_PARAMS(b));
        }
        if (late ? bare_key_pressed(BARE_KEY_SPACE) : first) {
            bare_canvas_read(green, got, "pass");
            bare_canvas_read(blue, got, "compute");
        }
        bare_row(.gap = 1) {
            bare_box(.width = SIDE, .height = SIDE, .image = green);
            bare_box(.width = SIDE, .height = SIDE, .image = blue);
        }
        if (second && bare_use(second)) bare_box(.width = SIDE, .height = SIDE, .image = blue);
    }
    bare_quit();
    return 0;
}
