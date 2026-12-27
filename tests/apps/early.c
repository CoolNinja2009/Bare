/* Ends before any frame, and prints its arguments. early frame: after its first frame. early code: with exit code 7 after the test. */
#include "bare.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) printf("[%s]\n", argv[i]);
    if (argc < 2 || (strcmp(argv[1], "frame") && strcmp(argv[1], "code"))) return 0;
    if (!bare_window(200, 100, "Early")) return 1;
    bool more = bare_frame();
    while (more && !strcmp(argv[1], "code")) more = bare_frame();
    bare_quit();
    return strcmp(argv[1], "code") ? 0 : 7;
}
