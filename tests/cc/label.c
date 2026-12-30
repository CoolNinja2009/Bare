#include "bare.h"

int main(void) {
    char celsius[20] = "";
    bare_window(400, 300, "Labels");
    while (bare_frame()) {
        bare_text("Celsius", .label = "Celsius");
        bare_text("Celsius", .size = 20, .width = 90);
        bare_input(celsius, sizeof celsius);
        bare_button("Convert", .font_size = 20);
    }
    bare_quit();
}
