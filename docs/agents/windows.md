# Several windows, and windows without a frame
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). Use a second window for tools that stay open beside the first one, or for a small bar on the desktop. Don't use one for a question or a menu: `dialog.c` in the guide shows them in the same window, which works on every system.

**A note with a window for its settings.** All windows are in one loop and use the same variables. `if (bare_use(tools))` says: what follows goes into that window.
```c
/* inspector.c */
#include "bare.h"

int main(void) {
    int  size = 24;
    bool bold = false;
    BareWindow tools = 0;   /* 0: there is no window */
    bare_window(520, 320, "Note");
    while (bare_frame()) {
        /* The main window comes first, before any bare_use. */
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
            if (bare_button("Settings").clicked) {
                if (bare_window_open(tools)) bare_window_focus(tools);
                else tools = bare_window_new(.width = 300, .height = 200, .title = "Settings");
            }
            bare_text(bare_fmt("This text has %d pixels", size), .size = (float)size, .weight = bold ? BARE_BOLD : BARE_REGULAR);
        }
        bool done = false;
        if (bare_use(tools)) {
            bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16) {
                bare_slider(&size, 12, 60, .label = "Size", .width = BARE_GROW);
                bare_checkbox("Bold", &bold);
                done = bare_button("Done").clicked;
            }
        }
        if (done) bare_window_free(tools);   /* after its last }, never in it */
    }
    bare_quit();
}
```
```
# inspector.test
click button "Settings"
window "Settings"
click slider "Size"
expect slider "Size" value "36"
click checkbox "Bold"
expect checkbox "Bold" checked
window "Note"
expect text "This text has 36 pixels"
window "Settings"
click button "Done"
window "Note"
click button "Settings"
window "Settings"
expect slider "Size" value "36"
close
window "Note"
expect text "This text has 36 pixels"
```
**In a test,** `window "Settings"` stands before the commands for that window. It takes the full `.title`. The commands after it go there until the next `window` line. `close` presses the close button of that window. The test begins in the first window. Give each window a title of its own, also one without a title bar.

A test can't see where a window is on the desktop, which one is on top, or what is behind a see-through one.

## Rules
1. The main window comes first in the loop. Each other window has one `if (bare_use(w)) { ... }` in each frame. Always write the `if`: it is false when that window is closed, hidden or has nothing new.
2. When the user closes the main window, the app ends. When the user closes another one, `bare_window_open(w)` becomes false and its handle is dead: make a new one with `bare_window_new`.
3. `bare_window_free(w)` stands after the `}` of the window's rows and columns.
4. Images, fonts, sounds and the theme are loaded once and work in all windows. `bare_mouse`, `bare_window_size` and `bare_key_pressed` are about the window that is in use now.

## Pieces
**A window without the system's title bar.** Draw your own: `.window_drag` makes a row that moves the window. Buttons in it still work.
```c
/* outside */
/* True if the close button was clicked. */
static bool title_bar(const char *title) {
    bool close = false;
    bare_row(.width = BARE_GROW, .height = 40, .pad = { 0, 8, 0, 16 }, .gap = 4, .align = BARE_CENTER, .window_drag = true, .color = bare_theme()->surface) {
        bare_text(title);
        bare_box(.width = BARE_GROW);
        if (bare_button("-", .label = "Minimize").clicked) bare_window_minimize();
        if (bare_button("+", .label = "Maximize").clicked) bare_window_maximize();
        if (bare_button("x", .label = "Close").clicked) close = true;
    }
    return close;
}
```
Before the outermost column write `bool close = false;`, first in the column `close = title_bar("Notes");`, and after its `}` `if (close) bare_window_close();`. In a window with a handle that last line is `if (close) bare_window_free(w);`. Open the main window with this in place of `bare_window`:
```c
bare_window_with(.width = 900, .height = 600, .title = "Notes", .frameless = true, .min_width = 480, .min_height = 320);
```
**A bar on top of all other windows** that never takes the keyboard. Before the loop, after `bare_window`: `BareWindow w = make_bar();`. In the loop, after the main window's UI: `bar(w);`
```c
/* outside */
static BareWindow make_bar(void) {
    return bare_window_new(.width = 420, .height = 64, .title = "Bar", .frameless = true, .transparent = true, .topmost = true,
                           .no_focus = true, .no_taskbar = true, .anchor = BARE_TOP, .y = 8);
}
static void bar(BareWindow w) {
    if (bare_use(w)) {
        bare_row(.width = BARE_GROW, .height = BARE_GROW, .radius = 32, .pad = { 0, 16, 0, 24 }, .align = BARE_CENTER,
                 .color = BARE_RGBA(20, 22, 28, 235), .text_color = BARE_WHITE) {
            bare_text("Always on top");
        }
    }
}
```
Make it only as large as what it shows. A see-through window costs by its size, each time it changes.

