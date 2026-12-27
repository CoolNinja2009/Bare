/* run.c: plays the user of a headless app and writes down what happened (run.h). act.c does the commands; here the script goes on
 * from one to the next, each when the app has settled. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* clock_gettime, unsetenv */
#endif
#include "run.h"
#include "sight.h"
#include "act.h"
#include "aim.h"
#include "check.h"
#include "clock.h"
#include "bare.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <signal.h>
#else
#include <sys/stat.h>
#endif
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC   /* the app may have its own */
#define STBI_WRITE_NO_STDIO
#if defined(_MSC_VER)
#  pragma warning(push, 0)
#  pragma warning(disable : 4505)
#elif defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image_write.h"
#if defined(_MSC_VER)
#  pragma warning(pop)
#elif defined(__GNUC__)
#  pragma GCC diagnostic pop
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

enum { SETTLE, ACT, PICTURE, RELEASE };

#define SAID 32   /* so many different messages of Bare are looked at */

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
    bool   tree, numbered;   /* of BARE_TEST_OPTIONS */
    PathChar picture[PATH_MAX_];
    bool   has_picture;
    const BareTarget *near_to;   /* bare__test_near */
    int    near_but;
    char   said[SAID][512];  /* Bare's own messages: each is told once, as some come with every frame */
    bool   wrong[SAID];      /* it is a mistake of the app that wasn't told yet */
    int    said_count;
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
    snprintf(text, sizeof text, "fail %d\n  ", t.running ? t.at + 1 : 0);
    if (t.report) fputs(text, t.report);
    va_list args;
    va_start(args, fmt);
    write_line(fmt, args);
    va_end(args);
}

void bare__test_near(const BareTarget *target, int but) {
    t.near_to = target;
    t.near_but = but;
}

/* ---- what Bare says about the app ---------------------------------------------- */

/* false: it was told before, or there are too many. */
static bool is_new(const char *message) {
    for (int i = 0; i < t.said_count; i++) if (!strcmp(t.said[i], message)) return false;
    if (t.done || t.said_count == SAID) return false;
    snprintf(t.said[t.said_count++], sizeof t.said[0], "%s", message);
    return true;
}

/* It comes before the same text does as a message. */
static void on_mistake(void *user, const char *message) {
    (void)user;
    if (t.done || t.state >= PICTURE) return;   /* the first failure is the one that counts */
    int i = 0;
    while (i < t.said_count && strcmp(t.said[i], message)) i++;
    if (i == SAID) i = SAID - 1;                /* notes have filled it, and a mistake must not get lost: the last one makes room */
    else if (i < t.said_count) return;
    else t.said_count++;
    snprintf(t.said[i], sizeof t.said[i], "%s", message);
    t.wrong[i] = true;
}

static void on_message(void *user, const char *message) {
    (void)user;
    fprintf(stderr, "bare: %s\n", message);   /* as without a test */
    if (t.state < PICTURE && is_new(message)) bare__test_line("note bare: %s", message);   /* later it would cut a failure in two */
}

void bare__test_watch(BareContext *root) {
    if (!t.on) return;
    root->mistake = on_mistake;
    bare_ctx_set_log(root, on_message, NULL);
}

static bool any_mistake(void) {
    for (int i = 0; i < t.said_count; i++) if (t.wrong[i]) return true;
    return false;
}

/* first: they are why it failed. */
static void tell_mistakes(bool first) {
    for (int i = 0; i < t.said_count; i++) {
        if (!t.wrong[i]) continue;
        t.wrong[i] = false;
        if (first) bare__test_fail("mistake in the app: %s", t.said[i]);
        else bare__test_line("  mistake in the app: %s", t.said[i]);
        first = false;
    }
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
    if (any_mistake()) {   /* only bare tree gets here with one: who looks at an app wants to see it all the same */
        t.running = false;
        tell_mistakes(true);
    }
    bare__test_line("done");
    bare__check_free();
    bare__script_free(&t.script);
    t.done = true;
}

