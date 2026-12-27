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
    long hard_faults;           /* -1 = unknown */
    bool interrupted;           /* Ctrl+C: the app was killed */
    char why[200];              /* why it didn't start, or what kind of crash */
    char note[200];             /* something the user should know, or empty */
} BareSpawnResult;

/* Returns when the app and every process it started are gone. One at a time. */
BareSpawnResult bare_spawn(const BareSpawn *s);

char **bare_arguments(int *argc, char **argv);        /* main's, in UTF-8; never freed */
FILE  *bare_open(const char *path, const char *mode);
bool   bare_is_file(const char *path);
bool   bare_make_folder(char *out, int cap);          /* a new, empty temporary folder; its full path */
void   bare_delete_file(const char *path);            /* also when it isn't there */
bool   bare_delete_folder(const char *path);          /* only when it is empty */
