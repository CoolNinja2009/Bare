#include "bare.h"

int main(void) {
    bare_window(400, 300, "Kinds");
    while (bare_frame()) {
        bare_text("Title", .padding = 8);
        bare_button("Save",
                    .weight = BARE_BOLD);
    }
    bare_quit();
}
