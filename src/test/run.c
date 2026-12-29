/* run.c: plays the user of a headless app and writes down what happened (run.h). act.c does the commands; here the script goes on
 * from one to the next, each when the app has settled. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* clock_gettime */
#endif
#include "run.h"
#include "sight.h"
#include "act.h"
#include "aim.h"
#include "check.h"
#include "clock.h"
#include "desk.h"
#include "events.h"
#include "faults.h"
#include "flash.h"
#include "hints.h"
#include "numbers.h"
#include "guard.h"
#include "paths.h"
#include "picture.h"
#include "why.h"
#include "bare.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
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
#define LOAD_S        20    /* real seconds for pictures and videos: a busy computer needs them, and the tool gives a run 30 */

enum { SETTLE, ACT, PICTURE, RELEASE };

#define SAID 32   /* so many different messages of Bare are looked at */

static struct {
    bool   on, begun, done;
    FILE  *report;
    char   path[BARE_PATH_BYTES];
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
    bool   said_gpu, said_needs_gpu;   /* that --gpu would help; why this app can't do without it */
    bool   over;             /* `over` was written */
    bool   tree, numbered, time;   /* of BARE_TEST_OPTIONS */
    double window_at;        /* bare__clock; bare__test_mark */
    bool   first_cpu;
    char   picture[BARE_PATH_BYTES];   /* how the paths of pictures start */
    bool   has_picture;
    bool   by_command;           /* the failure is the running command's own, not a complaint or a lost dialog */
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
static void keep_mistake(const char *message) {
    if (t.done || t.state >= PICTURE) return;   /* the first failure is the one that counts */
    int i = 0;
    while (i < t.said_count && strcmp(t.said[i], message)) i++;
    if (i == SAID) i = SAID - 1;                /* notes have filled it, and a mistake must not get lost: the last one makes room */
    else if (i < t.said_count) return;
    else t.said_count++;
    snprintf(t.said[i], sizeof t.said[i], "%s", message);
    t.wrong[i] = true;
}

static void on_mistake(void *user, const char *message) {
    (void)user;
    bare__guard_take();
    keep_mistake(message);
    bare__guard_give();
}

static void on_message(void *user, const char *message) {
    (void)user;
    fprintf(stderr, "bare: %s\n", message);   /* as without a test */
    bare__guard_take();
    if (t.state < PICTURE && is_new(message)) bare__test_line("note bare: %s", message);   /* later it would cut a failure in two */
    bare__guard_give();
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

#define NEEDS_GPU "this app needs --gpu: "

/* first: they are why it failed. */
static void tell_mistakes(bool first) {
    for (int i = 0; i < t.said_count; i++) {
        if (!t.wrong[i]) continue;
        t.wrong[i] = false;
        const char *what = strncmp(t.said[i], NEEDS_GPU, strlen(NEEDS_GPU)) ? "mistake in the app: " : "";
        if (first) bare__test_fail("%s%s", what, t.said[i]);
        else bare__test_line("  %s%s", what, t.said[i]);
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
    if (!*said) bare__test_line("note %s", what);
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
        note_once(&t.said_loading, "still loading pictures or videos after 20 seconds");
    }
    bool late = ++t.frames >= SETTLE_FRAMES;   /* an animation without an end is normal in some apps */
    if (late && !t.last_frame) note_once(&t.said_animating, "still animating after 5 seconds");
    if (!late && (wait == 0 || bare__headless_rest(0))) {
        bare__check_turn(0);   /* a thread of the app's may have woken it */
        return false;
    }
    if (t.last_frame) return true;
    t.last_frame = true;
    bare__event_frame(e);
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
    bare__why_script(NULL);
    bare__script_free(&t.script);
    t.done = true;
}

/* Of the last drawn frame of the window that commands are for. The path is told as the tool's user would write it: bare-test/form-4.png */
static void save_picture(void) {
    static char path[BARE_PATH_BYTES + 32];
    void *window = bare__aim_window();
    if (!t.has_picture) { bare__test_line("  picture  none: the path of the current folder is unknown or too long"); return; }
    if (!window) { bare__test_line("  picture  none: %s", bare__aim_no_window_short()); return; }
    snprintf(path, sizeof path, "%s%d.png", t.picture, !t.running ? 0 : t.numbered ? t.at + 1 : t.script.at[t.at].line);
    const char *shown = bare__path_name(path);
    if (shown > path) for (shown--; shown > path && shown[-1] != '/' && shown[-1] != '\\'; shown--) {}   /* with its folder */
    const char *why = bare__picture_save(window, path);
    if (!why) bare__test_line("  picture  %s%s", shown, bare__picture_mark());
    else bare__test_line("  picture  none: %s%s%s", why, strcmp(why, "can't write") ? "" : " ", strcmp(why, "can't write") ? "" : shown);
}

/* What the target t would be in another window. */
static void say_elsewhere(const BareTarget *target) {
    void *w, *here = bare__aim_window();
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        int found;
        if (w == here || !bare__headless_shown(w) || !bare__window_ctx(w)) continue;
        BareSeenList l = bare__inspect(bare__window_ctx(w), false);
        if (bare__find(&l, target, &found, 1))
            bare__test_line("  window   %s has it: write window %s before this line", bare__aim_title(w), bare__aim_title(w));
    }
}

/* After the reason of a failure, all that may explain it. */
static void explain(void) {
    if (t.running && t.at > 0 && t.script.at[t.at].kind != BARE_CMD_ANSWER) bare__test_line("  after    %s", t.script.at[t.at - 1].source);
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
    if (w) say_elsewhere(t.near_to);
    t.near_to = NULL;
    if (t.running && t.by_command) bare__hints_tell(&t.script.at[t.at]);
    tell_mistakes(false);
}

/* All commands have done their part, or only expect exit is left: the app may end now, if that is what the script wants. */
static bool may_end(void) {
    int left = t.script.count - t.at;
    if (t.running && (t.acted || bare__act_sent())) left--;
    if (left > 0 && t.script.at[t.script.count - 1].kind == BARE_CMD_EXPECT_EXIT) left--;
    return left == 0;
}

/* An answer that nobody asked for: the failure is that of its own line. */
static void blame_answer(int i) {
    const BareCommand *c = &t.script.at[i];
    t.at = i;
    t.running = true;
    bare__test_line("start %d %d %s", i + 1, c->line, c->source);
    bare__desk_say_unused();
}

static void tell_gpu(void);

#define LOST_DIALOG "the window closed while its file dialog was open"

/* An app whose last command closes it gets no turn after that. exit() comes here too. */
static void say_the_end(void) {
    if (!t.on || t.done || !t.readable || !t.begun) return;
    if (!t.report) t.report = bare__path_open(t.path, "ab");
    tell_gpu();   /* of its last frame */
    bool end = may_end();
    int i = bare__desk_unused();
    if (any_mistake()) tell_mistakes(true);
    else if (bare__headless_dialog_lost()) bare__test_fail(LOST_DIALOG);
    else if (bare__headless_unanswered() && i < 0) bare__desk_say_dialog(true);
    else if (bare__headless_unanswered()) bare__test_fail("the app ended while its file dialog was open");
    else if (end && i >= 0) blame_answer(i);
    if (end && !t.over) bare__test_line("over");
    t.done = true;   /* another thread can still be running the app */
    bare__test_quit();
}

static void at_exit(void) {
    if (!bare__guard_take_last()) return;   /* the report ends where it is: without `done` */
    say_the_end();
    bare__guard_give();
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
    bare__event_frame(e);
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
    if (bare__headless_dialog_lost()) {
        bare__test_fail(LOST_DIALOG);
        return failed(false, e);
    }
    bool next_answers = !t.running && t.at < t.script.count && t.script.at[t.at].kind == BARE_CMD_ANSWER;
    switch (bare__desk_dialogs(t.running, next_answers || (t.running && t.script.at[t.at].kind == BARE_CMD_ANSWER && !t.acted), e)) {
    case BARE_DESK_FRAME:
        if (t.state == SETTLE) settle_again();
        return true;
    case BARE_DESK_FAILED: return failed(false, e);
    case BARE_DESK_QUIET: break;
    }
    if (t.state == SETTLE) {
        if (!settled(wait, e)) return true;
        t.state = ACT;
        if (t.acted) { bare__test_line("ok %d", ++t.at); t.running = t.acted = false; }
        if (t.at == t.script.count) {
            int i = bare__desk_unused();
            if (i >= 0) { blame_answer(i); return failed(false, e); }
            end_script();
            return true;
        }
    }
    if (!t.running) {
        const BareCommand *c = &t.script.at[t.at];
        bare__test_line("start %d %d %s", t.at + 1, c->line, c->source);
        bare__act_begin(c);
        bare__check_starts(c);
        bare__numbers_begin(c);
        bare__flash_begin(&t.script, c);
        bare__why_begin(c);
        t.running = true;
        bool any_window = c->kind == BARE_CMD_WINDOW || c->kind == BARE_CMD_ANSWER || c->kind == BARE_CMD_WAIT || c->kind == BARE_CMD_EXPECT_EXIT;
        if (!any_window && bare__aim_picked_closed()) {
            bare__aim_no_window();
            return failed(false, e);
        }
    }
    switch (bare__act(wait, e)) {
    case BARE_ACT_FRAME: return true;
    case BARE_ACT_FRAME_SETTLE: settle_again(); return true;
    case BARE_ACT_DONE:
        t.acted = true;
        bare__check_acted(&t.script.at[t.at]);
        bare__hints_passed(&t.script.at[t.at]);
        settle_again();
        return false;   /* a crash in what follows is still this command's */
    case BARE_ACT_SETTLE: settle_again(); return false;
    case BARE_ACT_FAILED: t.by_command = true; return failed(false, e);
    case BARE_ACT_FAILED_DRAWN: t.by_command = true; return failed(true, e);
    }
    return true;
}

void bare__test_marked(const char *source) {
    if (t.said_gpu) return;
    t.said_gpu = true;
    bare__test_line("note canvases are only marked in the picture without --gpu: %s", source);
}

/* Once: what of the app doesn't work on the CPU. The reason that it can't do without --gpu can come later, and is told all the same. A
 * read that brings nothing fails the test: what the app does with it isn't what users get. */
static void tell_gpu(void) {
    const char *why = bare__headless_needs_gpu();
    if (why && bare__headless_reads()) {
        char text[200];
        snprintf(text, sizeof text, NEEDS_GPU "%s", why);
        keep_mistake(text);   /* once */
        t.said_gpu = true;
    } else if (why && !t.said_needs_gpu) {
        t.said_gpu = t.said_needs_gpu = true;
        bare__test_line("note " NEEDS_GPU "%s", why);
    }
    if (t.said_gpu || !bare__headless_used_canvas()) return;
    for (int i = 0; i < t.script.count; i++) if (t.script.at[i].kind == BARE_CMD_SHOT) return;   /* it says so itself */
    t.said_gpu = true;
    bare__test_line("note this app's own shaders run only with --gpu");
}

static int take_turn(double wait, BareEvent *out, void **windows, int max) {
    BareActEvents e = { out, windows, 0, max };
    fflush(stdout);   /* it is a file here, and a crash would lose what the app printed */
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++)
        if (bare__window_ctx(w)) bare__name_ids(bare__window_ctx(w), true);   /* before its first frame, or the first list is empty */
    if (!t.begun) bare__test_line("begin");
    if (t.begun && !t.done && t.readable) bare__check_watch(t.at), bare__numbers_look(&t.script, t.at), bare__flash_look(), bare__why_look(t.at);
    bare__check_turn(wait);
    t.begun = true;
    if (!t.done) tell_gpu();
    double from = bare__headless_clock();
    if (!t.done && t.report && t.readable) while (!go_on(wait, &e)) {}
    bool input = false, press = false, enter = false;
    for (int i = 0; i < e.count; i++) {
        if (out[i].kind == BARE_EVENT_EXPOSE || out[i].kind == BARE_EVENT_NONE) continue;
        input = true;
        enter = enter || (out[i].kind == BARE_EVENT_KEY && out[i].as.key.down && out[i].as.key.key == BARE_KEY_ENTER);
        press = press || out[i].kind != BARE_EVENT_KEY || out[i].as.key.down;
    }
    bare__numbers_drew(wait, bare__headless_clock() - from, input);
    bare__flash_drew(input, input && !press);
    bare__why_drew(input, enter);
    if (!t.done && !t.over && t.report && t.readable && may_end() && bare__desk_unused() < 0 && !bare__headless_unanswered() &&
        !bare__headless_dialog_lost() && !any_mistake()) {
        t.over = true;   /* now, as an app can end without at_exit */
        bare__test_line("over");
    }
    if (t.done || !t.report || !t.readable) bare_quit_loop();   /* also when the app opens another window after this one */
    return e.count;
}

