#include "bare.h"

int main(void) {
    bare_window(400, 300, "Unknown");
    while (bare_frame()) {
        bare_label("Name");
        if (bare_key_press(BARE_KEY_RETURN)) break;
        bare_box(.width = 20, .height = 20, .color = BARE_GRAY);
    }
    bare_quit();
}
