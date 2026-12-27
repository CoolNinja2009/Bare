/* launch.h: one run of the app, for all of the tool's words: its temporary folder, its environment and its report. */
#pragma once
#include "report.h"
#include "spawn.h"
#include <stddef.h>

enum { PASSED, FAILED, COULD_NOT_RUN };   /* the tool's exit codes */

#define LAST_TREE "\ntree\n"   /* what bare tree adds to the commands */

typedef struct Options {
    const char *app, *script, *commands;
    double timeout, scale;      /* scale and width 0: not given */
    int width, height;
    const char *const *args;
    int arg_count;
    bool tree, all, gpu, keep_profile;
    bool time, cpu, cold;       /* bare time */
    int runs;                   /* 0: not given */
    double max;                 /* ms; 0: not given */
    const char *home;           /* bare_new_home's, for more than one run. NULL: each run gets a new one */
    bool ends;                  /* the last command is expect exit */
} Options;

typedef struct BareLaunch {
    BareSpawnResult end;
    BareReport report;
    char folder[4096];          /* empty: there is none */
    char *output;               /* the file with what the app printed */
} BareLaunch;

int   refuse(const char *what, const char *about);   /* says it and returns COULD_NOT_RUN */
char *join(const char *a, const char *b);            /* free it */
void  bare_say_left_out(void);                       /* a note about the variables that no app gets from the tool, if there are any */
char *bare_find_app(const char *app);                /* with .exe if it needs one. NULL: it said that there is no such app */
bool  bare_new_home(const char *home);                /* a folder that isn't there yet, with what every home has in it */
/* The app from its start to its end. commands: the script, size bytes. False: it didn't run or was interrupted, and that has been said.
 * Between bare_hold_stop and bare_release_stop. bare_launch_end follows in any case. */
bool  bare_launch(const Options *o, const char *exe, const char *commands, size_t size, BareLaunch *l);
void  bare_launch_end(BareLaunch *l);
