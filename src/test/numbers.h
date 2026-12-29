/* numbers.h: a text with another number than the script expects: why that may be, from how the number changed frame by frame (numbers.c).
 * Only the texts that a check of the script asks for are watched, but for their digits. */
#pragma once
#include "script.h"
#include "target.h"

bool bare__same_but_digits(const char *a, const char *b);        /* "Time: 0 s" and "Time: 1 s" */
bool bare__same_but_numbers(const char *a, const char *b);       /* also "Left: 2" and "Left: -1" */
void bare__numbers_begin(const BareCommand *c);                  /* a command starts */
/* Around the script's part of a turn. look: the last frame is there to be seen; from: the running command, or the next one. drew: what the
 * coming frame is for. wait: what the app would sleep for, input: the frame has events of the mouse, the keyboard or another. */
void bare__numbers_look(const BareScript *s, int from);
void bare__numbers_drew(double wait, double passed, bool input);
void bare__numbers_real(void);                                  /* the running check has let its virtual time pass, and waits in real time now */
/* The hint about text s of the window if its number was counted in every frame, NULL: it wasn't. It stays until the next call. wanted: the same text
 * with the number that it should have. */
const char *bare__numbers_ran_away(void *window, const BareSeen *s, const char *wanted);
/* The hint about text s of the window, which c has waited for in vain, NULL: nothing to say. It stays until the next call. slept: the app
 * drew nothing meanwhile. */
const char *bare__numbers_hint(void *window, const BareSeen *s, bool slept);
