/* guard.c: see guard.h. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* clock_gettime of thread.h */
#endif
#include "guard.h"
#include "clock.h"
#include "../thread.h"
#include "bare.h"
#include <stdio.h>

#ifdef _MSC_VER
#define THREAD_LOCAL __declspec(thread)
#else
#define THREAD_LOCAL _Thread_local
#endif
#define LAST_S 2.0

static Lock key;
static Cond changed;
static bool taken, leaving;        /* under key */
static THREAD_LOCAL int depth;

void bare__guard_start(void) {
    char text[16];
    lock_init(&key);
    cond_init(&changed);
    snprintf(text, sizeof text, "%g", 0.5);   /* MinGW calls atexit for the first one, which waits for a thread that is in exit() */
}

void bare__guard_take(void) {
    if (depth++) return;
    lock(&key);
    while (taken || leaving) cond_wait(&changed, &key);
    taken = true;
    unlock(&key);
}

void bare__guard_give(void) {
    if (--depth) return;
    lock(&key);
    taken = false;
    cond_all(&changed);
    unlock(&key);
}

bool bare__guard_take_last(void) {
    if (depth) { depth++; return true; }
    bare_wake();                   /* a driver that rests */
    double end = bare__clock() + LAST_S, left;
    lock(&key);
    leaving = true;
    while (taken && (left = end - bare__clock()) > 0) cond_wait_ms(&changed, &key, (int)(left * 1000) + 1);
    bool ok = !taken;
    if (ok) taken = true, depth = 1;
    leaving = false;
    unlock(&key);
    return ok;
}
