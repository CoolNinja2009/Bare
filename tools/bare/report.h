/* report.h: reads what the app wrote (src/test/run.h has the format). */
#pragma once
#include <stdbool.h>

typedef struct BareReport {
    char *text;        /* the whole file; NULL: there is none */
    bool  begun, done;
    int   running;     /* the command that was started and has no result; 0 = none */
    int   failed;      /* commands that failed */
} BareReport;

BareReport bare_report_load(const char *path);     /* free with bare_report_free */
BareReport bare_report_parse(char *text);          /* takes text, from malloc */
void       bare_report_free(BareReport *r);
bool       bare_report_done(void *path);           /* for BareSpawn.over */
void       bare_report_print(const BareReport *r); /* its failures and notes, to stdout */
void       bare_print_tail(const char *path);      /* the last 20 lines of the app's own output, to stdout */
