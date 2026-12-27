/* asked.c: was this app started to be tested (BARE_TEST)? A file of its own, as _POSIX_C_SOURCE would hide macOS' issetugid. */
#include "headless.h"
#include <stdio.h>
#include <stdlib.h>
#if defined(__linux__)
#include <sys/auxv.h>
#elif !defined(_WIN32)
#include <unistd.h>
#endif

/* setuid, setgid and the like: the environment comes from somebody with fewer rights than the app, and a test reads and writes the files
 * that it names. Root and an elevated Windows program are not that: who started them has the same rights, and CI runs so. */
static bool has_more_rights(void) {
#if defined(_WIN32)
    return false;
#elif defined(__linux__)
    return getauxval(AT_SECURE) != 0;
#elif defined(__APPLE__)
    return issetugid() != 0;
#else
    return getuid() != geteuid() || getgid() != getegid();
#endif
}

bool bare__headless(void) {
    static int on = -1;
    if (on < 0) {
        const char *v = getenv("BARE_TEST");
        on = v && *v;
        if (on && has_more_rights()) {
            on = 0;   /* the other BARE_TEST_* variables are only read in a test */
            fprintf(stderr, "bare: BARE_TEST is ignored: this program has more rights than who started it (setuid or setgid)\n");
        }
    }
    return on;
}
