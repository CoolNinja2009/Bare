/* Prints 5 MB and what looks like the end of a report, then crashes. */
#include "bare.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    printf("the first line\n");
    for (int i = 0; i < 100000; i++) printf("line %06d of a lot of text that nobody reads\n", i);
    fprintf(stderr, "to stderr\n");
    if (!bare_window(200, 100, "Noisy")) return 1;
    bare_frame();
    printf("begin\ndone\n");
    fflush(stdout);
    volatile int *nowhere = NULL;
    *nowhere = 1;
    return 0;
}
