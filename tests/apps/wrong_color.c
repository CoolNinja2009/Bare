/* One mistake: a colour is BARE_HEX(0xFF0000). As a plain number only its lowest byte counts, as red. */
#include "bare.h"
int main(void) {
    bare_window(200, 100, "Wrong colour");
    while (bare_frame()) {
        bare_box(.width = 50, .height = 50, .color = 0xFF0000);
    }
    bare_quit();
}