**Ask before the app closes with unsaved work.** With the guard on, the close button doesn't close the main window. It only makes `bare_window_close_asked()` true once.
```c
static bool ask = false;
bare_window_guard_close(on);   /* on: there is unsaved work */
if (bare_window_close_asked()) ask = true;
if (ask && bare_button("Close without saving").clicked) bare_window_close();   /* this always closes */
if (ask && bare_button("Keep it open").clicked) ask = false;
```
**An app that has only windows with a handle** has no `bare_window`. It must end the loop itself: `if (!bare_window_open(win)) bare_quit_loop();`

## Options of `bare_window_new` and `bare_window_with`
| Option | What it does |
|---|---|
| `.width`, `.height`, `.title` | as in `bare_window` |
| `.min_width`, `.min_height`, `.fixed` | how small the user can make it; `.fixed = true`: the user can't change the size |
| `.frameless` | no title bar and no border |
| `.anchor`, `.x`, `.y`, `.monitor` | where it is: `BARE_TOP`, `BARE_BOTTOM_RIGHT`, `BARE_MIDDLE` and so on, moved by `.x` to the right and `.y` down. `BARE_TOP_LEFT` needs an `.x` or `.y` too, or the system chooses the place |
| `.topmost`, `.no_focus`, `.no_taskbar` | above all windows; never takes the keyboard; isn't in the taskbar |
| `.hidden` | made, but not shown until `bare_window_show(w, true)` |
| `.transparent` | what isn't drawn is see-through. In the main window add `bare_background(BARE_RGBA(0, 0, 0, 0));` |
| `.desktop_glass` | with `.transparent`: a box with `.glass` bends the desktop behind the window. While Bare looks at the desktop, the window is missing in screenshots and screen sharing |
| `.no_snapshot` | Bare keeps a picture of the main window for a fast start. `true` for an app that shows private things |

For a window with a handle: `bare_window_show`, `bare_window_shown`, `bare_window_focus`, `bare_window_focused`, `bare_window_resize`, `bare_window_anchor`, `bare_window_place`, `bare_window_rect`. At most 64 windows. `bare_monitors` lists the monitors. [docs/GUIDE.md](../GUIDE.md#14-several-windows) shows them all, and a popup.

## On which system
| | Windows | Linux | macOS |
|---|---|---|---|
| several windows, title bar of your own | works | not checked on a real desktop | not checked |
| `.topmost`, `.no_focus`, `.no_taskbar` | works | not checked | not checked |
| `.transparent` | works | opaque | not checked |
| `.desktop_glass`, `bare_window_backdrop` | works | nothing behind the glass | nothing behind the glass |
| `bare_window_blur` | Windows 11 | returns false | returns false |
| `.click_through`, `bare_window_native` | works | does nothing, NULL | does nothing, NULL |
| screen readers | every window | only one window: don't make a second one if your users need them | none |

An app that links `bare_rt` has one window only.

## Traps
| What you see | Repair |
|---|---|
| what belongs to the main window is in the other one | it is called after a `bare_use`. Move it before the first one |
| a new window opens with each click | keep the handle in a variable before the loop, and ask `bare_window_open(w)` first |
| `container opened at ... was never closed` | `bare_window_free` or `bare_use` stands in a `{ }` of a row or column: move it after the `}` |
| the other window never changes | a clock in it needs its own `bare_every(1)`, in its `if (bare_use(w))` |
| the see-through main window is dark | `bare_background(BARE_RGBA(0, 0, 0, 0));` in each frame |
| `no element matches`, but the element is in the other window | `window "Title"` before that line |