/* ---- bare time ----------------------------------------------------------------- */

/* Two whole numbers: an app may have set a locale in which 1.5 is written 1,5. */
static void write_mark(const char *name, double at) {
    long long us = (long long)(at * 1e6 + 0.5);
    bare__test_line("mark %s %lld.%06lld", name, us / 1000000, us % 1000000);
}

void bare__test_first(bool cpu) { t.first_cpu = cpu; }

void bare__test_mark(const char *name, void *window) {
    double at = bare__clock();
    if (!strcmp(name, "window")) {   /* the report isn't open yet, and nothing may take time before the frame */
        if (t.window_at == 0) t.window_at = at;
        return;
    }
    if (!t.time || t.done || !t.report) return;
    bare__guard_take();
    const char *why = bare__headless_needs_gpu(), *broken = bare__headless_gpu_failure(window);
    if (broken) bare__test_line("unfinished %s", broken);
    else if (why) bare__test_line("unfinished it needs the GPU: %s", why);
    else if (bare__headless_used_canvas()) bare__test_line("unfinished its first frame has a canvas, which only the GPU can draw");
    else write_mark("window", t.window_at), write_mark(name, at);
    bare__test_line("disk-reads %ld", bare__hard_faults());
#ifdef NDEBUG
    bare__test_line("build release");
#else
    bare__test_line("build debug");
#endif
    bare__test_line("first %s", t.first_cpu ? "cpu" : "gpu");
    bare__test_line("done");
    t.done = true;
    bare_quit_loop();
    bare__guard_give();
}

