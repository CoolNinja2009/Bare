#include "bare.h"

int main(void) {
    bare_window(400, 300, "No address");
    while (bare_frame()) {
        bare_text("Title", .style = bare_theme()->title);
        bare_button("Save", .style = bare_theme()->primary);
    }
    bare_quit();
}
