#include "bare.h"

int main(void) {
    int volume = 40;
    bool wrap = false, moved = false;
    bare_window(400, 300, "Bool");
    while (bare_frame()) {
        if (bare_slider(&volume, 0, 100, .label = "Volume (in %)").changed) moved = true;
        if (bare_checkbox("Wrap (all)", &wrap).clicked) moved = !moved;
    }
    bare_quit();
}
