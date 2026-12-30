/* What is untidy but works, and formats that are right everywhere. bare_add_app must build it. */
#include "bare.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#if defined(__GNUC__)
__attribute__((warn_unused_result))   /* as fgets and system have it on Linux in a Release build */
#endif
static int answer(void) { return 42; }

typedef enum Page { PAGE_HOME, PAGE_NEWS, PAGE_HELP } Page;

/* The file is read as UTF-8, whatever the computer's language is. */
_Static_assert(sizeof L"é" == 2 * sizeof(wchar_t), "é is one letter");

int main(void) {
    Page page = PAGE_HOME;
    int unused = 3;
    char name[64] = "", row[16];
    long long big = 5000000000;
    const char *names[1] = { "a" };
    char *first = names[0];   /* no bug for certain: a warning */
    unsigned char *bytes = name;
    bare_window(200, 100, "Slips");
    while (bare_frame()) {
        bare_input(name, sizeof name);
        snprintf(row, sizeof row, "%s", name);   /* cut at 15 letters */
        bare_text(row);
        bare_text(first);
        bare_text(bare_fmt(""));   /* a place that is empty for now */
        bare_textf(row);   /* works until there is a % in it */
        bare_text(bare_fmt("%zu letters", strlen(name)));
        bare_textf("%lld %zu", big, sizeof big);
        bare_box(.width = 50, .height = 50, .opacity = 0.5);
        answer();
        switch (page) {   /* PAGE_HELP is missing */
        case PAGE_HOME: bare_text("Home"); break;
        case PAGE_NEWS: bare_text("News"); break;
        }
        if ((bytes[0] == 1)) page = PAGE_NEWS;
    }
    bare_quit();
}
