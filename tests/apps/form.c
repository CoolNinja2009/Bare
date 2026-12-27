/* A form with one of everything that `bare test` can use. It knows nothing of tests: it only writes down what happened to it.
 * With a word before the log file it says its size first. */
#include "bare.h"
#include "log.h"
#include <string.h>

#define ROWS 5000

/* The Ctrl that a chord before it left behind would be seen here. */
static const char *held(void) { return bare_key_down(BARE_KEY_CTRL) || bare_key_down(BARE_KEY_SHIFT) ? " with a modifier" : ""; }

static void clicks(const char *name, BareState s) {
    if (s.clicked) say("%s%s clicked%s", name, s.double_clicked ? " double" : "", held());
    if (s.right_clicked) say("%s right clicked%s", name, held());
}

int main(int argc, char **argv) {
    log_open(argc, argv);
    if (!bare_window(800, 700, "Form")) return 1;
    static char name[64], email[64], note[256];
    bool news = false, saved = false, over = false, carried = false;
    float volume = 0, at = 0;
    int moves = 0;
    BareVec2 last = { 0, 0 };
    if (argc > 2) say("%.0fx%.0f at %g", bare_window_size().x, bare_window_size().y, bare_pixel_scale());
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .padding = 16, .gap = 16) {
            bare_column(.width = 360, .gap = 8) {
                /* above its field: it is right only with one more frame */
                BareState save = bare_button("Save", .id = BARE_ID("save"), .disabled = !name[0]);
                clicks("save", save);
                if (bare_key_down(BARE_KEY_SHORTCUT) && bare_key_pressed(BARE_KEY_S)) say("shortcut s");
                if (save.clicked) saved = true, say("saved %s", name);
                if (saved) bare_text("Saved");
                BareState in = bare_input(name, sizeof name, .id = BARE_ID("name"), .label = "Name", .width = BARE_GROW);
                if (in.changed) say("name %s", name);
                if (in.submitted) say("submitted %s", name);
                if (bare_input(email, sizeof email, .label = "Email", .width = BARE_GROW).changed) say("email %s", email);
                if (bare_input(note, sizeof note, .label = "Note", .multiline = true, .width = BARE_GROW).changed)
                    say("note %d %s", (int)strlen(note), strchr(note, '\n') ? strrchr(note, '\n') + 1 : note);
                if (bare_checkbox("News", &news)) say("news %s", news ? "on" : "off");
                if (bare_slider(&volume, 0, 100, .width = 218, .a11y.label = "Volume")) say("volume %.0f", volume);
                BareState plus = bare_button("Plus", .id = BARE_ID("plus"));
                clicks("plus", plus);
                if (plus.hovered != over) over = plus.hovered, say("plus %s", over ? "hovered" : "left");
                if (bare_key_pressed(BARE_KEY_A)) say("key a");
                if (bare_key_pressed(BARE_KEY_DELETE)) say("key delete");
                bare_row(.gap = 60) {
                    BareState card = bare_box(.id = BARE_ID("card"), .width = 80, .height = 50, .color = t->accent);
                    BareRect bin = bare_box(.id = BARE_ID("bin"), .width = 80, .height = 50, .color = t->border).rect;
                    BareVec2 m = bare_mouse();
                    if (card.pressed && carried) moves += m.x != last.x || m.y != last.y;
                    if (carried && !card.pressed)
                        say("card dropped %s after %d moves", m.x >= bin.x && m.y >= bin.y && m.x < bin.x + bin.w && m.y < bin.y + bin.h ?
                            "in the bin" : "outside", moves);
                    if (!card.pressed) moves = 0;
                    carried = card.pressed;
                    last = m;
                }
            }
            bare_column(.id = BARE_ID("rows"), .width = BARE_GROW, .height = BARE_GROW, .scroll = BARE_SCROLL_Y,
                        .a11y = { .role = BARE_ROLE_LIST, .label = "Rows" }) {
                float y = bare_this().scroll.y;
                if (y != at) at = y, say("rows at %.0f", y);
                bare_visible(i, ROWS, 30) {
                    char label[32];
                    snprintf(label, sizeof label, "Row %d", i);
                    if (bare_list_item(label, false, .id = BARE_IDI("row", i), .height = 30).clicked) say("row %d", i);
                }
            }
            bare_column(.id = BARE_ID("few"), .width = 120, .height = 100, .scroll = BARE_SCROLL_Y) {
                for (int i = 0; i < 20; i++) {
                    char label[32];
                    snprintf(label, sizeof label, "Few %d", i);
                    if (bare_button(label, .id = BARE_IDI("few", i)).clicked) say("few %d", i);
                }
            }
        }
    }
    bare_quit();
    return 0;
}
