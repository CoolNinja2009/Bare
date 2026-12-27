/* main.c: the bare tool. `bare test` starts an app with nothing on the desktop (src/test/run.h is the app's side) and says how
 * it went. `bare tree` is a test whose last command prints the tree.
 *
 * Exit codes: 0 passed, 1 a check failed or the app ended too early, 2 the test couldn't run or the app crashed, also while closing.
 * Apart from a crash, a report with `done` decides alone. Without `done`, the way the process ended does. */
#include "report.h"
#include "spawn.h"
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

enum { PASSED, FAILED, COULD_NOT_RUN };

#define LAST_TREE "\ntree\n"

static const char *const usage =
    "usage: bare test APP [SCRIPT | -c COMMANDS] [--size WxH] [--scale N] [--gpu] [--timeout SECONDS]\n"
    "                [--keep-profile] [-- arguments for the app]\n"
    "       bare tree APP [-c COMMANDS] [--all] [the same options]\n"
    "\n"
    "Runs a Bare app with nothing on the desktop, uses it as the commands say, and says how it ended.\n"
    "bare tree prints what is in the window, after the commands if there are any. The start of each line is a TARGET.\n"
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
    "  --all        bare tree: every other box too, with its line in the source\n"
    "  --size       the window's size, in place of the app's own\n"
    "  --scale      physical pixels for a logical one, 0.5 to 4, 1 by default\n"
    "  --gpu        the app's own shaders run too, on this computer's GPU. Without it the CPU draws, and canvases are only marked\n"
    "  --timeout    real seconds for the whole run, 30 by default\n"
    "  --keep-profile  the app sees the user's own files. Without it the variables for the home folder, settings and data (HOME,\n"
    "               USERPROFILE, APPDATA, LOCALAPPDATA, XDG_...) lead to a new, empty folder, which is deleted afterwards\n"
    "A failure has a picture of the window in the folder bare-test.\n"
    "Exit code: 0 passed, 1 a check failed, 2 the test couldn't run or the app crashed\n";

typedef struct Options {
    const char *app, *script, *commands;
    double timeout, scale;      /* scale and width 0: not given */
    int width, height;
    const char *const *args;
    int arg_count;
    bool tree, all, gpu, keep_profile;
    bool ends;                  /* the last command is expect exit */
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

static int read_arguments(int argc, char **argv, bool tree, Options *o) {
    *o = (Options){ .timeout = 30, .tree = tree };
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
        } else if (*a == '-') {
            return refuse("unknown option ", a);
        } else if (!o->app) {
            o->app = a;
        } else if (tree) {
            return refuse("bare tree takes an app, and commands after -c. Arguments for the app go after --: ", a);
        } else if (!o->script) {
            o->script = a;
        } else {
            return refuse("one app and one script, please. Arguments for the app go after --: ", a);
        }
    }
    if (!o->app) { fputs(usage, stderr); return COULD_NOT_RUN; }
    if (o->script && o->commands) return refuse("a script or -c, not both", "");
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
        if (end->timed_out && !r->text) printf("  is it a Bare app, built with a version that has bare test?\n");
        bare_report_print(r, script_name(o), o->tree);
    }
    if (*end->note) printf("  note %s\n", end->note);
    return verdict;
}

/* BARE_TEST_PICTURE: the script's name in the folder where the tool was started. The app may change to another one. */
static char *picture_start(const Options *o) {
    char here[4096], name[1024];
    if (!bare_current_folder(here, (int)sizeof here)) return join("BARE_TEST_PICTURE=", "");
    const char *from = o->script ? o->script : "cmd";
    for (const char *c = from; *c; c++) if (*c == '/' || *c == '\\') from = c + 1;
    snprintf(name, sizeof name, "/bare-test/%s", from);
    char *dot = strrchr(name, '.');
    if (dot && dot > name + strlen("/bare-test/")) *dot = 0;
    char *start = join("BARE_TEST_PICTURE=", here), *named = join(start, name), *all = join(named, "-");
    free(start), free(named);
    return all;
}

/* A home for this run alone, in the run's folder, so that the app neither reads nor changes the user's settings. All variables are set
 * on every system: apps that came from another one look for its. */
