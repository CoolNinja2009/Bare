/* sample.c */
#include "bare.h"
#include <string.h>

/* What a list of CMake would break: ; [ ] ]] [=[ and what it would replace: ${PATH} @text@ $<1:x> %20 \; # */
static const char *lines[] = { "a;b", "[c]", "back\\slash", "#" };

/* It is read as UTF-8 by every compiler. */
_Static_assert(sizeof u8"é" == 3, "é has two bytes");

int main(void) {
    int  at = 0;
    char all[64] = "";

    for (int i = 0; i < 4; i++) {
        strcat(all, lines[i]);
        strcat(all, i < 3 ? "\n" : "");
    }
    bare_window(400, 300, "Sample; [1]");
    while (bare_frame()) {
        bare_column(.padding = 16, .gap = 8) {
            bare_text(lines[at], .size = 20);
            bare_text(all, .size = 12);
            bare_text("Größe → 東京");
            if (bare_button("Next", .style = &bare_theme()->primary).clicked) at = (at + 1) % 4;
        }
    }
    bare_quit();
    return 0;
}
