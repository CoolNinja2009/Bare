/* Plays a compiler for tests/cc.cmake: it writes down each run and says what it was given. Its last argument is how it ends. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *log = getenv("FAKE_LOG");
    FILE *f = log ? fopen(log, "a") : NULL;
    char line[80];
    if (f) fprintf(f, "run\n"), fclose(f);
    for (int i = 1; i < argc; i++) printf("[%s]\n", argv[i]);
    if (fgets(line, sizeof line, stdin)) printf("stdin: %s\n", line);
    fflush(stdout);
    fprintf(stderr, "main.c:1:1: error: call to undeclared function 'bare_label'\n");
    return argc > 1 ? atoi(argv[argc - 1]) : 0;
}