static const char *const profile_folders[] = {   /* a folder is after the one that it is in */
    "", "/AppData", "/AppData/Roaming", "/AppData/Local", "/.config", "/.cache", "/.local", "/.local/share", "/.local/state",
    "/Documents", "/Desktop", "/Downloads", "/Pictures", "/Music",   /* no variables, but every account has them, and Windows denies those that aren't there */
#ifdef __APPLE__
    "/Movies",
    "/Library", "/Library/Caches", "/Library/Application Support", "/Library/Preferences",
#else
    "/Videos",
#endif
};
static const char *const profile_variables[][2] = {
    { "HOME=", "" }, { "USERPROFILE=", "" }, { "APPDATA=", "/AppData/Roaming" }, { "LOCALAPPDATA=", "/AppData/Local" },
    { "XDG_CONFIG_HOME=", "/.config" }, { "XDG_CACHE_HOME=", "/.cache" }, { "XDG_DATA_HOME=", "/.local/share" },
    { "XDG_STATE_HOME=", "/.local/state" },
};
enum { PROFILE_FOLDERS = sizeof profile_folders / sizeof profile_folders[0], PROFILE_VARIABLES = sizeof profile_variables / sizeof profile_variables[0] };

static char *profile_path(const char *home, const char *in) {
    char *path = join(home, in);
#ifdef _WIN32
    for (char *c = path; *c; c++) if (*c == '/') *c = '\\';   /* as Windows would write it */
#endif
    return path;
}

/* env gets PROFILE_VARIABLES more. */
static bool make_profile(const char *folder, char **env) {
    char *home = join(folder, "/home");
    bool ok = true;
    for (int i = 0; i < PROFILE_FOLDERS; i++) {
        char *path = profile_path(home, profile_folders[i]);
        ok = ok && bare_new_folder(path);
        free(path);
    }
    for (int i = 0; i < PROFILE_VARIABLES; i++) {
        char *path = profile_path(home, profile_variables[i][1]);
        env[i] = join(profile_variables[i][0], path);
        free(path);
    }
    free(home);
    return ok;
}

static int run_test(const Options *o, const char *commands, size_t size) {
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
    char options[128] = "BARE_TEST_OPTIONS=";
    snprintf(options, sizeof options, "BARE_TEST_OPTIONS=%s%s%s%s", o->script ? "" : "numbered;", o->tree ? "tree;" : "", o->all ? "all;" : "",
             o->gpu ? "gpu;" : "");
    size_t n = strlen(options);
    if (o->width) n += (size_t)snprintf(options + n, sizeof options - n, "size=%dx%d;", o->width, o->height);
    if (o->scale) {   /* four digits after the point: that is how run.c reads it */
        int part = (int)(o->scale * 10000 + 0.5);
        snprintf(options + n, sizeof options - n, "scale=%d.%04d", part / 10000, part % 10000);
    }
    char folder_here[4096], *here = join("BARE_TEST_FOLDER=", bare_current_folder(folder_here, (int)sizeof folder_here) ? folder_here : "");
    enum { FIXED = 7 };
    char *env[FIXED + PROFILE_VARIABLES] = { join("BARE_TEST=", script), join("BARE_TEST_REPORT=", report), picture_start(o), options,
                    here,
                    /* Linux: a window that the app opens itself finds no screen. Without WAYLAND_DISPLAY libwayland would try
                     * wayland-0, which is often the user's, so it gets a name that isn't there. */
                    "DISPLAY=", "WAYLAND_DISPLAY=bare-test-no-display" };
    int verdict = COULD_NOT_RUN;
    FILE *f = bare_open(script, "wb");
    bool profile = o->keep_profile || make_profile(folder, env + FIXED);
    bool written = profile && f && fwrite(commands, 1, size, f) == size && (!o->tree || fputs(LAST_TREE, f) >= 0);
    if (f && fclose(f)) written = false;
    if (!written) {
        refuse("can't write to ", folder);
    } else {
        BareSpawn s = { .exe = exe, .args = o->args, .arg_count = o->arg_count, .env = (const char *const *)env,
                        .env_count = o->keep_profile ? FIXED : FIXED + PROFILE_VARIABLES, .output = output, .timeout = o->timeout,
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
            if (verdict != PASSED && (!r.done || (end.crashed && !r.refused))) bare_print_tail(output);
            bare_report_free(&r);
        }
    }
    if (!bare_delete_folder(folder)) fprintf(stderr, "bare: couldn't delete the test's folder %s\n", folder);
    bare_release_stop();
    free(script), free(report), free(output), free(env[0]), free(env[1]), free(env[2]), free(here), free(exe);
    for (int i = 0; i < PROFILE_VARIABLES; i++) free(env[FIXED + i]);   /* NULL with --keep-profile */
    return verdict;
}

static int run(int argc, char **argv) {
    const char *word = argc > 1 ? argv[1] : "";
    if (!strcmp(word, "help") || !strcmp(word, "--help") || !strcmp(word, "-h")) { fputs(usage, stdout); return PASSED; }
    bool tree = !strcmp(word, "tree");
    if (!tree && strcmp(word, "test")) { fputs(usage, stderr); return COULD_NOT_RUN; }
    Options o;
    int bad = read_arguments(argc - 2, argv + 2, tree, &o);
    if (bad) return bad;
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
