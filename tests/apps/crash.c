/* Crashes in its second frame. crash abort: with abort(). crash late: after its loop, while closing. */
#include "bare.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void crash(void) {
    volatile int *nowhere = NULL;
    *nowhere = 1;
}

int main(int argc, char **argv) {
    const char *how = argc > 1 ? argv[1] : "";
    if (!bare_window(200, 100, "Crash")) return 1;
    for (int frame = 0; bare_frame(); frame++) {
        if (frame == 0 || !strcmp(how, "late")) continue;
        if (!strcmp(how, "abort")) abort();
        crash();
    }
    if (!strcmp(how, "late")) {
        printf("the last words\n");
        fflush(stdout);
        crash();
    }
    bare_quit();
    return 0;
}
