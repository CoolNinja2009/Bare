/* An app like any other. */
#include "bare.h"
int main(void) {
    if (!bare_window(200, 100, "Plain")) return 1;
    while (bare_frame()) bare_box(.width = 50, .height = 50, .color = BARE_RGB(255, 0, 0));
    bare_quit();
    return 0;
}
