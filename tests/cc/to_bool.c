#include "bare.h"

int main(void) {
    int saves = 0;
    bare_window(400, 300, "Bool");
    while (bare_frame()) {
        bool save = bare_button("Save");
        if (save) saves++;
    }
    bare_quit();
}
