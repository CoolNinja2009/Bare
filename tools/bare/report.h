/* report.h: reads what the app wrote (src/test/run.h has the format). */
#pragma once
#include <stdbool.h>

typedef struct BareReport {
    char *text;        /* the whole file; NULL: there is none */
    bool  begun, done;
    bool  over;        /* the app may end: all that is left is expect exit, if anything */
    int   running;     /* the command that was started and has no result; 0 = none */
    int   failed;      /* commands that failed */
    const char *refused;   /* why this computer can't run the test, up to the \n; NULL: it can */
    /* bare time. On bare__clock, 0 = it never came */
    double window_at, frame_at;
    long disk_reads;           /* until then; -1: unknown */
    const char *unfinished;    /* why the first frame doesn't count, up to the \n; NULL: it does */
    bool debug;                /* Bare was built without optimization */
    bool first_cpu;            /* in a normal start the CPU draws this app's first frame */
} BareReport;

BareReport bare_report_load(const char *path);     /* free with bare_report_free */
BareReport bare_report_parse(char *text);          /* takes text, from malloc */
void       bare_report_free(BareReport *r);
bool       bare_report_done(void *path);           /* for BareSpawn.over */
/* To stdout. script: how the user named it, a file or "-c", which has no lines. */
void       bare_report_print(const BareReport *r, const char *script, bool only_tree);  /* its failures, notes and trees. only_tree: for
                                                                                         * bare tree, where the tree is the answer */
void       bare_report_running(const BareReport *r, const char *script);    /* the command that has no result, if there is one */
void       bare_print_tail(const char *path);      /* the last 20 lines of the app's own output, to stdout */
