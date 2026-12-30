#include "bare.h"

int main(void) {
    bare_window(400, 300, "Constants");
    while (bare_frame()) {
        bare_row(.width = BARE_FILL, .align = BARE_ALIGN_CENTER, .color = BARE_GRAY) { bare_text("Hi"); }
    }
    bare_quit();
}
