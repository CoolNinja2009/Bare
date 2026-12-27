/* run.c: plays the user of a headless app and writes down what happened (run.h). act.c does the commands; here the script goes on
 * from one to the next, each when the app has settled. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* clock_gettime, unsetenv */
#endif
#include "run.h"
#include "act.h"
#include "clock.h"
#include "bare.h"
#include "../backend/headless/headless.h"
#include "../core/inspect.h"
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

#ifdef _WIN32
typedef wchar_t PathChar;   /* getenv and fopen can't have every name */
#define PATH_MAX_ 1024
#else
typedef char PathChar;
#define PATH_MAX_ 4096
#endif

enum { SETTLE, ACT, RELEASE };

static struct {
    bool   on, begun, done;
    FILE  *report;
    PathChar path[PATH_MAX_];
    BareScript script;
    bool   readable;         /* the script could be read */
    int    at;               /* the command, from 0 */
    int    state;
    bool   running, acted;   /* the command was started; it did what it had to do */
    int    frames;           /* of this settling */
    bool   last_frame;       /* it had its last one */
    double load_end;         /* bare__clock; 0: nothing was loading yet */
    bool   gave_up;          /* something was still loading then */
    bool   said_animating, said_loading;
} t;

/* Whatever is in it, it stays one line. Names come with their own escapes (bare__seen_print); this is for the rest. */
static void write_line(const char *fmt, va_list args) {
    if (!t.report) return;
    va_list again;
    va_copy(again, args);
    int n = vsnprintf(NULL, 0, fmt, args);
    char *text = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (text) vsnprintf(text, (size_t)n + 1, fmt, again);
    va_end(again);
    for (const char *c = text ? text : "  (out of memory)"; *c; c++) {
        if (*c == '\n') fputs("\\n", t.report);
        else if (*c == '\t') fputs("\\t", t.report);
        else if ((unsigned char)*c < 0x20 || *c == 0x7F) fprintf(t.report, "\\x%02x", (unsigned)(unsigned char)*c);
        else fputc(*c, t.report);
    }
    free(text);
    fputc('\n', t.report);
    fflush(t.report);
}

void bare__test_line(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    write_line(fmt, args);
    va_end(args);
}

void bare__test_fail(const char *fmt, ...) {
    char text[64];
    snprintf(text, sizeof text, "fail %d\n  ", t.at + 1);
    if (t.report) fputs(text, t.report);
    va_list args;
    va_start(args, fmt);
    write_line(fmt, args);
    va_end(args);
}

/* ---- settling ------------------------------------------------------------------ */

static void settle_again(void) {
    t.state = SETTLE;
    t.frames = 0;
    t.last_frame = false;
    t.load_end = 0;
}

static void note_once(bool *said, const char *what) {
    if (!*said) bare__test_line("note %s after 5 seconds", what);
    *said = true;
}

/* No frame is due and nothing of Bare's own is being loaded. Timers of the future, like a blinking caret, don't count. It ends with one
 * more frame of every window: what an element shows can come from one that is declared after it, or from another window. false: call it
 * again after a frame, with the event that is in e. */
static bool settled(double wait, BareActEvents *e) {
    if (!bare__pictures_busy() && !bare__videos_busy()) {
        t.gave_up = false;
    } else if (!t.gave_up) {
        double now = bare__clock();
        if (t.load_end == 0) t.load_end = now + LOAD_S;
        if (now < t.load_end) {
            bare__headless_rest(t.load_end - now);   /* its wake brings the next turn */
            return false;
        }
        t.gave_up = true;    /* not again before every command, unless that load ends */
        note_once(&t.said_loading, "still loading pictures or videos");
    }
    bool late = ++t.frames >= SETTLE_FRAMES;   /* an animation without an end is normal in some apps */
    if (late && !t.last_frame) note_once(&t.said_animating, "still animating");
    if (!late && (wait == 0 || bare__headless_rest(0))) return false;
    if (t.last_frame) return true;
    t.last_frame = true;
    if (e->count < e->max) {
        e->out[e->count] = (BareEvent){ .kind = BARE_EVENT_EXPOSE };
        e->windows[e->count++] = NULL;
    }
    return false;
}

/* ---- the script ---------------------------------------------------------------- */

static void end_script(void) {
    bare__test_line("done");
    bare__script_free(&t.script);
    t.done = true;
}

