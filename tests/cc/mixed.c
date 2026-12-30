#include "bare.h"

int main(void) {
    bare_window(400, 300, "Mixed up");
    const BareTheme *t = bare_theme();
    while (bare_frame()) {
        bare_text("Time is up", .style = &bare_theme()->muted);
        bare_text("Total", .size = 20,
                  .style = &t->accent);
        bare_button("Stop", .style = &bare_theme()->accent);
    }
    bare_quit();
}
