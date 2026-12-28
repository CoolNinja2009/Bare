/* advice.h: from what a C compiler printed to a hint with names that exist. */
#pragma once
#include <stdio.h>

/* At most three hints to `out`, the first error first. output: what the compiler printed; header: the path of bare.h; args: the
 * compiler's arguments, as in main, or NULL. Nothing is written about what it isn't sure of. */
void bare_advise(FILE *out, const char *output, const char *header, char *const *args);
