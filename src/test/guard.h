/* guard.h: one thread at a time in the driver (guard.c). exit() runs its handlers on the thread that called it, while the main one can be in
 * the middle of a turn. */
#pragma once
#include <stdbool.h>

void bare__guard_start(void);   /* once, before the rest */
/* The same thread can take it again: Bare can have a message in the middle of a turn. */
void bare__guard_take(void);
void bare__guard_give(void);
/* For the thread that ends the process: it is the next one, whoever waits. false: after 2 s it still isn't free. Without a limit both could
 * wait forever, as the C runtime has a lock of its own while it exits, and the main thread can need that one too. */
bool bare__guard_take_last(void);
