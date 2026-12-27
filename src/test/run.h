/* run.h: the app's side of `bare test`. The tool (tools/bare/) sets, for the app it starts:
 *
 *     BARE_TEST          the script file; anything in it also means headless (headless.h)
 *     BARE_TEST_REPORT   the report file; without it nothing here does anything
 *     BARE_TEST_OPTIONS  size=760x560;scale=1.5;gpu;all;time   any of them
 *
 * The report is UTF-8, each line flushed when written, so what is there survives a crash:
 *
 *     begin              the app's first frame is due
 *     start N LINE TEXT  command N of the script, from 1: its line and how it was written
 *     ok N
 *     fail N             and indented lines that say why. The script ends there
 *     note TEXT
 *     tree               and indented lines
 *     mark NAME SECONDS  on bare__clock
 *     done               nothing comes after it, and the app ends */
#pragma once

void bare__test_start(void);   /* from bare.c, before the first headless window: reads the environment and sets the driver */
void bare__test_quit(void);    /* from bare_quit */

/* For the commands (act.c). One line of the report, whatever is in it: control characters are escaped. */
void bare__test_line(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
/* The running command failed: the only place that writes one. More lines can follow it. */
void bare__test_fail(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
