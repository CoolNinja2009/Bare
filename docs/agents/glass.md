# Glass
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). Glass is a box that bends or blurs what was drawn before it. Use it for one to five large things: a card, a bar, a dialog. Don't use it for each row of a list, because it is the slowest thing that Bare draws, and not on a window with one plain color, because there is nothing to bend.

**A card of frosted glass with two buttons of clear glass.** The colored circles are drawn first, so the glass shows them. In your app, put your picture in their place.
```c
/* player.c */
#include "bare.h"

/* What the glass bends. */
static void wallpaper(void) {
    static const struct { float x, y, size; BareColor color; } dots[] = {
        { 30, 20, 220, { 255, 92, 122, 255 } }, { 330, 10, 180, { 255, 184, 77, 255 } }, { 250, 190, 250, { 64, 156, 255, 255 } },
        { 60, 260, 150, { 52, 211, 153, 255 } }, { 210, 90, 120, { 168, 85, 247, 255 } },
    };
    for (int i = 0; i < 5; i++)
        bare_box(.position = BARE_ABSOLUTE, .x = dots[i].x, .y = dots[i].y, .width = dots[i].size, .height = dots[i].size,
                 .radius = dots[i].size / 2, .color = dots[i].color);
}

int main(void) {
    bool playing = false;
    int  song = 1;
    BareBox knob = { .width = 116, .pad = { 12, 0, 12, 0 }, .justify = BARE_CENTER, .radius = 22, .cursor = BARE_CURSOR_HAND,
                     .glass = BARE_GLASS, .hover = { .scale = 1.05f }, .press = { .scale = 0.95f }, .animate = BARE_SPRING_SNAPPY };

    bare_window(560, 460, "Player");
    while (bare_frame()) {
        bare_stack(.width = BARE_GROW, .height = BARE_GROW, .align = BARE_CENTER, .justify = BARE_CENTER) {
            wallpaper();   /* first: what is called later is in front of it */
            bare_column(.width = 340, .padding = 28, .gap = 20, .radius = 28, .glass = BARE_GLASS_FROSTED, .border = 1,
                        .border_color = BARE_RGBA(255, 255, 255, 70), .shadow = BARE_SHADOW_SOFT, .text_color = BARE_WHITE) {
                bare_text(bare_fmt("Song %d", song), .size = 28, .weight = BARE_BOLD);
                bare_text(playing ? "Playing" : "Paused");
                bare_row(.gap = 12) {
                    if (bare_button(playing ? "Pause" : "Play", .style = &knob).clicked) playing = !playing;
                    if (bare_button("Next", .style = &knob).clicked) song++;
                }
            }
        }
    }
    bare_quit();
}
```
```
# player.test
expect text "Paused"
click button "Play"
expect text "Playing"
click button "Next"
expect text "Song 2"
shot "player.png"
```
A test can't see that glass is there. Look at the picture that `shot` saves: it has the glass in it. If you can't see pictures, tell the user that nobody has looked at it.

## Pieces
**A menu in glass over a picture.** Load the picture before the loop: `BareImage image = bare_image_load("photo.jpg");`
```c
bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
    bare_box(.width = BARE_GROW, .height = BARE_GROW, .image = image, .image_fit = BARE_FIT_COVER);
    bare_row(.position = BARE_ABSOLUTE, .anchor = BARE_BOTTOM, .y = -24, .padding = 12, .gap = 8, .radius = 30, .glass = BARE_GLASS_FROSTED) {
        bare_button("Home");
        bare_button("Search");
    }
}
```
**A bar of glass over a list.** The list comes first, the bar after it, both in one stack. `.fade` lets the lower edge of the bar go out softly. The list begins with an empty box as high as the bar, so that its first row isn't under it.
```c
bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
    bare_column(.id = BARE_ID("items"), .width = BARE_GROW, .height = BARE_GROW, .scroll = BARE_SCROLL_Y) {
        bare_box(.width = BARE_GROW, .height = 64);
        for (int i = 0; i < item_count; i++) bare_list_item(items[i].name, false, .id = BARE_IDI("item", items[i].id));
    }
    bare_row(.width = BARE_GROW, .height = 64, .padding = 16, .glass = { .refraction = 0.6f, .blur = 18, .fade = 24 }) {
        bare_text("Items", .style = &bare_theme()->heading);
    }
}
```
**A round magnifier that follows the mouse.** Call it last in the outermost `bare_stack` of the window: it bends what came before it. `.passthrough` lets clicks through to what is under it.
```c
bare_box(.position = BARE_ABSOLUTE, .x = bare_mouse().x - 80, .y = bare_mouse().y - 80, .width = 160, .height = 160, .radius = 80,
         .passthrough = true, .glass = { .zoom = 1.6f, .depth = 30, .blur = BARE_ZERO }, .shadow = BARE_SHADOW_SOFT);
```
**Two drops that melt together** when they are nearer than `.merge` pixels. They must stand directly after each other in the same parent, after the picture.
```c
bare_box(.position = BARE_ABSOLUTE, .x = 40, .y = 40, .width = 200, .height = 80, .radius = 40, .glass = { .merge = 40 });
bare_box(.position = BARE_ABSOLUTE, .x = on ? 230.0f : 300.0f, .y = 40, .width = 80, .height = 80, .radius = 40, .glass = { .merge = 40 },
         .animate = BARE_SPRING_SMOOTH);
```
**Glass that comes and goes.** With `.animate`, a change of the glass glides too, also to no glass at all.
```c
bare_box(.width = 90, .height = 56, .radius = 28, .color = on ? BARE_CLEAR : BARE_WHITE, .glass = on ? BARE_GLASS : (BareGlass){ 0 },
         .animate = BARE_SPRING_SMOOTH);
```

