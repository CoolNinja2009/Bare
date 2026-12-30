#include "bare.h"

int main(void) {
    bare_window(400, 300, "Style");
    while (bare_frame()) {
        bare_text("Title", .style = &bare_theme()->card);
        bare_button("Save", .style = &bare_theme()->heading);
    }
    bare_quit();
}
