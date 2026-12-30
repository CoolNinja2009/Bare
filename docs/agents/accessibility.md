# Screen readers, keys and contrast
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). A screen reader reads an app aloud for people who can't see it. Buttons, checkboxes, inputs and texts of Bare need nothing from this page: they have a name, a role and keys. A slider only needs its `.label`. Use it for what you build yourself from boxes, for buttons that show only a sign, and for news that appears without a click. `bare test` finds elements by the same names and roles. So an app that a test can use is also most of the way for a screen reader.

**Stars to choose from,** built from boxes. Each star has a name (`.label`), a role, a state (`.checked`) and keys. The button with the `x` has a name in place of its sign.
```c
/* rating.c */
#include "bare.h"

int main(void) {
    int stars = 0;
    bare_window(460, 240, "Rating");
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 20) {
            bare_text("How was the trip?", .style = &t->title);
            bare_row(.gap = 8, .align = BARE_CENTER, .a11y = { .role = BARE_ROLE_GROUP, .label = "Stars" }) {
                for (int k = 1; k <= 5; k++) {
                    bare_row(.id = BARE_IDI("star", k), .width = 44, .height = 44, .radius = 22, .align = BARE_CENTER, .justify = BARE_CENTER,
                             .color = k <= stars ? BARE_HEX(0xF5B83D) : t->surface, .cursor = BARE_CURSOR_HAND, .focusable = true,
                             .label = bare_fmt("%d of 5 stars", k), .a11y = { .role = BARE_ROLE_RADIO, .checked = k == stars },
                             .hover = { .border_color = t->accent }, .focus = { .border_color = t->accent }, .border = 2) {
                        BareState s = bare_this();
                        bare_text(bare_fmt("%d", k), .color = k <= stars ? BARE_BLACK : t->muted);
                        if (s.clicked || (s.focused && (bare_key_pressed(BARE_KEY_SPACE) || bare_key_pressed(BARE_KEY_ENTER)))) {
                            stars = k;
                            bare_announce(bare_fmt("Thank you for %d stars", k), false);
                        }
                    }
                }
                if (stars && bare_button("x", .label = "Remove the stars").clicked) stars = 0;
            }
            bare_text(stars ? bare_fmt("You gave %d of 5", stars) : "Not rated yet", .color = t->muted);
        }
    }
    bare_quit();
}
```
```
# rating.test
expect text "Not rated yet"
click radio "4 of 5 stars"
expect radio "4 of 5 stars" checked
expect radio "3 of 5 stars" unchecked
key tab
key space
expect radio "5 of 5 stars" checked
expect text "You gave 5 of 5"
click button "Remove the stars"
expect text "Not rated yet"
expect button "Remove the stars" gone
```
A test can press the keys and read names, roles and states. It can't hear `bare_announce`, and it runs no screen reader. Before you say that an app works with one, ask the user to try it: Narrator on Windows starts with Ctrl+Windows+Enter.

## Rules
1. **Give a name to each control that shows no words:** `.label = "Remove the stars"`. It says what the control does, not what it looks like. A slider always needs one.
2. **Tell apart what is the same.** Ten buttons called "Delete" are of no use: `.label = bare_fmt("Delete %s", name)`.
3. **All that can be clicked also works with keys:** `.focusable = true`, and in its block Space and Enter, as in the program. `bare_button`, `bare_checkbox`, `bare_slider` and `bare_list_item` do it themselves. Tab goes through them in the order in which you call them.
4. **Show where the keyboard is:** a `.focus` look, or the ring below for the whole app.
5. **Say what changes by itself:** `bare_announce("Copied 3 files", false);`, once, in the frame where it happens. Don't call it in each frame.
6. **A color alone says nothing.** Put a word beside a red dot: "Failed".

