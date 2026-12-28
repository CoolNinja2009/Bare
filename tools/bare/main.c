/* main.c: the bare tool. `bare test` starts an app with nothing on the desktop (src/test/run.h is the app's side) and says how
 * it went. `bare tree` is a test whose last command prints the tree. `bare time` is in time.c, `bare cc` in cc.c.
 *
 * Exit codes: 0 passed, 1 a check failed or the app ended too early, 2 the test couldn't run or the app crashed, also while closing.
 * Apart from a crash, a report with `done` decides alone. Without `done`, the way the process ended does. */
#include "launch.h"
#include "cc.h"
#include "timing.h"
#include "../../src/backend/headless/headless.h"
#include "../../src/test/script.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define NUMBER_(x) #x
#define NUMBER(x) NUMBER_(x)
#define LARGEST NUMBER(BARE_HEADLESS_W) "x" NUMBER(BARE_HEADLESS_H)

static const char *const usage =
    "usage: bare test APP [SCRIPT | -c COMMANDS] [--size WxH] [--scale N] [--gpu] [--timeout SECONDS]\n"
    "                [--keep-profile] [-- arguments for the app]\n"
    "       bare tree APP [-c COMMANDS] [--all] [the same options]\n"
    "       bare time APP [--cpu | --gpu] [--runs N] [--max MS] [--cold] [the same options]\n"
    "       bare cc --header PATH/bare.h -- COMPILER ARGUMENTS...\n"
    "\n"
    "Runs a Bare app with nothing on the desktop, uses it as the commands say, and says how it ended.\n"
    "bare tree prints what is in the window, after the commands if there are any. The start of each line is a TARGET.\n"
    "bare time says how long the app takes to its first finished frame, without a window.\n"
    "bare cc runs a C compiler. When it fails, hints with the names that bare.h has follow. bare_add_app (CMake) uses it by itself.\n"
    "  SCRIPT, -c   a file with a command on each line, or commands with ; between them. Without any the app only starts\n"
    "                 click TARGET, double-click TARGET, right-click TARGET, hover TARGET\n"
    "                 type \"text\" [in TARGET], key ctrl+s\n"
    "                 scroll TARGET PIXELS, scroll TARGET to ITEM\n"
    "                 drag TARGET to TARGET, drag TARGET by X Y, wait SECONDS\n"
    "                 expect TARGET [STATE], tree, shot \"file.png\"\n"
    "                 window \"title\", resize 600x400, close, expect exit (the last one: the app has ended)\n"
    "                 answer-dialog \"path\" or answer-dialog cancel (before what opens the dialog), drop \"path\" (where the mouse is)\n"
    "               TARGET: button \"Save\", #save, #row[3], button \"Delete\" in #dialog\n"
    "               STATE:  none: it is visible. gone, absent, checked, unchecked, selected, focused, enabled, disabled,\n"
    "                       value \"text\", contains \"text\", count 3\n"
    "  --all        bare tree: every other box too, with its line in the source, and mistakes in the layout: cut (text),\n"
    "               clipped 50%, covered by ..., overflows by 40 px\n"
    "  --size       the window's size, in place of the app's own\n"
    "  --scale      physical pixels for a logical one, 0.5 to 4, 1 by default\n"
    "  --gpu        the app's own shaders run too, on this computer's GPU. Without it the CPU draws, and canvases are only marked\n"
    "  --timeout    real seconds for the whole run, 30 by default\n"
    "  --keep-profile  the app sees the user's own files. Without it the variables for the home folder, settings and data (HOME,\n"
    "               USERPROFILE, APPDATA, LOCALAPPDATA, XDG_...) lead to a new, empty folder, which is deleted afterwards\n"
    "  --cpu, --gpu bare time: only what the CPU draws, or only what the GPU draws. Without them, what the app does on this system\n"
    "  --runs       bare time: starts of the app that count, 12 by default. One more goes first and doesn't count\n"
    "  --max        bare time: fails when the median of the first finished frame is above this many milliseconds\n"
    "  --cold       bare time: empties the file cache of the WHOLE COMPUTER before every start that counts, for the CPU's time and again\n"
    "               for the GPU's: 3 each, or --runs, 10 at most. Every program is slower for a while. It needs administrator or root\n"
    "               rights, and never asks for them\n"
    "A failure has a picture of the window in the folder bare-test.\n"
    "Exit code: 0 passed, 1 a check failed, 2 the test couldn't run, the app crashed or a time couldn't be measured\n";

