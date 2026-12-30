/* One mistake: %d is for whole numbers, and this is a float. */
#include "bare.h"
int main(void) {
    float volume = 40;
    bare_window(200, 100, "Wrong format");
    while (bare_frame()) {
        bare_text(bare_fmt("Volume: %d", volume));
    }
    bare_quit();
}
