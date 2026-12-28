/* spawn.h: starts an app, limits its time and says how it ended; and the few file calls that differ between systems.
 * All text is UTF-8. */
#pragma once
#include <stdbool.h>
#include <stdio.h>

typedef struct BareSpawn {
    const char *exe;
    const char *const *args;    /* without the program's own name */
    int arg_count;
    const char *const *env;     /* "NAME=value"; "NAME=" removes it */
    int env_count;
    const char *output;         /* file for stdout and stderr */
    double timeout;             /* real seconds for the whole launch */
    /* Asked every 50 ms. After its first true the app has 5 s to end, whatever is left of the timeout. NULL: never. */
    bool (*over)(void *user);
    void *user;
} BareSpawn;

typedef struct BareSpawnResult {
    bool started, timed_out, crashed;   /* timed_out: it was still running and got killed */
    int exit_code;
    double started_at;          /* bare__clock, right before the start */
    bool interrupted;           /* Ctrl+C and the like: the app was killed, or not even started */
    bool perhaps_abort;         /* Windows, exit code 3: a crash if the app hadn't opened a window yet. `why` is set */
    char why[200];              /* why it didn't start, or what kind of crash */
    char note[200];             /* something the user should know, or empty */
} BareSpawnResult;

/* Returns when the app is gone. The processes it started are killed too: on Windows they are gone by then, elsewhere they were only
 * sent SIGKILL, and one that made a session of its own (setsid) escapes. One at a time. */
BareSpawnResult bare_spawn(const BareSpawn *s);

/* Between these two, what would end this tool (Ctrl+C, the terminal closes) only sets a flag for bare_spawn, so that no app and no
 * temporary folder stays behind. Only kill -9 and its like still can do that. */
void bare_hold_stop(void);
void bare_release_stop(void);

/* The computer's file cache (bare time --cold). bare_may_empty_cache changes nothing outside this process and asks nobody for rights.
 * bare_empty_cache slows every program for a while: only when the user asked for it and the first one said yes. False: it failed. */
bool bare_may_empty_cache(void);
bool bare_empty_cache(void);

/* The program argv[from] with the arguments after it, as this process got them and with its own stdin, stdout and stderr, and no more than
 * that: what it starts lives on (cl's mspdbsrv). Ctrl+C ends both. output: NULL, or a file for stdout and stderr; then stdin is empty.
 * Returns its exit code, 127 when it couldn't be started; that is said on stderr, but not with an output. *stopped: Ctrl+C or a signal
 * ended it. */
int bare_run_rest(int from, char *const *argv, const char *output, bool *stopped);

char **bare_arguments(int *argc, char **argv);        /* main's, in UTF-8; never freed */
FILE  *bare_open(const char *path, const char *mode);
bool   bare_is_file(const char *path);
bool   bare_current_folder(char *out, int cap);       /* its full path; false: it isn't known or doesn't fit */
bool   bare_make_folder(char *out, int cap);          /* a new, empty temporary folder; its full path */
bool   bare_new_folder(const char *path);             /* its parent is there; false: it couldn't be made, or was there already */
/* With everything in it. A link in it is deleted and never followed, so nothing outside is touched. Tries for 2 s: a virus scanner can
 * hold a new file for a moment, and a killed process can take one to be gone. False: something is left. */
bool   bare_delete_folder(const char *path);
