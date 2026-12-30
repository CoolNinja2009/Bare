/* An older app for MinGW, made with add_executable: %I64d is what GCC wants in bare_textf there, and it must stay so. */
#include "bare.h"
int main(void) {
    long long big = 5000000000;
    bare_window(200, 100, "Old formats");
    while (bare_frame()) {
        bare_textf("%I64d", big);
    }
    bare_quit();
}
