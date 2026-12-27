/* A long list whose rows don't have their place as their number, and pairs of elements that read the same. The first argument says how the
 * rows are told apart: names (each has its own ID), sorted (the last number comes first) or far (numbers higher than there are rows).
 * With "none" there is no list. With "moved" a heading and a pinned task are outside the list until Dismiss is clicked, and row 900, which
 * is never in view, reads the same as the heading and has the task's ID. */
#include "bare.h"
#include <stdio.h>
#include <string.h>

#define ROWS 1000

static const char *how = "sorted";
static bool is(const char *word) { return !strcmp(how, word); }

static void list(void) {
    bare_column(.id = BARE_ID("rows"), .position = BARE_ABSOLUTE, .x = 10, .y = 10, .width = 200, .height = 300, .scroll = BARE_SCROLL_Y,
                .a11y = { .role = BARE_ROLE_LIST, .label = "Rows" }) {
        bare_visible(i, ROWS, 30) {
            char label[32];
            int n = is("sorted") ? ROWS - 1 - i : is("far") ? 5000 + i : i;
            snprintf(label, sizeof label, "fruit-%d", n);
            if (is("moved")) {
                bare_row(.id = BARE_IDI("task", i == 900 ? 5 : 1000 + i), .height = 30) { bare_text(i == 900 ? "Zoe" : label, .size = 14); }
                continue;
            }
            bare_list_item(label, false, .id = is("names") ? bare_id(label) : bare_id_index("row", (uint32_t)n), .height = 30);
        }
    }
}

/* Two of each at x: the first is in view, the other as `other` says. */
static void pair(float x, const char *label, const char *field, const char *other) {
    static char text[2][3][16];
    int t = *other == 'a' ? 0 : *other == 'c' ? 1 : 2;
    bare_button_(label, &(BareBox){ .position = BARE_ABSOLUTE, .x = x, .y = 10, .width = 100, .height = 30 }, __FILE__, __LINE__);
    bare_row(.position = BARE_ABSOLUTE, .x = x, .y = 50, .width = 100) { bare_input(text[0][t], 16, .label = field, .width = 100); }
    bare_column(.position = BARE_ABSOLUTE, .x = x, .y = 100, .width = 110, .height = 60, .scroll = BARE_SCROLL_Y, .opacity = t == 2 ? BARE_ZERO : 1) {
        if (t == 0) bare_box(.width = 100, .height = 400);   /* away: only scrolling shows them */
        bare_button_(label, &(BareBox){ .width = 100, .height = 30 }, __FILE__, __LINE__);
        bare_input(text[1][t], 16, .label = field, .width = 100);
    }
    if (t == 1) bare_box(.id = BARE_ID("lid"), .position = BARE_ABSOLUTE, .x = x - 5, .y = 95, .width = 120, .height = 100, .color = BARE_RGB(90, 0, 0));
}

int main(int argc, char **argv) {
    if (argc > 1) how = argv[1];
    if (!bare_window(700, 400, "Rows")) return 1;
    bool open = true, moved = false;
    while (bare_frame()) {
        bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
            if (!is("none")) list();
            if (is("moved") && !moved) {
                bare_text("Zoe", .size = 14, .position = BARE_ABSOLUTE, .x = 10, .y = 320);
                bare_row(.id = BARE_IDI("task", 5), .position = BARE_ABSOLUTE, .x = 10, .y = 350, .width = 100, .height = 30) { bare_text("Pinned", .size = 14); }
                moved = bare_button("Dismiss", .position = BARE_ABSOLUTE, .x = 120, .y = 350).clicked;
            }
            pair(230, "Away", "Away field", "away");
            pair(350, "Covered", "Covered field", "covered");
            pair(470, "Clear", "Clear field", "transparent");
            bare_box(.id = BARE_ID("free"), .position = BARE_ABSOLUTE, .x = 600, .y = 200, .width = 50, .height = 50, .color = BARE_RGB(0, 90, 0));
            if (open && bare_button("Close", .position = BARE_ABSOLUTE, .x = 600, .y = 10).clicked) open = false;
        }
    }
    bare_quit();
    return 0;
}