static const char *script_name(const Options *o) { return o->script ? o->script : "-c"; }

/* `--size 760x560`: digits, one x, digits. */
static bool read_size(const char *s, int *w, int *h) {
    int *into[2] = { w, h };
    for (int k = 0; k < 2; k++) {
        int digits = 0;
        for (*into[k] = 0; isdigit((unsigned char)*s) && digits < 5; s++, digits++) *into[k] = *into[k] * 10 + (*s - '0');
        if (!digits || *into[k] == 0 || (k == 0 && *s++ != 'x')) return false;
    }
    return !*s && *w <= BARE_HEADLESS_W && *h <= BARE_HEADLESS_H;
}

/* A number above 0. 0: it isn't one. */
static double read_number(const char *s) {
    char *end = NULL;
    double x = s ? strtod(s, &end) : 0;
    return s && end != s && !*end && x > 0 && x < 1e9 ? x : 0;
}

static int read_arguments(int argc, char **argv, const char *word, Options *o) {
    bool tree = !strcmp(word, "tree"), time = !strcmp(word, "time");
    *o = (Options){ .timeout = 30, .tree = tree, .time = time };
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--")) {
            o->args = (const char *const *)argv + i + 1;
            o->arg_count = argc - i - 1;
            break;
        } else if (!time && !strcmp(a, "-c")) {
            if (++i == argc) return refuse("-c needs commands", "");
            o->commands = argv[i];
        } else if (!strcmp(a, "--timeout")) {
            if (!(o->timeout = read_number(++i < argc ? argv[i] : NULL)))
                return refuse("--timeout needs a number of seconds above 0", "");
        } else if (!strcmp(a, "--size")) {
            if (++i == argc || !read_size(argv[i], &o->width, &o->height))
                return refuse("--size needs a width and a height like 760x560, up to " LARGEST, "");
        } else if (!strcmp(a, "--scale")) {
            char *end = NULL;
            o->scale = ++i < argc ? strtod(argv[i], &end) : 0;
            if (!end || end == argv[i] || *end || !(o->scale >= 0.5 && o->scale <= 4)) return refuse("--scale needs a number from 0.5 to 4", "");
        } else if (!strcmp(a, "--gpu")) {
            o->gpu = true;
        } else if (!strcmp(a, "--keep-profile")) {
            o->keep_profile = true;
        } else if (tree && !strcmp(a, "--all")) {
            o->all = true;
        } else if (time && !strcmp(a, "--cpu")) {
            o->cpu = true;
        } else if (time && !strcmp(a, "--cold")) {
            o->cold = true;
        } else if (time && !strcmp(a, "--runs")) {
            double n = read_number(++i < argc ? argv[i] : NULL);
            o->runs = n <= 1000 ? (int)n : 0;
            if (!o->runs || o->runs != n) return refuse("--runs needs a whole number from 1 to 1000", "");
        } else if (time && !strcmp(a, "--max")) {
            if (!(o->max = read_number(++i < argc ? argv[i] : NULL))) return refuse("--max needs a number of milliseconds above 0", "");
        } else if (*a == '-') {
            return refuse("unknown option ", a);
        } else if (!o->app) {
            o->app = a;
        } else if (tree) {
            return refuse("bare tree takes an app, and commands after -c. Arguments for the app go after --: ", a);
        } else if (time) {
            return refuse("bare time takes only an app. Arguments for the app go after --: ", a);
        } else if (!o->script) {
            o->script = a;
        } else {
            return refuse("one app and one script, please. Arguments for the app go after --: ", a);
        }
    }
    if (!o->app) { fputs(usage, stderr); return COULD_NOT_RUN; }
    if (o->script && o->commands) return refuse("a script or -c, not both", "");
    if (o->cold && o->runs > 10) return refuse("--cold takes at most 10 runs, as each one slows the whole computer", "");
    if (o->cpu && o->gpu) return refuse("--cpu or --gpu, not both", "");
    if (o->width && o->scale && (o->width * o->scale > BARE_HEADLESS_W || o->height * o->scale > BARE_HEADLESS_H))
        return refuse("--size times --scale is more than the largest window, " LARGEST, "");
    return PASSED;
}