/* Nothing but the wait: what else a test does would be in the time. An app whose window is still hidden waits for real. */
static int time_turn(double wait) {
    if (t.done || !t.report) bare_quit_loop();
    else if (wait != 0) bare__headless_rest(wait < 0 ? 60 : wait);
    return 0;
}

static int turn(void *user, double wait, BareEvent *out, void **windows, int max) {
    (void)user;
    if (t.time) return time_turn(wait);
    bare__guard_take();
    int n = take_turn(wait, out, windows, max);
    bare__guard_give();
    return n;
}

/* ---- the environment ----------------------------------------------------------- */

static bool is_option(const char *s, const char *word) {
    size_t n = strlen(word);
    return !strncmp(s, word, n) && (!s[n] || s[n] == ';');
}

/* size=760x560;scale=1.5000;gpu. The scale is read in two parts, always with four digits
 * after the point: an app may have set a locale in which 1.5 is written 1,5. */
static BareHeadlessOptions read_options(const char *s, bool *all) {
    BareHeadlessOptions o = { 0 };
    while (s && *s) {
        int w, h;
        int whole, part = 0;
        if (sscanf(s, "size=%dx%d", &w, &h) == 2) o.width = w, o.height = h;
        else if (sscanf(s, "scale=%d.%4d", &whole, &part) >= 1) o.scale = (float)whole + (float)part / 10000;
        else if (is_option(s, "gpu")) o.gpu = true;
        else if (is_option(s, "time")) o.timed = t.time = true;
        else if (is_option(s, "tree")) t.tree = true;
        else if (is_option(s, "all")) *all = true;
        else if (is_option(s, "numbered")) t.numbered = true;
        s = strchr(s, ';');
        if (s) s++;
    }
    return o;
}

