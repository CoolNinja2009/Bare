# Two programs whose tests must fail

Not because of the programs: `tests/CMakeLists.txt` expects what is said about their scripts, with this page's line.

```c
/* fails.c */
#include "bare.h"

int main(void) {
    bare_window(300, 200, "Fails");
    while (bare_frame()) bare_text("Hi");
    bare_quit();
    return 0;
}
```

```
# fails.test
expect text "Hi"

expect text "Ho"
```

A note says that a check proves less than it seems to:

```c
/* notes.c */
#include "bare.h"

int main(void) {
    bare_window(300, 200, "Notes");
    while (bare_frame()) bare_text("Hi");
    bare_quit();
    return 0;
}
```

```
# notes.test
expect text "Ho" absent
```
