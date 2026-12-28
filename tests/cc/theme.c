#include "bare.h"

int main(void) {
    bare_window(400, 300, "Theme");
    while (bare_frame()) {
        bare_text("Careful", .color = bare_theme()->warning);
        bare_text("Hi", .style = &bare_theme()->subtitle);
        bare_text("Careful again", .color = bare_theme()->warning);
    }
    bare_quit();
}