/* The tool has read it before, so a mistake in it is one of the tool and this app. Then there is no `done`, and nothing passes. */
static bool read_script(void) {
    static char path[BARE_PATH_BYTES];
    FILE *f = bare__path_env("BARE_TEST", path, sizeof path) ? bare__path_open(path, "rb") : NULL;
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

static void start(void) {
    if (bare__path_report(t.path, sizeof t.path)) {
        bare__test_quit();
        bare__script_free(&t.script);
        t.on = true, t.over = t.begun = t.done = t.running = t.acted = t.gave_up = false, t.at = 0;
        t.said_animating = t.said_loading = t.said_gpu = t.said_needs_gpu = false;
        settle_again();
        t.tree = t.numbered = t.time = false, t.said_count = 0, t.near_to = NULL;
        memset(t.wrong, 0, sizeof t.wrong);
        t.has_picture = bare__path_env("BARE_TEST_PICTURE", t.picture, sizeof t.picture);
        bare__path_start();
        bare__aim_pick(NULL);
        t.readable = read_script();
        bool all = false;
        BareHeadlessOptions o = read_options(getenv("BARE_TEST_OPTIONS"), &all);
        bare__check_script(&t.script, all);
        bare__why_script(t.readable ? &t.script : NULL);
        bare__desk_script(&t.script);
        bare__headless_options(&o);
        bare__headless_drive(turn, NULL);
        no_dialogs();
    }
    if (!t.on || t.report || t.done) return;   /* an app can quit and open a window again: the same test goes on */
    t.report = bare__path_open(t.path, "ab");
    if (!t.report) fprintf(stderr, "bare: BARE_TEST_REPORT: can't write the report\n");
}

void bare__test_start(void) {
    static bool listens;
    if (!listens) bare__guard_start(), listens = true, atexit(at_exit);
    bare__guard_take();
    start();
    bare__guard_give();
}

void bare__test_refuse(const char *why) {
    if (!t.on) return;
    bare__guard_take();
    if (!t.done) bare__test_line("refused %s", why), bare__test_line("done");
    t.done = true;
    bare__guard_give();
}

void bare__test_quit(void) {
    if (!t.on) return;
    bare__guard_take();
    if (t.report) fclose(t.report);
    t.report = NULL;
    bare__guard_give();
}