## Fields of `.glass`
Write `.glass = BARE_GLASS` (clear), `.glass = BARE_GLASS_FROSTED` (blurred, best under text), or your own: `.glass = { .refraction = 1, .blur = 8 }`. A field that you leave out has its default.

| Field | Default | Good values | What it does |
|---|---|---|---|
| `.refraction` | 1 | 0.5 to 1.5 | how strongly the edge bends |
| `.depth` | 20 | 10 to 40 | width of the bent edge, in pixels |
| `.blur` | 2 | 12 to 24 under text | frost, in pixels. `BARE_ZERO` is perfectly clear |
| `.tint` | none | `BARE_RGBA(255, 255, 255, 30)` | color in the glass. The last number is the strength |
| `.dispersion` | 1 | 0.5 to 2 | rainbow at the edge. `BARE_ZERO`: none |
| `.shine` | 1 | 0.5 to 1.5 | light at the edge. `BARE_ZERO`: none |
| `.light` | 0 | 0 to 360 | turns that light, in degrees |
| `.zoom` | 1 | 1.2 to 2 | makes what is behind it larger |
| `.merge` | 0 | 30 to 60 | melts into the glass next to it. At most 8 boxes |
| `.fade` | 0 | 16 to 40 | the lower edge goes out over that many pixels |
| `.level`, `.liquid` | 0, none | 0 to 1, `BARE_RGBA(90, 200, 120, 60)` | how full of a liquid it is, and its color |

## On which system
| | |
|---|---|
| `.glass` on what Bare drew | Windows, Linux and macOS. On Linux checked only with a graphics driver that runs on the CPU. On macOS a real window with glass was not checked |
| `bare_window_backdrop()`: the desktop behind the window, as a picture | Windows 10 (2004) and later. Elsewhere, and in a test, it is 0, so give that box a `.color` too. While Bare looks at the desktop, the window is missing in screenshots and screen sharing. Example: `bare_stack(.width = BARE_GROW, .height = BARE_GROW, .color = BARE_HEX(0x1A1B1E), .image = bare_window_backdrop())` |

For a see-through window with glass, see [windows.md](windows.md).

## Traps
| What you see | Repair |
|---|---|
| no glass, only an empty shape | nothing is behind it: draw a picture or colors first |
| the picture is in front of the glass | the glass box must be called after the picture, in the same `bare_stack` |
| one solid color and no glass | `.color` lies on top of the glass. Leave `.color` out, or make it thin: `BARE_RGBA(255, 255, 255, 30)`. The styles `card`, `panel` and `button` of the theme have a solid color: don't use them for glass |
| the text can't be read | use `BARE_GLASS_FROSTED`, and set `.text_color` on the glass box |
| `.blur = 0` still blurs a little | 0 is the default. Write `BARE_ZERO` |
| `.glass = { .blur = BARE_ZERO }` shows no glass | one field must be more than zero: add `.refraction = 1` |
| two boxes with `.merge` don't melt | another element stands between them, they have different parents, or one that isn't the last has a `.border`, a `.color`, an `.image` or something in it. Use `.tint` for a color |
| `.tint = BARE_RGBA(...)` in a `static` variable gives an error with Visual Studio | write `{ 255, 255, 255, 30 }` there |
