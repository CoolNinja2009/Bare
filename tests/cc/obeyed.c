/* What the hints say, done to the letter: it must compile. test_cc.c looks up here what a hint says to write. */
#include "bare.h"
#include <stdlib.h>

int main(void) {
    bool open = true, done = false;
    int n = 4;
    float celsius = 21;
    char celsius_text[64] = "";
    bare_window(400, 300, "Obeyed");
    const BareTheme *t = bare_theme();
    while (bare_frame()) {
        bare_row(.hover = { .text_color = t->accent }) { bare_text("a"); }
        bare_row(.text_color = t->muted, .press = { .shadow = { .color = t->text }, .text_color = t->accent }) { bare_text("a", .size = 9); }
        bare_row(.text_color = t->muted, .hover = { .text_color = t->accent }) { bare_text("a"); }
        bare_row(.hover = { .text_color = t->accent }, .animate = BARE_EASE(0.3f, BARE_EASE_OUT)) { bare_text("a"); }
        bare_row(.border = 1) { bare_text("a", .animate = BARE_EASE(0.3f, BARE_EASE_OUT)); }
        bare_row(.border = 1, .border_color = t->border) { bare_text("a", .size = 9); }
        bare_row(.padding = n * 2) { bare_text("a", .size = 9); }
        bare_row(.max_width = 90) { bare_text("a"); }
        bare_paragraph(.size = 14) { bare_span("a"); }
        BareTextStyle s = { .size = 9 };
        bare_row(.width = 90) { bare_text("a", .style = &s); }
        if (!done) { bare_text("a"); }
        if (!(n > 3)) { bare_row(.gap = 4) { bare_text("a"); } }
        if (open) { bare_button("a"); }
        if (bare_input(celsius_text, sizeof celsius_text, .width = 90).changed) celsius = atof(celsius_text);
        if (bare_input(celsius_text, sizeof celsius_text).changed) {
            n++;
            celsius = atof(celsius_text);
        }
        bare_text(bare_fmt("%.1f", celsius));
    }
    bare_quit();
}