static void put_png(void *file, void *data, int size) {
    if (fwrite(data, 1, (size_t)size, file) != (size_t)size) t.has_picture = false;
}

static FILE *open_path(const PathChar *path, const char *mode);

/* Of the last drawn frame of the window that commands are for. The path is told as the tool's user would write it: bare-test/form-4.png */
static void save_picture(void) {
    if (!t.has_picture) { bare__test_line("  picture  none: the path of the current folder is unknown or too long"); return; }
    static PathChar path[PATH_MAX_ + 32];
    static char shown[PATH_MAX_ * 3];
    int w = 0, h = 0, n = 0, folder = 0, from = 0;
    void *window = bare__aim_window();
    const uint32_t *px = window ? bare__headless_pixels(window, &w, &h) : NULL;
    if (!px) { bare__test_line("  picture  none: %s", window ? "the window wasn't drawn" : "no window is open"); return; }

    for (; t.picture[n]; n++) {
        path[n] = t.picture[n];
        if (path[n] == '/' || path[n] == '\\') from = folder ? folder + 1 : 0, folder = n;
    }
    path[folder] = 0;
#ifdef _WIN32
    _wmkdir(path);
#else
    mkdir(path, 0777);
#endif
    path[folder] = t.picture[folder];
    char number[32];
    snprintf(number, sizeof number, "%d.png", !t.running ? 0 : t.numbered ? t.at + 1 : t.script.at[t.at].line);
    for (int i = 0; i == 0 || number[i - 1]; i++) path[n + i] = (PathChar)number[i];
#ifdef _WIN32
    if (!WideCharToMultiByte(CP_UTF8, 0, path + from, -1, shown, sizeof shown, NULL, NULL)) shown[0] = 0;
#else
    snprintf(shown, sizeof shown, "%s", path + from);
#endif

    unsigned char *rgb = malloc((size_t)w * (size_t)h * 3);
    FILE *f = rgb ? open_path(path, "wb") : NULL;
    for (size_t i = 0; f && i < (size_t)w * (size_t)h; i++) {
        rgb[i * 3] = (unsigned char)(px[i] >> 16), rgb[i * 3 + 1] = (unsigned char)(px[i] >> 8), rgb[i * 3 + 2] = (unsigned char)px[i];
    }
    bool ok = f && stbi_write_png_to_func(put_png, f, w, h, 3, rgb, w * 3) && t.has_picture;
    if (f && fclose(f)) ok = false;
    free(rgb);
    if (!ok) bare__test_line("  picture  none: can't write %s", shown);
    else bare__test_line("  picture  %s%s", shown, bare__headless_used_canvas() ? "   ! canvases are only marked in it: the CPU can't draw them" : "");
}

/* After the reason of a failure, all that may explain it. */
static void explain(void) {
    if (t.running && t.at > 0) bare__test_line("  after    %s", t.script.at[t.at - 1].source);
    void *w = t.near_to ? bare__aim_window() : NULL;
    if (w) {
        static char line[BARE_SEEN_LINE], mark[BARE_SEEN_LINE + 100];
        const BareContext *ctx = bare__window_ctx(w);
        BareSeenList l = bare__inspect(bare__window_ctx(w), false);
        int at[BARE_NEAR], n = bare__near(&l, t.near_to, t.near_but, at, BARE_NEAR);
        for (int i = 0; i < n; i++) {
            bare__seen_print(&l, at[i], false, line, sizeof line);
            bare__sight_mark(ctx, &l, at[i], mark, sizeof mark);
            bare__test_line("  near     %s%s", line, mark);
        }
    }
    t.near_to = NULL;
    tell_mistakes(false);
}

static bool release(BareActEvents *e) {
    save_picture();
    t.state = RELEASE;
    return bare__act_release(e);   /* the app sees its last button and keys go up */
}

/* true: this turn is over. drawn: the last frame was. */
static bool failed(bool drawn, BareActEvents *e) {
    explain();
    if (drawn || !t.has_picture) return release(e);
    t.state = PICTURE;
    bare__headless_draw_next();
    if (e->count < e->max) {
        e->out[e->count] = (BareEvent){ .kind = BARE_EVENT_EXPOSE };
        e->windows[e->count++] = NULL;
    }
    return true;
}

