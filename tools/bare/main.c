/* main.c: the bare tool. `bare test` starts an app with nothing on the desktop (src/test/run.h is the app's side) and says how
 * it went.
 *
 * Exit codes: 0 passed, 1 a check failed or the app ended too early, 2 the test couldn't run or the app crashed, also while closing.
 * Apart from a crash, a report with `done` decides alone. Without `done`, the way the process ended does. */
#include "report.h"
#include "spawn.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

enum { PASSED, FAILED, COULD_NOT_RUN };

static const char *const usage =
    "usage: bare test APP [SCRIPT | -c COMMANDS] [--timeout SECONDS] [-- arguments for the app]\n"
    "\n"
    "Runs a Bare app with nothing on the desktop and says how it ended.\n"
    "  SCRIPT, -c   the commands to run (not supported yet: must be empty)\n"
    "  --timeout    real seconds for the whole run, 30 by default\n"
    "Exit code: 0 passed, 1 a check failed, 2 the test couldn't run or the app crashed\n";

typedef struct Options {
    const char *app, *script, *commands;
    double timeout;
    const char *const *args;
    int arg_count;
} Options;

static int refuse(const char *what, const char *about) {
    fprintf(stderr, "bare: %s%s\n", what, about);
    return COULD_NOT_RUN;
}

static char *join(const char *a, const char *b) {
    size_t n = strlen(a) + strlen(b) + 1;
    char *s = malloc(n);
    if (!s) { fprintf(stderr, "bare: out of memory\n"); exit(COULD_NOT_RUN); }
    snprintf(s, n, "%s%s", a, b);
    return s;
}

static int read_arguments(int argc, char **argv, Options *o) {
    *o = (Options){ .timeout = 30 };
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--")) {
            o->args = (const char *const *)argv + i + 1;
            o->arg_count = argc - i - 1;
            break;
        } else if (!strcmp(a, "-c")) {
            if (++i == argc) return refuse("-c needs commands", "");
            o->commands = argv[i];
        } else if (!strcmp(a, "--timeout")) {
            char *end = NULL;
            o->timeout = ++i < argc ? strtod(argv[i], &end) : 0;
            if (!end || end == argv[i] || *end || !(o->timeout > 0 && o->timeout < 1e9))
                return refuse("--timeout needs a number of seconds above 0", "");
        } else if (*a == '-') {
            return refuse("unknown option ", a);
        } else if (!o->app) {
            o->app = a;
        } else if (!o->script) {
            o->script = a;
        } else {
            return refuse("one app and one script, please. Arguments for the app go after --: ", a);
        }
    }
    if (!o->app) { fputs(usage, stderr); return COULD_NOT_RUN; }
    if (o->script && o->commands) return refuse("a script or -c, not both", "");
    return PASSED;
}

/* Commands come later. Until then nobody may believe that theirs ran. */
static int check_script(const Options *o) {
    bool empty = true;
    for (const char *c = o->commands; c && *c; c++) empty = empty && isspace((unsigned char)*c);
    if (o->script) {
        FILE *f = bare_is_file(o->script) ? bare_open(o->script, "rb") : NULL;
        if (!f) return refuse("can't read the script ", o->script);
        for (int c; (c = fgetc(f)) != EOF;) empty = empty && isspace(c);
        fclose(f);
    }
    return empty ? PASSED : refuse("commands are not supported yet, only an empty script", "");
}

