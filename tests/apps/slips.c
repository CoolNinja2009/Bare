/* What is untidy but works, and formats that are right everywhere. bare_add_app must build it. */
#include "bare.h"
#include <stdio.h>
#include <string.h>

#if defined(__GNUC__)
__attribute__((warn_unused_result))   /* as fgets and system have it on Linux in a Release build */
#endif
static int answer(void) { return 42; }

int main(void) {
    int unused = 3;
    char name[64] = "", row[16];
    long long big = 5000000000;
    bare_window(200, 100, "Slips");
    while (bare_frame()) {
        bare_input(name, sizeof name);
        snprintf(row, sizeof row, "%s", name);   /* cut at 15 letters */
        bare_text(row);
        bare_text(bare_fmt("%zu letters", strlen(name)));
        bare_textf("%lld %zu", big, sizeof big);
        bare_box(.width = 50, .height = 50, .opacity = 0.5);
        answer();
    }
    bare_quit();
}
