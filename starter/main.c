#include "bare.h"

int main(void) {
    int count = 0;

    bare_window(420, 300, "My App");
    while (bare_frame()) {
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16,
                    .align = BARE_CENTER, .justify = BARE_CENTER) {
            bare_text("My App", .size = 28, .weight = BARE_BOLD);
            bare_text(bare_fmt("Count: %d", count), .size = 20);
            bare_row(.width = BARE_GROW, .gap = 8, .justify = BARE_CENTER) {
                if (bare_button("Add", .style = &bare_theme()->primary).clicked) count++;
                if (bare_button("Reset").clicked) count = 0;
            }
        }
    }
    bare_quit();
    return 0;
}
