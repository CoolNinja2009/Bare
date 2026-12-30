# What must not build

Each has one warning that has to be an error, and the error has to name this page and the right line: see `tests/CMakeLists.txt`.

```c
/* broken.c */
#include "bare.h"

int main(void) {
    bare_window(300, 200, "Broken");
    while (bare_frame()) {
        int unused = 1;
        bare_text("Hi");
    }
    bare_quit();
    return 0;
}
```

```
# broken.test
expect text "Hi"
```

The piece with the mistake comes after two others, so that a line lost on the way shows:

```c
/* outside */
static void part(const char *title) {
    bare_text(title);
}
```

```c
part("One");
```

```c
part("Two");
if (count = 3) save();
```
