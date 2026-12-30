# Movement
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). Use movement to show what changed: a panel opens, a card gets another place, a message goes away. Don't use it for text that a user types or for numbers that change each second.

There is one rule: set the new value, and give the element `.animate`. Bare moves it there from where it is now, also when the value changes again on the way. You write no loop and no timer.

**A list where a favorite glides to the top, a panel that opens, and a message that fades away.**
```c
/* favorites.c */
#include "bare.h"

int main(void) {
    const char *names[4] = { "Lisbon", "Oslo", "Kyoto", "Lima" };
    int  order[4] = { 0, 1, 2, 3 };   /* which city is at each place */
    bool help = false;
    double since = -10;   /* when a city was clicked */
    bare_window(420, 460, "Cities");
    while (bare_frame()) {
        const BareTheme *t = bare_theme();
        double age = bare_time() - since;
        int top = -1;
        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 12) {
            if (bare_button("Help").clicked) help = !help;
            /* The panel is always called: only its height changes. The text in it is called only while it is open. */
            bare_column(.width = BARE_GROW, .height = help ? 56 : BARE_ZERO, .clip = true, .radius = 12, .color = t->surface, .animate = BARE_SPRING_SMOOTH) {
                if (help) bare_row(.padding = 16) { bare_text("Click a city to put it first."); }
            }
            bare_column(.width = BARE_GROW, .gap = 8) {
                for (int place = 0; place < 4; place++)
                    if (bare_button(names[order[place]], .id = BARE_IDI("city", order[place]), .width = BARE_GROW,
                                    .animate = BARE_SPRING_SNAPPY, .animate_layout = BARE_SPRING_SMOOTH).clicked) top = place;
            }
            /* The message fades out after 3 seconds, and 0.4 seconds later it isn't called any more. */
            if (age < 3.4) {
                bare_row(.opacity = age < 3 ? 1 : BARE_ZERO, .animate = BARE_EASE(0.3f, BARE_EASE_OUT)) {
                    bare_text(bare_fmt("%s is first", names[order[0]]), .color = t->muted);
                }
                bare_wake_in(0.2f);   /* or the app sleeps and the three seconds never end */
            }
        }
        if (top >= 0) {
            int city = order[top];
            for (int i = top; i > 0; i--) order[i] = order[i - 1];
            order[0] = city;
            since = bare_time();
        }
    }
    bare_quit();
}
```
```
# favorites.test
click button "Help"
expect text "Click a city to put it first."
click button "Kyoto"
expect text "Kyoto is first"
wait 4
expect text "Kyoto is first" gone
click button "Help"
expect text "Click a city to put it first." gone
```
A test sees where things are when the movement is over, not the way there. In a test an animation takes no real time.

