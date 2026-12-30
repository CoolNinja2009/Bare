#include "bare.h"

int main(void) {
    static char name[40];
    bare_window(400, 300, "Input");
    while (bare_frame()) {
        bare_input(name, sizeof name, .focused = true);
        bare_input(name, sizeof name, .hint = "Name");
        if (bare_button("Save").click) name[0] = 0;
    }
    bare_quit();
}
