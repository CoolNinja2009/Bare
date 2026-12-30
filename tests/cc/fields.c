#include "bare.h"

static void save(void) {}

int main(void) {
    bare_window(400, 300, "Fields");
    while (bare_frame()) {
        bare_text("Title", .font_size = 24);
        bare_row(.background = BARE_WHITE) {
            bare_button("Save", .onClick = save);
        }
        bare_button("Again", .callback = save);
    }
    bare_quit();
}
