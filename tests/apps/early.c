/* Ends before any frame, and prints its arguments. The ways to end, each with its own exit code: early frame N: after its first frame.
 * early code N: after the test. early exit N: before it opens a window. */
#include "bare.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *how = argc > 1 ? argv[1] : "";
    int code = argc > 2 ? atoi(argv[2]) : 0;
    for (int i = 1; i < argc; i++) printf("[%s]\n", argv[i]);
    if (!strcmp(how, "exit")) return code;
    if (strcmp(how, "frame") && strcmp(how, "code")) return 0;
    if (!bare_window(200, 100, "Early")) return 1;
    bool more = bare_frame();
    while (more && !strcmp(how, "code")) more = bare_frame();
    bare_quit();
    return code;
}
