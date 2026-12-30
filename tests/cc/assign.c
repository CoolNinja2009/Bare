#include "bare.h"

int main(void) {
    bare_window(400, 300, "Assign");
    while (bare_frame()) {
        bare_button("Mute").clicked = true;
    }
    bare_quit();
}
