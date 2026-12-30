#include "bare.h"

int main(void) {
    int n = 3;
    bare_window(400, 300, "Brackets");
    while (bare_frame()) {
        bare_list_item(bare_fmt("Note %d", n), .id = BARE_IDI("note", n));
        bare_text(bare_fmt("Are you sure?", .size = 18), .weight = 700);
        bare_textf("%d notes", n, .size = 30);
    }
    bare_quit();
}
