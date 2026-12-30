#include "bare.h"

int main(void) {
    bare_window(400, 300, "Mixed up");
    const BareTheme *t = bare_theme();
    while (bare_frame()) {
        bare_text("Hello", .color = bare_theme()->title);
        bare_row(.padding = 8, .color = t->card) { bare_text("In a card"); }
        bare_row(.border_color = t->heading) { bare_text("In a border"); }
    }
    bare_quit();
}
