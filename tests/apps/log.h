/* log.h: what a test app was told by its user goes into a file, a line each: the tool doesn't show what an app that passed printed.
 * The file is the last argument; without one the lines go to stdout. */
#pragma once
#include <stdarg.h>
#include <stdio.h>

static FILE *log_file;

static void log_open(int argc, char **argv) {
    if (argc > 1) log_file = fopen(argv[argc - 1], "wb");
    if (!log_file) log_file = stdout;
}

static void say(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vfprintf(log_file, fmt, args);
    va_end(args);
    fputc('\n', log_file);
    fflush(log_file);
}