/* How it ended, in words, and the exit code. */
static int judge(const Options *o, const BareSpawnResult *end, const BareReport *r) {
    int verdict;
    if (r->done && end->crashed) {   /* passed would hide it from everyone who only looks at the exit code */
        verdict = COULD_NOT_RUN;
        printf("crashed  %s: %s, while closing, after the script was done\n", o->app, end->why);
        bare_report_print(r);
    } else if (r->done) {
        verdict = r->failed ? FAILED : PASSED;
        printf("%s  %s\n", r->failed ? "failed" : "passed", o->app);
        bare_report_print(r);
        if (end->timed_out) printf("  note the app didn't end within 5 s after the script was done, and was killed\n");
        else if (end->exit_code) printf("  note the app ended with exit code %d\n", end->exit_code);
    } else {
        /* the app makes the report's file right before its first window, and writes begin at its first frame */
        const char *when = r->begun ? "before the script was done" : r->text ? "before it drew a frame" : "before it opened a window";
        verdict = end->crashed || end->timed_out ? COULD_NOT_RUN : FAILED;
        if (end->timed_out) printf("timed out  %s: killed after %g s, %s\n", o->app, o->timeout, when);
        else if (end->crashed) printf("crashed  %s: %s, %s\n", o->app, end->why, when);
        else printf("failed  %s: the app ended %s, with exit code %d\n", o->app, when, end->exit_code);
        if (r->running) printf("  during command %d\n", r->running);
        if (end->timed_out && !r->text) printf("  is it a Bare app, built with a version that has bare test?\n");
        bare_report_print(r);
    }
    if (*end->note) printf("  note %s\n", end->note);
    return verdict;
}

static int run_test(const Options *o) {
    char *exe = join(o->app, bare_is_file(o->app) ? "" : ".exe");   /* build/bin/widgets, on every system */
    if (!bare_is_file(exe)) {
        free(exe);
        return refuse("no such app: ", o->app);
    }
    bare_hold_stop();   /* until the folder is deleted */
    char folder[4096];
    if (!bare_make_folder(folder, (int)sizeof folder)) {
        bare_release_stop();
        free(exe);
        return refuse("can't make a temporary folder", "");
    }
    char *script = join(folder, "/script.test"), *report = join(folder, "/report.txt"), *output = join(folder, "/output.txt");
    char *env[] = { join("BARE_TEST=", script), join("BARE_TEST_REPORT=", report), "BARE_TEST_OPTIONS=",
                    /* Linux: a window that the app opens itself finds no screen. Without WAYLAND_DISPLAY libwayland would try
                     * wayland-0, which is often the user's, so it gets a name that isn't there. */
                    "DISPLAY=", "WAYLAND_DISPLAY=bare-test-no-display" };
    int verdict = COULD_NOT_RUN;
    FILE *f = bare_open(script, "wb");
    if (!f) {
        refuse("can't write to ", folder);
    } else {
        fclose(f);
        BareSpawn s = { .exe = exe, .args = o->args, .arg_count = o->arg_count, .env = (const char *const *)env,
                        .env_count = (int)(sizeof env / sizeof env[0]), .output = output, .timeout = o->timeout,
                        .over = bare_report_done, .user = report };
        BareSpawnResult end = bare_spawn(&s);
        if (end.interrupted) {
            refuse("interrupted, the app was killed", "");
        } else if (!end.started) {
            fprintf(stderr, "bare: can't run %s: %s\n", o->app, end.why);
        } else {
            BareReport r = bare_report_load(report);
            if (end.perhaps_abort && !r.text) end.crashed = true;   /* no report: no window yet, so nothing told abort() apart */
            verdict = judge(o, &end, &r);
            if (!r.done || end.crashed) bare_print_tail(output);
            bare_report_free(&r);
        }
    }
    bare_delete_file(script);
    bare_delete_file(report);
    bare_delete_file(output);
    if (!bare_delete_folder(folder)) fprintf(stderr, "bare: couldn't delete %s\n", folder);
    bare_release_stop();
    free(script), free(report), free(output), free(env[0]), free(env[1]), free(exe);
    return verdict;
}

static int run(int argc, char **argv) {
    const char *word = argc > 1 ? argv[1] : "";
    if (!strcmp(word, "help") || !strcmp(word, "--help") || !strcmp(word, "-h")) { fputs(usage, stdout); return PASSED; }
    if (strcmp(word, "test")) { fputs(usage, stderr); return COULD_NOT_RUN; }
    Options o;
    int bad = read_arguments(argc - 2, argv + 2, &o);
    if (!bad) bad = check_script(&o);
    return bad ? bad : run_test(&o);
}

int main(int argc, char **argv) {
    argv = bare_arguments(&argc, argv);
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