## Pieces
**Hover and press.** The buttons of Bare do this already. For a box of your own:
```c
bare_row(.id = BARE_ID("photo"), .label = "Open the photo", .padding = 16, .radius = 12, .color = bare_theme()->surface,
         .cursor = BARE_CURSOR_HAND, .hover = { .scale = 1.03f, .offset = { 0, -4 } }, .press = { .scale = 0.97f },
         .animate = BARE_SPRING_SNAPPY) {
    bare_text("Photo");
    if (bare_this().clicked) open = true;
}
```
**A switch.** The knob is at the other end when `on` changes, so it slides there.
```c
bare_row(.id = BARE_ID("wifi"), .a11y = { .role = BARE_ROLE_CHECKBOX, .label = "Wi-Fi", .checked = on }, .width = 52, .height = 30, .radius = 15,
         .padding = 3, .justify = on ? BARE_END : BARE_START, .color = on ? bare_theme()->accent : bare_theme()->border,
         .cursor = BARE_CURSOR_HAND, .focusable = true, .animate = BARE_SPRING_SNAPPY) {
    BareState s = bare_this();
    if (s.clicked || (s.focused && bare_key_pressed(BARE_KEY_SPACE))) on = !on;
    bare_box(.width = 24, .height = 24, .radius = 12, .color = BARE_WHITE, .animate = BARE_SPRING_SNAPPY);
}
```
**Something new that fades in.** The first frame of an element never moves. So call it once with the start value, and in the next frame with the end value. `shown` is a `static bool` or stands before the loop.
```c
static bool shown = false;
if (open) {
    bare_column(.style = &bare_theme()->card, .opacity = shown ? 1 : BARE_ZERO, .offset = { 0, shown ? 0 : 16.0f }, .animate = BARE_SPRING_SMOOTH) {
        bare_text("Hello");
    }
}
if (shown != open) { shown = open; bare_wake(); }
```
**Something that fades out before it is gone.** It can only move as long as you call it. So keep calling it for the time of the movement. `.disabled` stops clicks on it on its way out.
```c
static double closed = -1;   /* when it was closed */
if (open || bare_time() - closed < 0.3) {
    bare_row(.opacity = open ? 1 : BARE_ZERO, .disabled = !open, .gap = 12, .animate = BARE_EASE(0.3f, BARE_EASE_OUT)) {
        bare_text("Saved");
        if (bare_button("Hide").clicked) { open = false; closed = bare_time(); }
    }
    if (!open) bare_wake_in(0.1f);   /* so that a frame comes in which it isn't called */
}
```
**Movement without end,** such as a spinner. You compute the place from the time, and `bare_continuous(true)` makes Bare draw all the time. The first line is called in each frame, also when `loading` is false: it turns the drawing off again.
```c
bare_continuous(loading);
if (loading) {
    bare_row(.gap = 6) {
        for (int i = 0; i < 3; i++)
            bare_box(.width = 10, .height = 10, .radius = 5, .color = bare_theme()->accent, .opacity = (int)(bare_time() * 4) % 3 == i ? 1 : 0.3f,
                     .animate = BARE_EASE(0.2f, BARE_LINEAR));
    }
}
```

## Values
| Write | For |
|---|---|
| `.animate = BARE_SPRING_SNAPPY` | buttons, switches, hover: about 0.2 seconds |
| `.animate = BARE_SPRING_SMOOTH` | panels, cards, bars: about 0.35 seconds, never goes too far |
| `.animate = BARE_SPRING_BOUNCY` | one playful thing: goes too far and swings back |
| `.animate = BARE_SPRING(0.5f, 0.8f)` | your own: seconds, then 1 for no swing or less for more |
| `.animate = BARE_EASE(0.2f, BARE_EASE_OUT)` | colors and opacity. Also `BARE_LINEAR`, `BARE_EASE_IN`, `BARE_EASE_IN_OUT`, `BARE_BEZIER(0.2f, 0, 0, 1)` |
| `.animate_layout = BARE_SPRING_SMOOTH` | only place and size. It wins over `.animate` for these |
| `.animate_layout = BARE_INSTANT` | place and size jump, the rest of `.animate` moves |

These move: place, `.width`, `.height`, `.color`, `.border`, `.border_color`, `.text_color`, `.radius`, `.shadow`, `.opacity`, `.scale`, `.offset`, `.glass`. On a `bare_text` the color and `.opacity` move. To move a text to another place, put a row around it.
`.scale` and `.offset` don't push the neighbors away. `.width` and `.height` do.

It works on Windows, Linux and macOS.

## Traps
| What you see | Repair |
|---|---|
| it jumps to its new place | it needs an id that belongs to the thing, not to the place: `.id = BARE_IDI("city", city)`, and `.animate_layout` |
| the box glides, but what is in it jumps in size | give the boxes in it `.animate_layout` too |
| it doesn't come in, it is just there | see "fades in" above |
| `.opacity = 0` shows it fully | 0 is the default. Write `BARE_ZERO`. The same for `.height` and `.scale` |
| a closed panel still shows its content | `.clip = true` on the panel |
| a message stays forever | the app sleeps: `bare_wake_in(0.2f)` while it is shown, or `bare_every(1)` |
| `gone` fails in a test: `it is still there, only out of sight` | it is in a closed panel. Call it only while the panel is open: `if (help)` |
| `note still animating after 5 seconds` in a test | something moves without end. If it shouldn't, turn `bare_continuous(true)` off when the work is done |
