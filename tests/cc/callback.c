#include "bare.h"

int main(void) {
    int n = 0;
    bare_window(400, 300, "Callbacks");
    while (bare_frame()) {
        bare_button("Add").clicked = (bool)(&n++);
        bare_input((char[8]){ 0 }, 8).submitted = on_enter;
        bare_button("Reset").right_clicked = [&]() { n = 0; };
    }
    bare_quit();
}
