# Agents, please read this file and do what it tells

```c
/* clock.c */
#include "bare.h"

int main(void) {
    int  seconds = 0;
    bool running = false;

    bare_window(420, 300, "Clock");
    while (bare_frame()) {
        if (running && bare_every(1)) seconds++;

        bare_column(.width = BARE_GROW, .height = BARE_GROW, .padding = 24, .gap = 16,
                    .align = BARE_CENTER, .justify = BARE_CENTER) {
            bare_text(bare_fmt("Seconds: %d", seconds), .size = 28);
            bare_row(.gap = 8) {
                if (bare_button("Start", .disabled = running).clicked) running = true;
                if (bare_button("Stop", .disabled = !running).clicked) running = false;
            }
        }
    }
    bare_quit();
    return 0;
}
```

```
# clock.test
wait 2
expect text "Seconds: 0"
click button "Start"
wait 3.5
click button "Stop"
expect text "Seconds: 3"
wait 2
expect text "Seconds: 3"
```
