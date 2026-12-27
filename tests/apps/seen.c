/* What a user can see of an element, and what he can't. Each name says how it lies. */
#include "bare.h"
#include <string.h>

#define RED  BARE_RGB(200, 0, 0)
#define THIN BARE_RGBA(200, 0, 0, 200)

/* A button of 100 x 40, and boxes over it. */
static void button(float x, float y, const char *label, float radius) {
    bare_button_(label, &(BareBox){ .position = BARE_ABSOLUTE, .x = x, .y = y, .width = 100, .height = 40, .radius = radius ? radius : BARE_ZERO },
                 __FILE__, __LINE__);
}

static void over(float x, float y, float w, float h, BareBox b) {
    b.position = BARE_ABSOLUTE;
    b.x = x, b.y = y, b.width = w, b.height = h;
    bare_box_(&b, __FILE__, __LINE__);
}

static void covers(BareImage picture) {
    button(10, 10, "Exact", 0);
    over(10, 10, 100, 40, (BareBox){ .id = BARE_ID("exact"), .color = RED });
    button(130, 10, "Round", 20);
    over(130, 10, 100, 40, (BareBox){ .id = BARE_ID("round"), .color = RED, .radius = 20 });
    button(250, 10, "Offset", 0);
    over(10, 500, 100, 40, (BareBox){ .id = BARE_ID("offset"), .color = RED, .offset = { 240, -490 } });
    button(370, 10, "Scaled", 0);
    over(395, 20, 50, 20, (BareBox){ .id = BARE_ID("scaled"), .color = RED, .scale = 2 });
    button(490, 10, "Nested", 0);
    bare_row(.id = BARE_ID("nest"), .position = BARE_ABSOLUTE, .x = 480, .y = 5, .width = 150, .height = 60) {
        bare_box(.width = 150, .height = 60, .color = RED);
    }
    bare_row(.position = BARE_ABSOLUTE, .x = 640, .y = 10, .width = 50, .height = 40, .clip = true) { button(0, 0, "Clipped", 0); }
    over(640, 10, 50, 40, (BareBox){ .id = BARE_ID("patch"), .color = RED });

    button(10, 70, "Partly", 0);
    over(10, 70, 99, 40, (BareBox){ .color = RED });
    button(130, 70, "Through", 0);
    over(130, 70, 100, 40, (BareBox){ .color = THIN });
    button(250, 70, "Corner", 0);
    over(250, 70, 100, 40, (BareBox){ .color = RED, .radius = 20 });
    over(370, 70, 100, 40, (BareBox){ .color = RED });
    button(370, 70, "Front", 0);
    button(490, 70, "Pale", 0);
    bare_row(.position = BARE_ABSOLUTE, .x = 490, .y = 70, .width = 100, .height = 40, .opacity = 0.5f) {
        bare_box(.width = 100, .height = 40, .color = RED);
    }
    button(610, 70, "Cut", 0);
    bare_row(.position = BARE_ABSOLUTE, .x = 610, .y = 70, .width = 50, .height = 40, .clip = true) {
        over(0, 0, 100, 40, (BareBox){ .color = RED });
    }
    bare_row(.id = BARE_ID("parent"), .position = BARE_ABSOLUTE, .x = 10, .y = 130, .width = 100, .height = 40) {
        bare_box(.width = 100, .height = 40, .color = RED);
    }
    button(130, 130, "Two", 0);
    over(130, 130, 50, 40, (BareBox){ .color = RED });
    over(180, 130, 50, 40, (BareBox){ .color = RED });
    button(250, 130, "Glass", 0);
    over(250, 130, 100, 40, (BareBox){ .glass = { .refraction = 0.5f } });
    button(370, 130, "Picture", 0);
    over(370, 130, 100, 40, (BareBox){ .image = picture });
}

int main(int argc, char **argv) {
    bool flash = argc > 1 && !strcmp(argv[1], "flash");   /* something is there only for the first frames */
    if (!bare_window(720, 600, "Seen")) return 1;
    static const unsigned char dot[4] = { 0, 200, 0, 255 };
    BareImage picture = bare_image_from_pixels(1, 1, dot);
    BareDoc *doc = bare_doc_create(), *rows = bare_doc_create();
    bare_doc_set_text(rows, "alpha\nbeta", -1);
    int flashed = flash ? 8 : 0;
    while (bare_frame()) {
        bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
            covers(picture);

            /* the same text three times, seen once */
            for (int i = 0; i < 3; i++) {
                bare_row(.id = BARE_IDI("mark", i), .position = BARE_ABSOLUTE, .x = 10 + 30 * (float)i, .y = 190, .opacity = i == 1 ? 1 : BARE_ZERO) {
                    bare_text("ok", .size = 14);
                }
            }
            for (int i = 0; i < 3; i++)   /* seen twice */
                bare_text("both", .size = 14, .position = BARE_ABSOLUTE, .x = 10 + 40 * (float)i, .y = 220, .opacity = i == 1 ? BARE_ZERO : 1);
            bare_row(.id = BARE_ID("plain"), .position = BARE_ABSOLUTE, .x = 130, .y = 190, .width = 100, .height = 20) {}
            bare_row(.position = BARE_ABSOLUTE, .x = 250, .y = 190, .width = 100, .height = 20,
                     .a11y = { .role = BARE_ROLE_LIST, .label = "Things" }) {}
            bare_row(.id = BARE_ID("tile"), .position = BARE_ABSOLUTE, .x = 370, .y = 190, .width = 100, .height = 20, .focusable = true) {}

            /* larger than what it scrolls in, which is only 6 pixels high */
            bare_column(.position = BARE_ABSOLUTE, .x = 490, .y = 190, .width = 100, .height = 6, .scroll = BARE_SCROLL_Y) {
                bare_box(.id = BARE_ID("tall"), .width = 100, .height = 300, .color = RED);
            }

            if (bare_button("Flash", .position = BARE_ABSOLUTE, .x = 610, .y = 190).clicked) flashed = 8;
            if (flashed > 0) {
                flashed--;
                bare_text("Oops", .size = 14, .position = BARE_ABSOLUTE, .x = 610, .y = 240);
                bare_wake();
            }
            bare_row(.position = BARE_ABSOLUTE, .x = 10, .y = 260, .width = 340, .height = 120) {
                bare_editor(doc, .id = BARE_ID("code"), .label = "Code");
            }
            bare_row(.position = BARE_ABSOLUTE, .x = 370, .y = 260, .width = 340, .height = 120) {
                bare_editor(rows, .id = BARE_ID("filled"), .label = "Filled");
            }
        }
    }
    bare_doc_free(doc);
    bare_doc_free(rows);
    bare_quit();
    return 0;
}
