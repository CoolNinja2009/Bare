/* run.h: the app's side of `bare test`. The tool (tools/bare/) sets, for the app it starts:
 *
 *     BARE_TEST          the script file; anything in it also means headless (headless.h)
 *     BARE_TEST_REPORT   the report file. Without it the app ends at its first window, with exit code 2: nobody would see it. "-": no report
 *                        and no driver, as for a Bare app that a tested one starts, which is hidden like it and does what it wants
 *     BARE_TEST_OPTIONS  size=760x560;scale=1.5;gpu;tree;all;numbered;time   any of them. tree: it is for bare tree, all: with every box,
 *                        numbered: the commands have no lines of a file
 *     BARE_TEST_FOLDER   the folder where the tool was started: paths in the script are relative to it
 *     BARE_TEST_PICTURE  how the full path of a failure's picture starts. After it come the line, or the command's number, and .png
 *
 * The report is UTF-8, each line flushed when written, so what is there survives a crash:
 *
 *     begin              the app's first frame is due
 *     start N LINE TEXT  command N of the script, from 1: its line and how it was written
 *     ok N
 *     over               the app has all of the commands but expect exit: it may end from now on
 *     fail N             and indented lines that say why. The script ends there. 0: the app itself, not a command. An answer that no
 *                        dialog used fails at the end, after a second start N
 *     note TEXT
 *     tree               and indented lines
 *     mark NAME SECONDS  on bare__clock. time only, as are the next four; all come when the first frame is finished, before `done`
 *     unfinished WHY     in place of `mark frame`: that frame isn't what the app wants to show
 *     disk-reads N       how often the app had waited for the disk by then, -1: unknown (faults.h)
 *     build WHICH        release or debug: how Bare was compiled
 *     first WHO          cpu or gpu: who draws this app's first frame in a normal start
 *     refused WHY        this computer can't run the test: --gpu without a GPU. Only `done` follows
 *     done               nothing comes after it, and the app ends */
#pragma once
#include <stdbool.h>

struct BareContext;
struct BareTarget;

#ifdef BARE_NOT_TESTABLE   /* headless.h */
static inline void bare__test_start(void) {}
static inline void bare__test_mark(const char *name, void *window) { (void)name, (void)window; }
static inline void bare__test_first(bool cpu) { (void)cpu; }
static inline void bare__test_quit(void) {}
static inline void bare__test_refuse(const char *why) { (void)why; }
static inline void bare__test_watch(struct BareContext *root) { (void)root; }
#else
void bare__test_start(void);   /* from bare.c, before the first headless window: reads the environment and sets the driver */
/* From bare.c, for `time`. window: bare_window and its like were called, before anything else is done. frame: a frame of `window` was
 * drawn and is finished. The first of each counts, and the first frame ends the test. */
void bare__test_mark(const char *name, void *window);
void bare__test_first(bool cpu);   /* from bare.c, for `time`: who draws the first frame in a normal start */
void bare__test_quit(void);    /* from bare_quit */
void bare__test_refuse(const char *why);   /* from bare.c: the first window couldn't be opened, and that isn't the app's fault */
void bare__test_watch(struct BareContext *root);   /* from bare.c, before there are others: what Bare says about the app is for the report too */
#endif

/* For the commands (act.c). One line of the report, whatever is in it: control characters are escaped. */
void bare__test_line(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
/* The running command failed: the only place that writes one. More lines can follow it, and when the command has returned run.c adds
 * the command before it, what is near and the picture. */
void bare__test_fail(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
/* After bare__test_fail: the target t found nothing, or element `but` of the plain bare__inspect list, and the like of it may help. */
void bare__test_near(const struct BareTarget *t, int but);
/* A picture with canvases that are only marked was made by the command `source`. It is said once, and not after a better reason for
 * --gpu. */
void bare__test_marked(const char *source);
