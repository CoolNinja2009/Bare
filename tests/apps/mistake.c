/* What Bare says about an app that uses it wrongly. The first argument is the mistake. */
#include "bare.h"
#include <string.h>

static const char *how = "";
static bool is(const char *word) { return !strcmp(how, word); }

int main(int argc, char **argv) {
    if (argc > 1) how = argv[1];
    if (is("early")) bare_image_load("no/such.png");
    if (!bare_window(400, 300, "Mistake")) return 1;
    BareFont font = is("font") ? bare_font_load("no/such.ttf") : 0;
    if (is("image")) bare_image_load("no/such.png");
    if (is("outside")) bare_text("Too early", .size = 14);
    if (is("harmless")) bare_image_free(12345);
    bool went = false;
    while (bare_frame()) {
        bare_column(.padding = 20, .gap = 10) {
            bare_text("Hello", .font = font);
            if (bare_button("Go", .id = BARE_ID("go")).clicked) went = true;
            if (is("duplicate") || (is("later") && went)) {
                bare_button("One", .id = BARE_ID("same"));
                bare_button("Two", .id = BARE_ID("same"));
            }
            if (is("unclosed")) bare_row(.width = 20, .height = 20) { if (argc > 1) break; }
        }
    }
    bare_quit();
    return 0;
}
