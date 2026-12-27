/* run.h: the app's side of `bare test`. The tool (tools/bare/) sets, for the app it starts:
 *
 *     BARE_TEST          the script file; anything in it also means headless (headless.h)
 *     BARE_TEST_REPORT   the report file; without it nothing here does anything
 *     BARE_TEST_OPTIONS  size=760x560;scale=1.5;gpu;all;time   any of them
 *
 * The report is UTF-8, each line flushed when written, so what is there survives a crash:
 *
 *     begin              the app's first frame is due
 *     start N, ok N      command N of the script
 *     fail N             and indented lines that say why
 *     note TEXT
 *     tree               and indented lines
 *     mark NAME SECONDS  on bare__clock
 *     done               nothing comes after it, and the app ends */
#pragma once

void bare__test_start(void);   /* from bare.c, before the first headless window: reads the environment and sets the driver */
void bare__test_quit(void);    /* from bare_quit */