## Pieces
**A ring around what has the keyboard,** for the whole app. One line before the loop, after `bare_window`. It shows after Tab, not after a click.
```c
bare_set_focus_ring((BareFocusRing){ .color = BARE_HEX(0x79B8FF), .width = 2, .offset = 3 });
```
**A list with arrow keys and positions.** Tab comes to the list once, and the arrow keys move in it. With `.index` and `.count` the reader can say "3 of 100", and `.focused` tells it the row where the arrow keys are.
```c
bare_column(.id = BARE_ID("orders"), .width = BARE_GROW, .height = 300, .scroll = BARE_SCROLL_Y, .focusable = true, .a11y = { .role = BARE_ROLE_LIST, .label = "Orders" }) {
    int step = !bare_this().focused ? 0 : bare_key_pressed(BARE_KEY_DOWN) ? 1 : bare_key_pressed(BARE_KEY_UP) ? -1 : 0;
    if (step && selected + step >= 0 && selected + step < item_count) {
        selected += step;
        bare_scroll_to(BARE_ID("orders"), -1, selected < 4 ? 0 : selected * 40 - 130.0f, false);   /* 40: the height of a row. Below 0 it would not scroll */
    }
    for (int k = 0; k < item_count; k++) {
        bare_row(.id = BARE_IDI("order", items[k].id), .style = &bare_theme()->row, .width = BARE_GROW, .height = 40,
                 .a11y = { .role = BARE_ROLE_LIST_ITEM, .selected = k == selected, .focused = k == selected, .index = k + 1, .count = item_count }) {
            if (bare_this().clicked) selected = k;
            bare_text(items[k].name, .weight = k == selected ? BARE_BOLD : BARE_REGULAR);
        }
    }
}
```
**A slider of your own.** A screen reader can set its value: `bare_a11y_value` gives it. If `bare_slider` looks good enough, use that: it has the keys and all of this.
```c
static float level = 40;   /* static keeps it. If other places need it, declare it before the loop and not here */
bare_row(.id = BARE_ID("level"), .width = 200, .height = 16, .radius = 8, .color = bare_theme()->border, .cursor = BARE_CURSOR_HAND, .focusable = true,
         .a11y = { .role = BARE_ROLE_SLIDER, .label = "Level", .now = level, .min = 0, .max = 100 }) {
    BareState s = bare_this();
    float said;
    if (bare_a11y_value(0, &said)) level = said;
    if (s.pressed && s.rect.w > 0) level = 100 * (bare_mouse().x - s.rect.x) / s.rect.w;
    if (s.focused && bare_key_pressed(BARE_KEY_LEFT)) level -= 5;
    if (s.focused && bare_key_pressed(BARE_KEY_RIGHT)) level += 5;
    level = level < 0 ? 0 : level > 100 ? 100 : level;
    bare_box(.width = BARE_PERCENT(level), .height = 16, .radius = 8, .color = bare_theme()->accent);
}
```
**The high contrast of Windows.** Some people need it to see. Call this in the loop, before the UI. Colors that you write as numbers don't change with it: take them from `bare_theme()`.
```c
/* outside */
static void follow_contrast(void) {
    static bool asked = false, was_on = false;
    BareContrast c;
    if (!bare_every(1) && asked) return;   /* asks Windows once a second */
    asked = true;
    bool on = bare_system_contrast(&c), changed = on != was_on;
    was_on = on;
    if (!on) { if (changed) bare_set_theme(bare_theme_dark()); return; }   /* here your app's own theme */
    BareTheme t = *bare_theme_dark();
    t.background = t.surface = t.panel.color = t.card.color = t.input.color = c.window;
    t.text = t.muted = t.border = t.input.text_color = t.input.border_color = t.caption.color = c.text;
    t.accent = c.highlight;
    t.button.color = c.button, t.button.text_color = t.button.border_color = c.button_text, t.button.border = 1;
    t.button.hover.color = t.primary.color = t.primary.hover.color = c.highlight, t.primary.text_color = c.highlight_text;
    t.button.hover.text_color = c.highlight_text;
    bare_set_theme(&t);
}
```
To see it without changing Windows, set the variable `BARE_CONTRAST=dusk` (or `aquatic`, `desert`, `nightsky`) for the test, and look at the picture of `shot`.

## Fields of `.a11y`
| Field | For |
|---|---|
| `.role` | what it is: `BARE_ROLE_BUTTON`, `_LINK`, `_CHECKBOX`, `_RADIO`, `_SLIDER`, `_PROGRESS`, `_IMAGE`, `_LIST`, `_LIST_ITEM`, `_TAB_LIST`, `_TAB`, `_MENU`, `_MENU_ITEM`, `_TREE`, `_TREE_ITEM`, `_TABLE`, `_ROW`, `_CELL`, `_HEADER`, `_HEADER_ITEM`, `_GROUP`, `_DIALOG`, `_STATUS_BAR` |
| `.label` | the name. `.label` of the box itself does the same. Without one, the text in the control is its name |
| `.value` | more about a row or a bar: "Folder, 3 files" |
| `.help`, `.keys` | a longer text, and the shortcut: "Ctrl+S" |
| `.status` | what is so now: "Sorted from A to Z" |
| `.selected`, `.checked`, `.mixed` | the state. `.mixed`: some of the parts are checked |
| `.expand` | for what opens: `BARE_EXPANDED` or `BARE_COLLAPSED` |
| `.index`, `.count`, `.level` | position from 1, how many in all, and the depth in a tree |

`BARE_ROLE_DIALOG` keeps Tab inside the box, and its first text is its name. There is no role for a heading: a title is a text.

## On which system
| | Windows | Linux | macOS |
|---|---|---|---|
| screen readers | Narrator and others, through UI Automation, in each window | Orca, through AT-SPI, in one window only. Not checked with a real one | nothing yet: a screen reader finds no elements |
| `bare_announce` | works | works in that one window | does nothing |
| `bare_system_contrast` | works | always false | always false |
| keys, focus and names in `bare test` | works | works | works |

## Traps
| What you see | Repair |
|---|---|
| a control without a name in `bare tree` | `.label` on the control itself, not on something inside it |
| `.a11y.label` does nothing | it needs a `.role`. Use `.label` of the box instead |
| a disabled button still reacts | `.disabled = true` on the box. `.a11y.disabled` only tells the screen reader |
| the label in a style isn't used | `.label` and `.a11y` never come from a `.style`: write them at the box |
| Tab doesn't come to a box | `.focusable = true` |
| all rows have the same name, or the focus jumps when the list is sorted | `.id = BARE_IDI("order", items[k].id)`: the number of the thing, not of the place |
