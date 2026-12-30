#include "bare.h"

int main(void) {
    float celsius = 0;
    bare_window(400, 300, "Celsius");
    while (bare_frame()) {
        bare_input(celsius, sizeof celsius, .placeholder = "Celsius");
    }
    bare_quit();
}
