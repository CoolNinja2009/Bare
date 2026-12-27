/* timing.h: bare time (time.c). */
#pragma once
#include <stdbool.h>
#include <stddef.h>

struct Options;

int  bare_measure(const struct Options *o);   /* the exit code */
bool bare_time_summary(const double *ms, int n, double *median, double *low, double *high);   /* false: there are none, or no memory */
void bare_time_state(bool cold, double reads, char *out, size_t cap);   /* what the median of the disk reads says of the starts. -1: unknown */
