/* timing.h: bare time (time.c). */
#pragma once
#include <stdbool.h>

struct Options;

int  bare_measure(const struct Options *o);   /* the exit code */
bool bare_time_summary(const double *ms, int n, double *median, double *low, double *high);   /* false: there are none, or no memory */
