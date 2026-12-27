/* A form with one of everything that `bare test` can use. It knows nothing of tests: it only writes down what happened to it.
 * With a word before the log file it says its size first. The word break=NAME breaks one thing: tests/models/trial.py finds out with it
 * whether a script would notice. */
#include "bare.h"
#include "log.h"
#include <string.h>

#define ROWS 5000

static const char *broken = "";
static bool breaks(const char *what) { return !strcmp(broken, what); }

/* The Ctrl that a chord before it left behind would be seen here. */
static const char *held(void) { return bare_key_down(BARE_KEY_CTRL) || bare_key_down(BARE_KEY_SHIFT) ? " with a modifier" : ""; }

static void clicks(const char *name, BareState s) {
    if (s.clicked) say("%s%s clicked%s", name, s.double_clicked ? " double" : "", held());
    if (s.right_clicked) say("%s right clicked%s", name, held());
}

/* One of each state that expect can ask for. It takes no room from the rest. */
static void states(void) {
    static bool deleted[3];
    static float gone_at = -10, late_at = -1;
    static char secret[32] = "hunter2";
    float now = (float)bare_time();
    bare_column(.position = BARE_ABSOLUTE, .x = 664, .y = 130, .width = 120, .gap = 4) {
        for (int i = 0; i < 3; i++) {
            if (deleted[i]) continue;
            bare_row(.id = BARE_IDI("todo", i), .gap = 4) {
                bare_textf("Todo %d", i);
                if (bare_button("Delete").clicked && !breaks("delete")) {
                    deleted[breaks("delete-other") ? (i + 1) % 3 : i] = true;
                    if (breaks("delete-all")) deleted[0] = deleted[1] = deleted[2] = true;
                    gone_at = now;
                }
            }
        }
        if (now < gone_at + 1) bare_text("Deleted", .size = 14), bare_wake_in(gone_at + 1 - now);
        if (bare_button("Later").clicked) late_at = now + 2;
        if (late_at > now) bare_wake_in(late_at - now);
        else if ((late_at >= 0 && !breaks("later")) || breaks("later-early")) bare_text("Arrived", .size = 14);
        bare_input(secret, sizeof secret, .label = "Secret", .password = true, .width = BARE_GROW);
        bare_list_item("Chosen", true, .width = BARE_GROW);
        bare_list_item("Other", false, .width = BARE_GROW);
        bare_box(.width = 100, .height = 10, .a11y = { .role = BARE_ROLE_CHECKBOX, .label = "Some", .mixed = true });
        bare_box(.width = 100, .height = 10, .a11y = { .role = BARE_ROLE_PROGRESS, .label = "Copying", .now = 2.5f, .max = 10 });
        bare_button("Dim", .a11y.disabled = true);
        bare_text("Faint", .opacity = BARE_ZERO);
    }
}

int main(int argc, char **argv) {
    log_open(argc, argv);
    if (!bare_window(800, 700, "Form")) return 1;
    static char name[64], email[64], note[256];
    bool saved = false, over = false, carried = false;
    float volume = 0, at = 0;
    int moves = 0;
    bool named = false;
    BareVec2 last = { 0, 0 };
    if (argc > 2 && !strncmp(argv[1], "break=", 6)) broken = argv[1] + 6;
    bool news = breaks("news-on");
    if (argc > 2) say("%.0fx%.0f at %g", bare_window_size().x, bare_window_size().y, bare_pixel_scale());
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .padding = 16, .gap = 16) {
            bare_column(.width = 360, .gap = 8) {
                /* above its field: it is right only with one more frame */
                BareState save = bare_button("Save", .id = BARE_ID("save"), .disabled = !name[0] && !breaks("save-enabled") && !(named && breaks("save-stays")));
                named |= name[0] != 0;
                clicks("save", save);
                if (bare_key_down(BARE_KEY_SHORTCUT) && bare_key_pressed(BARE_KEY_S)) say("shortcut s");
                if (save.clicked) saved = true, say("saved %s", name);
                if (saved && !breaks("save")) bare_text("Saved");
                BareState in = bare_input(name, sizeof name, .id = BARE_ID("name"), .label = "Name", .width = BARE_GROW);
                if (in.changed) say("name %s", name);
                if (in.submitted) say("submitted %s", name);
                if (bare_input(email, sizeof email, .label = "Email", .width = BARE_GROW).changed) say("email %s", email);
                if (bare_input(note, sizeof note, .label = "Note", .multiline = true, .width = BARE_GROW).changed)
                    say("note %d %s", (int)strlen(note), strchr(note, '\n') ? strrchr(note, '\n') + 1 : note);
                if (bare_checkbox("News", &news)) {
                    if (breaks("news")) news = false;
                    say("news %s", news ? "on" : "off");
                }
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
                bare_visible(i, breaks("rows") ? 2000 : ROWS, 30) {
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
            states();
        }
    }
    bare_quit();
    return 0;
}
