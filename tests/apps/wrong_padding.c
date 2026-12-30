/* One mistake: .padding is a single number. bare_add_app must not let it through. */
#include "bare.h"
int main(void) {
    bare_window(200, 100, "Wrong padding");
    while (bare_frame()) {
        bare_column(.padding = {8, 16}) bare_text("Hello");
    }
    bare_quit();
}
