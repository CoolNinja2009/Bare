#include "bare.h"

int main(void) {
    static char name[40];
    int saves = 0;
    bare_window(400, 300, "Condition");
    while (bare_frame()) {
        if (bare_button("Save")) saves++;
        if (saves && bare_input(name, sizeof name, .width = 200)) saves = 0;
    }
    bare_quit();
}