/* What follows once the app has settled, or after a frame of a command. true: this turn is over. */
static bool go_on(double wait, BareActEvents *e) {
    if (t.state == RELEASE) { end_script(); return true; }
    if (t.state == SETTLE) {
        if (!settled(wait, e)) return true;
        t.state = ACT;
        if (t.acted) { bare__test_line("ok %d", ++t.at); t.running = t.acted = false; }
        if (t.at == t.script.count) { end_script(); return true; }
    }
    if (!t.running) {
        const BareCommand *c = &t.script.at[t.at];
        bare__test_line("start %d %d %s", t.at + 1, c->line, c->source);
        bare__act_begin(c);
        t.running = true;
    }
    switch (bare__act(wait, e)) {
    case BARE_ACT_FRAME: return true;
    case BARE_ACT_FRAME_SETTLE: settle_again(); return true;
    case BARE_ACT_DONE: t.acted = true; settle_again(); return false;   /* a crash in what follows is still this command's */
    case BARE_ACT_SETTLE: settle_again(); return false;
    case BARE_ACT_FAILED: break;
    }
    t.state = RELEASE;
    return bare__act_release(e);   /* the app sees its last button and keys go up */
}

static int turn(void *user, double wait, BareEvent *out, void **windows, int max) {
    (void)user;
    BareActEvents e = { out, windows, 0, max };
    fflush(stdout);   /* it is a file here, and a crash would lose what the app printed */
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++)
        if (bare__window_ctx(w)) bare__name_ids(bare__window_ctx(w), true);   /* before its first frame, or the first list is empty */
    if (!t.begun) bare__test_line("begin");
    t.begun = true;
    if (!t.done && t.report && t.readable) while (!go_on(wait, &e)) {}
    if (t.done || !t.report || !t.readable) bare_quit_loop();   /* also when the app opens another window after this one */
    return e.count;
}

/* ---- the environment ----------------------------------------------------------- */

/* size=760x560;scale=1.5000;gpu. all and time are for commands that come later. The scale is read in two parts, always with four digits
 * after the point: an app may have set a locale in which 1.5 is written 1,5. */
static BareHeadlessOptions read_options(const char *s) {
    BareHeadlessOptions o = { 0 };
    while (s && *s) {
        int w, h;
        int whole, part = 0;
        if (sscanf(s, "size=%dx%d", &w, &h) == 2) o.width = w, o.height = h;
        else if (sscanf(s, "scale=%d.%4d", &whole, &part) >= 1) o.scale = (float)whole + (float)part / 10000;
        else if (!strncmp(s, "gpu", 3) && (!s[3] || s[3] == ';')) o.gpu = true;
        s = strchr(s, ';');
        if (s) s++;
    }
    return o;
}

/* A path in the environment. */
static bool get_path(const char *name, PathChar *out) {
#ifdef _WIN32
    wchar_t wide[64];
    int i = 0;
    do wide[i] = (wchar_t)name[i]; while (name[i++]);
    DWORD n = GetEnvironmentVariableW(wide, out, PATH_MAX_);
    return n > 0 && n < PATH_MAX_;
#else
    const char *path = getenv(name);
    if (!path || !*path || strlen(path) >= PATH_MAX_) return false;
    strcpy(out, path);
    return true;
#endif
}

static FILE *open_path(const PathChar *path, bool write) {
#ifdef _WIN32
    return _wfopen(path, write ? L"ab" : L"rb");
#else
    return fopen(path, write ? "ab" : "rb");
#endif
}

/* Takes the report's name out of the environment: a Bare app that this one starts is hidden too, but must not write its own `done`
 * into this report. */
static bool take_path(void) {
    if (!get_path("BARE_TEST_REPORT", t.path)) return false;
#ifdef _WIN32
    SetEnvironmentVariableW(L"BARE_TEST_REPORT", NULL);
#else
    unsetenv("BARE_TEST_REPORT");
#endif
    return true;
}

/* The tool has read it before, so a mistake in it is one of the tool and this app. Then there is no `done`, and nothing passes. */
static bool read_script(void) {
    static PathChar path[PATH_MAX_];
    FILE *f = get_path("BARE_TEST", path) ? open_path(path, false) : NULL;
    char *text = f ? malloc(BARE_SCRIPT_BYTES + 1) : NULL;
    size_t n = text ? fread(text, 1, BARE_SCRIPT_BYTES + 1, f) : 0;
    bool ok = text && !ferror(f) && bare__script_parse(text, n, false, &t.script);
    if (!ok) fprintf(stderr, "bare: BARE_TEST: can't read the script%s%s\n", text ? ": " : "", text ? t.script.error : "");
    free(text);
    if (f) fclose(f);
    return ok;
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
        bare__script_free(&t.script);
        t.on = true, t.begun = t.done = t.running = t.acted = t.gave_up = t.said_animating = t.said_loading = false, t.at = 0;
        settle_again();
        t.readable = read_script();
        BareHeadlessOptions o = read_options(getenv("BARE_TEST_OPTIONS"));
        bare__headless_options(&o);
        bare__headless_drive(turn, NULL);
        no_dialogs();
    }
    if (!t.on || t.report || t.done) return;   /* an app can quit and open a window again: the same test goes on */
    t.report = open_path(t.path, true);
    if (!t.report) fprintf(stderr, "bare: BARE_TEST_REPORT: can't write the report\n");
}

void bare__test_quit(void) {
    if (t.report) fclose(t.report);
    t.report = NULL;
}
