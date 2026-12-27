/* clock.h: one clock for the bare tool and the app it starts, so times from both can be compared. */
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <time.h>   /* the includer asks for POSIX first (_POSIX_C_SOURCE) */
#endif

/* Seconds since the computer started, more or less. Both clocks belong to the system, not to a process. */
static inline double bare__clock(void) {
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
#endif
}