/* The script's text, with a 0 after it; NULL: it can't be read. One that is too long is cut just past the limit, which the parser
 * refuses. */
static char *read_script(const Options *o, size_t *size) {
    if (!o->script) {
        const char *text = o->commands ? o->commands : "";
        *size = strlen(text);
        return join(text, "");
    }
    FILE *f = bare_is_file(o->script) ? bare_open(o->script, "rb") : NULL;
    char *text = f ? malloc(BARE_SCRIPT_BYTES + 2) : NULL;
    *size = text ? fread(text, 1, BARE_SCRIPT_BYTES + 1, f) : 0;
    if (text && ferror(f)) free(text), text = NULL;
    if (text) text[*size] = 0;
    if (f) fclose(f);
    return text;
}

static bool blank(const char *s) {
    while (isspace((unsigned char)*s)) s++;
    return !*s;
}

/* Before the app is started: a mistake in the last line shouldn't take a run to find. */
static int check_script(Options *o, const char *text, size_t size) {
    BareScript s;
    bool ok = bare__script_parse(text, size, !o->script, &s);
    /* bare tree adds one, which the app reads again */
    if (ok && o->tree && (s.count == BARE_SCRIPT_COMMANDS || size > BARE_SCRIPT_BYTES - strlen(LAST_TREE))) {
        bare__script_free(&s);
        return refuse("too many commands for bare tree", "");
    }
    char where[24] = "";
    int bad = PASSED;
    if (!ok) {
        if (o->script) snprintf(where, sizeof where, ":%d", s.error_line);
        fprintf(stderr, "%s%s: %s\n", script_name(o), where, s.error);
        bad = COULD_NOT_RUN;
    } else if (!s.count && (o->script || !blank(text))) {   /* a file that was meant to test something. -c '' only starts the app */
        fprintf(stderr, "%s: no commands\n", script_name(o));
        bad = COULD_NOT_RUN;
    }
    o->ends = s.count && s.at[s.count - 1].kind == BARE_CMD_EXPECT_EXIT;
    bare__script_free(&s);
    if (o->ends && o->tree) return refuse("bare tree shows the app after the commands, so leave out expect exit, or use bare test", "");
    return bad;
}

