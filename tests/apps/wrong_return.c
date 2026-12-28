/* One mistake: a function that ends without a value for some numbers. */
#include "bare.h"
static float size_of(int n) {
    if (n > 3) return 40;
}
int main(int argc, char **argv) {
    (void)argv;
    bare_window(200, 100, "Wrong return");
    while (bare_frame()) {
        bare_box(.width = size_of(argc), .height = 50);
    }
    bare_quit();
}
