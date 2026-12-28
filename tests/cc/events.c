#include "bare.h"

int main(void) {
    bare_window(400, 300, "Events");
    while (bare_frame()) {
        bare_event_handler();
        bare_button("Save");
        if (bare_button_clicked == 1) break;
        if (bare_get_event() == BARE_EVENT_BUTTON_CLICKED) break;
    }
    bare_quit();
}
