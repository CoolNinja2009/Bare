/* run.c: plays the user of a headless app and writes down what happened (run.h). The script is still always empty: the app
 * settles once and ends. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* clock_gettime, unsetenv */
#endif
#include "run.h"
#include "clock.h"
#include "bare.h"
#include "../backend/headless/headless.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <signal.h>
#endif
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

#define SETTLE_FRAMES 300   /* 5 s of the virtual clock */
#define LOAD_S        5.0   /* real seconds for pictures and videos */

static struct {
    bool   on, begun, done;
    FILE  *report;
    int    frames;           /* of this settling */
    double load_end;         /* bare__clock; 0: nothing was loading yet */
    bool   slow_load;        /* something was still loading then */
#ifdef _WIN32
    wchar_t path[1024];
#else
    char    path[4096];
#endif
} t;

static void line(const char *fmt, ...) {
    if (!t.report) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(t.report, fmt, args);
    va_end(args);
    fputc('\n', t.report);
    fflush(t.report);
}

/* No frame is due and nothing of Bare's own is being loaded. Timers of the future, like a blinking caret, don't count. */
static bool settled(double wait) {
    if (bare__pictures_busy() || bare__videos_busy()) {
        double now = bare__clock();
        if (t.load_end == 0) t.load_end = now + LOAD_S;
        if (now < t.load_end) {
            bare__headless_rest(t.load_end - now);   /* its wake brings the next turn */
            return false;
        }
        t.slow_load = true;
    }
    if (wait == 0) return ++t.frames >= SETTLE_FRAMES;   /* an animation without an end is normal in some apps */
    return !bare__headless_rest(0);
}

static int turn(void *user, double wait, BareEvent *out, void **windows, int max) {
    (void)user, (void)out, (void)windows, (void)max;
    fflush(stdout);   /* it is a file here, and a crash would lose what the app printed */
    if (!t.begun) line("begin");
    t.begun = true;
    if (!t.done && t.report) {
        if (!settled(wait)) return 0;
        if (t.frames >= SETTLE_FRAMES) line("note still animating after 5 seconds");
        if (t.slow_load) line("note still loading pictures or videos after 5 seconds");
        line("done");
        t.done = true;
    }
    bare_quit_loop();   /* also when the app opens another window after this one */
    return 0;
}

/* size=760x560;scale=1.5;gpu. all and time are for commands that come later. */
static BareHeadlessOptions read_options(const char *s) {
    BareHeadlessOptions o = { 0 };
    while (s && *s) {
        int w, h;
        float scale;
        if (sscanf(s, "size=%dx%d", &w, &h) == 2) o.width = w, o.height = h;
        else if (sscanf(s, "scale=%f", &scale) == 1) o.scale = scale;
        else if (!strncmp(s, "gpu", 3) && (!s[3] || s[3] == ';')) o.gpu = true;
        s = strchr(s, ';');
        if (s) s++;
    }
    return o;
}

/* Takes the report's name out of the environment: a Bare app that this one starts is hidden too, but must not write its own `done`
 * into this report. */
static bool take_path(void) {
#ifdef _WIN32
    DWORD n = GetEnvironmentVariableW(L"BARE_TEST_REPORT", t.path, sizeof t.path / sizeof t.path[0]);   /* getenv can't have every name */
    if (n == 0 || n >= sizeof t.path / sizeof t.path[0]) return false;
    SetEnvironmentVariableW(L"BARE_TEST_REPORT", NULL);
#else
    const char *path = getenv("BARE_TEST_REPORT");
    if (!path || !*path || strlen(path) >= sizeof t.path) return false;
    strcpy(t.path, path);
    unsetenv("BARE_TEST_REPORT");
#endif
    return true;
}

#ifdef _WIN32
/* Some C runtimes end abort() with exit code 3, which an app can return too. The tool must be able to tell them apart. */
static void on_abort(int sig) {
    (void)sig;
    TerminateProcess(GetCurrentProcess(), 0xC0000409);   /* what the newest runtime ends with */
}
#endif

/* A dialog about a crash would stay on a desktop that nobody sees, and the test would only run out of time. */
static void no_dialogs(void) {
#ifdef _WIN32
    signal(SIGABRT, on_abort);
    _set_error_mode(_OUT_TO_STDERR);
#if defined(_MSC_VER) && defined(_DEBUG)
    int kinds[] = { _CRT_WARN, _CRT_ERROR, _CRT_ASSERT };
    for (int i = 0; i < 3; i++) {
        _CrtSetReportMode(kinds[i], _CRTDBG_MODE_FILE);
        _CrtSetReportFile(kinds[i], _CRTDBG_FILE_STDERR);
    }
#endif
#endif
}

void bare__test_start(void) {
    if (take_path()) {
        bare__test_quit();
        t.on = true, t.begun = t.done = false, t.frames = 0, t.load_end = 0, t.slow_load = false;
        BareHeadlessOptions o = read_options(getenv("BARE_TEST_OPTIONS"));
        bare__headless_options(&o);
        bare__headless_drive(turn, NULL);
        no_dialogs();
    }
    if (!t.on || t.report || t.done) return;   /* an app can quit and open a window again: the same test goes on */
#ifdef _WIN32
    t.report = _wfopen(t.path, L"ab");
#else
    t.report = fopen(t.path, "ab");
#endif
    if (!t.report) fprintf(stderr, "bare: BARE_TEST_REPORT: can't write the report\n");
}

void bare__test_quit(void) {
    if (t.report) fclose(t.report);
    t.report = NULL;
}
