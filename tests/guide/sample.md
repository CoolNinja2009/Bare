# A sample page

Every rule of the checker (`tests/guide.cmake`) in one page. It is checked like the guide itself.

## How a page is written

A complete program is a fence whose first line is its name. The next fence is its test.

```c
/* sample.c */
#include "bare.h"
#include <string.h>

/* What a list of CMake would break: ; [ ] ]] [=[ and what it would replace: ${PATH} @text@ $<1:x> %20 \; # */
static const char *lines[] = { "a;b", "[c]", "back\\slash", "#" };

int main(void) {
    int  at = 0;
    char all[64] = "";

    for (int i = 0; i < 4; i++) {
        strcat(all, lines[i]);
        strcat(all, i < 3 ? "\n" : "");
    }
    bare_window(400, 300, "Sample; [1]");
    while (bare_frame()) {
        bare_column(.padding = 16, .gap = 8) {
            bare_text(lines[at], .size = 20);
            bare_text(all, .size = 12);
            if (bare_button("Next", .style = &bare_theme()->primary).clicked) at = (at + 1) % 4;
        }
    }
    bare_quit();
    return 0;
}
```

There can be words, and a comment, between the two.

<!-- A comment isn't checked: bare_nope, [nowhere](nowhere.md). It can hold a fence:
```c
this is no C
```
-->

```
# sample.test
expect text "a;b"
click button "Next"
expect text "[c]"
click button "Next"
expect text "back\\slash"
click button "Next"
expect text "#"
```

## Pieces

Any other C is a piece. It is compiled inside a frame, with the variables of [piece.h](piece.h):

```c
bare_row(.gap = 8) {
    if (bare_button("Save", .disabled = !on).clicked) save();
    bare_text(bare_fmt("%d; [%s]", count, items[0].name), .size = 20);
}
```

What stands outside a function says so, and the pieces after it can use it:

```c
/* outside */
static void card(const char *title) {
    bare_column(.padding = 12) bare_text(title, .size = 14);
}
```

```c
int count = 3;
card(bare_fmt("%d cards", count));
```

What is shown because it is wrong isn't compiled:

```c
/* wrong */
bare_box(.color = "red", .padding = {8, 16});
```

## Links

[This page](sample.md), [a part of it](#how-a-page-is-written), [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md),
[what counts as visible](../../docs/TESTING.md#limits), [the folder](../../docs/), [the web](https://example.com/nowhere).