/* How it ended, in words, and the exit code. */
static int judge(const Options *o, const BareSpawnResult *end, const BareReport *r) {
    int verdict;
    if (r->refused) {
        fprintf(stderr, "bare: %.*s\n", (int)strcspn(r->refused, "\n"), r->refused);
        return COULD_NOT_RUN;
    }
    if (r->done && end->crashed) {   /* passed would hide it from everyone who only looks at the exit code */
        verdict = COULD_NOT_RUN;
        printf("crashed  %s: %s, while closing, after the script was done\n", o->app, end->why);
        bare_report_print(r, script_name(o), o->tree);
    } else if (r->done) {
        verdict = r->failed ? FAILED : PASSED;
        if (!o->tree) printf("%s  %s\n", r->failed ? "failed" : "passed", o->app);
        bare_report_print(r, script_name(o), o->tree);
        if (end->timed_out) printf("  note the app didn't end within 5 s after the script was done, and was killed\n");
        else if (end->exit_code) printf("  note the app ended with exit code %d\n", end->exit_code);
    } else if (r->over && !r->failed && o->ends && !end->crashed && !end->timed_out) {
        verdict = end->exit_code ? FAILED : PASSED;
        if (verdict) printf("failed  %s: the app ended with exit code %d, and expect exit needs 0\n", o->app, end->exit_code);
        else printf("passed  %s\n", o->app);
        bare_report_print(r, script_name(o), o->tree);
    } else {
        /* the app makes the report's file right before its first window, and writes begin at its first frame */
        const char *when = r->over ? (end->crashed ? "while closing, after the last command" : "after the last command") :
                           r->begun ? "before the script was done" : r->text ? "before it drew a frame" : "before it opened a window";
        verdict = end->crashed || end->timed_out ? COULD_NOT_RUN : FAILED;
        if (end->timed_out) printf("timed out  %s: killed after %g s, %s\n", o->app, o->timeout, when);
        else if (end->crashed) printf("crashed  %s: %s, %s\n", o->app, end->why, when);
        else printf("failed  %s: the app ended %s, with exit code %d\n", o->app, when, end->exit_code);
        bare_report_running(r, script_name(o));
        if (r->over && !r->failed && end->timed_out) printf("  it had all of the commands, and didn't end after them\n");
        else if (r->over && !r->failed && !end->crashed) printf("  if that is right, end the script with expect exit\n");
        if (end->timed_out && !r->text) printf("  is it a Bare app, built with a version that has bare test, and not with BARE_TESTABLE=OFF?\n");
        bare_report_print(r, script_name(o), o->tree);
    }
    if (*end->note) printf("  note %s\n", end->note);
    return verdict;
}

static int run_test(const Options *o, const char *commands, size_t size) {
    char *exe = bare_find_app(o->app);
    if (!exe) return COULD_NOT_RUN;
    int verdict = COULD_NOT_RUN;
    BareLaunch l;
    bare_hold_stop();   /* until the folder is deleted */
    if (bare_launch(o, exe, commands, size, &l)) {
        verdict = judge(o, &l.end, &l.report);
        bare_say_left_out();
        if (verdict != PASSED && (!l.report.done || (l.end.crashed && !l.report.refused))) bare_print_tail(l.output);
    }
    bare_launch_end(&l);
    bare_release_stop();
    free(exe);
    return verdict;
}

static int run(int argc, char **argv) {
    const char *word = argc > 1 ? argv[1] : "";
    if (!strcmp(word, "help") || !strcmp(word, "--help") || !strcmp(word, "-h")) { fputs(usage, stdout); return PASSED; }
    if (strcmp(word, "test") && strcmp(word, "tree") && strcmp(word, "time")) { fputs(usage, stderr); return COULD_NOT_RUN; }
    Options o;
    int bad = read_arguments(argc - 2, argv + 2, word, &o);
    if (bad) return bad;
    if (o.time) return bare_measure(&o);
    size_t size;
    char *commands = read_script(&o, &size);
    if (!commands) return refuse("can't read the script ", o.script);
    bad = check_script(&o, commands, size);
    if (!bad) bad = run_test(&o, commands, size);
    free(commands);
    return bad;
}

int main(int argc, char **argv) {
    argv = bare_arguments(&argc, argv);
    if (argc > 1 && !strcmp(argv[1], "cc")) return bare_cc(argc, argv);   /* before the console is changed: the compiler prints there */
#ifdef _WIN32
    UINT before = GetConsoleOutputCP();   /* the console keeps it after the tool, so it goes back */
    SetConsoleOutputCP(CP_UTF8);
#endif
    static char buffer[1 << 16];
    setvbuf(stdout, buffer, _IOFBF, sizeof buffer);   /* Windows would write a letter's bytes one by one */
    int code = run(argc, argv);
    fflush(stdout);
#ifdef _WIN32
    if (before) SetConsoleOutputCP(before);
#endif
    return code;
}