/* What follows once the app has settled, or after a frame of a command. true: this turn is over. */
static bool go_on(double wait, BareActEvents *e) {
    if (t.state == PICTURE) return release(e);
    if (t.state == RELEASE) { end_script(); return true; }
    if (any_mistake() && !t.tree) {   /* nothing that a command finds now can be trusted */
        tell_mistakes(true);
        return failed(false, e);
    }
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
    case BARE_ACT_DONE: t.acted = true; bare__check_acted(&t.script.at[t.at]); settle_again(); return false;   /* a crash in what follows is still this command's */
    case BARE_ACT_SETTLE: settle_again(); return false;
    case BARE_ACT_FAILED: return failed(false, e);
    case BARE_ACT_FAILED_DRAWN: return failed(true, e);
    }
    return true;
}

static int turn(void *user, double wait, BareEvent *out, void **windows, int max) {
    (void)user;
    BareActEvents e = { out, windows, 0, max };
    fflush(stdout);   /* it is a file here, and a crash would lose what the app printed */
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++)
        if (bare__window_ctx(w)) bare__name_ids(bare__window_ctx(w), true);   /* before its first frame, or the first list is empty */
    if (!t.begun) bare__test_line("begin");
    if (t.begun && !t.done && t.readable) bare__check_watch(t.at);
    t.begun = true;
    if (!t.done && t.report && t.readable) while (!go_on(wait, &e)) {}
    if (t.done || !t.report || !t.readable) bare_quit_loop();   /* also when the app opens another window after this one */
    return e.count;
}

/* ---- the environment ----------------------------------------------------------- */

static bool is_option(const char *s, const char *word) {
    size_t n = strlen(word);
    return !strncmp(s, word, n) && (!s[n] || s[n] == ';');
}

/* size=760x560;scale=1.5000;gpu. time is for a command that comes later. The scale is read in two parts, always with four digits
 * after the point: an app may have set a locale in which 1.5 is written 1,5. */
static BareHeadlessOptions read_options(const char *s, bool *all) {
    BareHeadlessOptions o = { 0 };
    while (s && *s) {
        int w, h;
        int whole, part = 0;
        if (sscanf(s, "size=%dx%d", &w, &h) == 2) o.width = w, o.height = h;
        else if (sscanf(s, "scale=%d.%4d", &whole, &part) >= 1) o.scale = (float)whole + (float)part / 10000;
        else if (is_option(s, "gpu")) o.gpu = true;
        else if (is_option(s, "tree")) t.tree = true;
        else if (is_option(s, "all")) *all = true;
        else if (is_option(s, "numbered")) t.numbered = true;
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

static FILE *open_path(const PathChar *path, const char *mode) {
#ifdef _WIN32
    wchar_t wide[4] = { (wchar_t)mode[0], (wchar_t)mode[1] };
    return _wfopen(path, wide);
#else
    return fopen(path, mode);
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
    FILE *f = get_path("BARE_TEST", path) ? open_path(path, "rb") : NULL;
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
        t.tree = t.numbered = false, t.said_count = 0, t.near_to = NULL;
        memset(t.wrong, 0, sizeof t.wrong);
        t.has_picture = get_path("BARE_TEST_PICTURE", t.picture);
        t.readable = read_script();
        bool all = false;
        BareHeadlessOptions o = read_options(getenv("BARE_TEST_OPTIONS"), &all);
        bare__check_script(&t.script, all);
        bare__headless_options(&o);
        bare__headless_drive(turn, NULL);
        no_dialogs();
    }
    if (!t.on || t.report || t.done) return;   /* an app can quit and open a window again: the same test goes on */
    t.report = open_path(t.path, "ab");
    if (!t.report) fprintf(stderr, "bare: BARE_TEST_REPORT: can't write the report\n");
}

void bare__test_quit(void) {
    if (t.report) fclose(t.report);
    t.report = NULL;
}
