/* What is hard to click, or can't be. A word before the log file changes it: endless (it never stops drawing), late-wake_in or late-every (a timer that it starts late), quit (its button
 * ends the app), crash (its button does that). */
#include "bare.h"
#include "log.h"
#include <stdlib.h>
#include <string.h>

static bool watch;   /* the word is watch: it says when a button is held down */

static BareState place(float x, float y, const char *label, BareBox b) {
    b.position = BARE_ABSOLUTE;
    b.x = x, b.y = y;
    BareState s = bare_button_(label, &b, __FILE__, __LINE__);
    if (s.clicked) say("%s clicked", label);
    static const char *held;
    if (held == label && !s.pressed) held = NULL, say("%s let go", label);
    if (!held && s.pressed && watch) held = label, say("%s held", label);
    return s;
}

int main(int argc, char **argv) {
    log_open(argc, argv);
    const char *how = argc > 2 ? argv[1] : "";
    bool endless = !strcmp(how, "endless");
    watch = !strcmp(how, "watch");
    if (!bare_window(800, 600, "Tricky")) return 1;
    bool gone = false, slid = false, quit = false, cover = false, scared = false;
    static char fixed[32] = "fixed", code[32];
    int dodges = 0, steps = 0;
    while (!quit && bare_frame()) {
        if (endless) bare_continuous(true), steps++;
        /* asleep at first: it asks for a frame only when something else has brought one, 2 seconds in */
        if (!strcmp(how, "late-wake_in") && bare_time() > 2) bare_wake_in(1);
        if (!strcmp(how, "late-every") && bare_time() > 2) bare_every(1);
        bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
            place(10, 10, "Under", (BareBox){ 0 });
            bare_box(.id = BARE_ID("sheet"), .position = BARE_ABSOLUTE, .x = 5, .y = 5, .width = 150, .height = 60,
                     .color = BARE_RGBA(255, 255, 255, 60));
            place(10, 80, "Nameless", (BareBox){ 0 });
            bare_box(.position = BARE_ABSOLUTE, .x = 5, .y = 75, .width = 150, .height = 60, .color = BARE_RGB(200, 0, 0));
            /* no text in it: that would take the mouse */
            bare_box(.position = BARE_ABSOLUTE, .x = 10, .y = 150, .width = 80, .height = 40, .passthrough = true,
                     .a11y = { .role = BARE_ROLE_BUTTON, .label = "Ghost" });
            place(10, 220, "Twin", (BareBox){ 0 });
            place(110, 220, "Twin", (BareBox){ 0 });
            place(10, 290, "Faint", (BareBox){ .id = BARE_ID("faint"), .opacity = BARE_ZERO });
            place(3000, 290, "Away", (BareBox){ 0 });
            bare_box(.id = BARE_ID("flat"), .position = BARE_ABSOLUTE, .x = 300, .y = 290, .width = 40, .height = BARE_ZERO);
            place(10, 360, "Off", (BareBox){ .disabled = true });

            if (place(200, 10, "Slide", (BareBox){ 0 }).clicked) slid = true;
            place(slid ? 600.0f : 300.0f, 10, "Slider", (BareBox){ .animate_layout = BARE_EASE(1.0f, BARE_LINEAR) });

            if (!gone) gone = place(200, 80, "Shy", (BareBox){ 0 }).hovered;
            bool close = place(300 + 100.0f * (float)(dodges % 2), 80, "Dodger", (BareBox){ 0 }).hovered;
            if (close && !scared) dodges++;
            scared = close;
            cover |= place(200, 150, "Popup", (BareBox){ 0 }).hovered;
            if (cover) bare_box(.id = BARE_ID("popup"), .position = BARE_ABSOLUTE, .x = 190, .y = 140, .width = 200, .height = 60,
                                .color = BARE_RGB(0, 90, 0));
            place(500, 80, "Springy", (BareBox){ .hover = { .scale = 1.2f }, .press = { .scale = 0.8f }, .animate = BARE_SPRING_BOUNCY });
            if (endless) place(200 + (float)(steps % 300), 220, "Runner", (BareBox){ 0 });

            bare_row(.id = BARE_ID("offer"), .position = BARE_ABSOLUTE, .x = 400, .y = 150, .width = 300, .height = 60,
                     .align = BARE_CENTER, .justify = BARE_CENTER, .cursor = BARE_CURSOR_HAND, .color = BARE_RGB(40, 40, 60)) {
                if (bare_this().clicked) say("offer clicked");
                bare_button("Buy", .disabled = true);
            }
            bare_column(.position = BARE_ABSOLUTE, .x = 400, .y = 290, .width = 200) {
                bare_input(fixed, sizeof fixed, .label = "Fixed", .read_only = true, .width = BARE_GROW);
                BareState in = bare_input(code, sizeof code, .id = BARE_ID("code"), .label = "Code", .width = BARE_GROW);
                if (in.changed) say("code %s", code);
                if (strlen(code) >= 3) bare_focus(0);   /* full: it lets go of the focus */
            }
            if (place(10, 430, "End", (BareBox){ 0 }).clicked) {
                if (!strcmp(how, "crash")) abort();
                if (!strcmp(how, "quit")) quit = true;
            }
        }
    }
    bare_quit();
    return 0;
}
