/* launch.c: see launch.h. */
#include "launch.h"
#include <stdlib.h>
#include <string.h>

int refuse(const char *what, const char *about) {
    fprintf(stderr, "bare: %s%s\n", what, about);
    return COULD_NOT_RUN;
}

char *join(const char *a, const char *b) {
    size_t n = strlen(a) + strlen(b) + 1;
    char *s = malloc(n);
    if (!s) { fprintf(stderr, "bare: out of memory\n"); exit(COULD_NOT_RUN); }
    snprintf(s, n, "%s%s", a, b);
    return s;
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

/* A home for this run alone, in the run's folder (bare time: for all its runs), so that the app neither reads nor changes the user's settings. All variables are set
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

bool bare_new_home(const char *home) {
    bool ok = true;
    for (int i = 0; i < PROFILE_FOLDERS; i++) {
        char *path = profile_path(home, profile_folders[i]);
        ok = ok && bare_new_folder(path);
        free(path);
    }
    return ok;
}

static void set_home(const char *home, char **env) {   /* env gets PROFILE_VARIABLES more */
    for (int i = 0; i < PROFILE_VARIABLES; i++) {
        char *path = profile_path(home, profile_variables[i][1]);
        env[i] = join(profile_variables[i][0], path);
        free(path);
    }
}

/* What takes pictures and videos of an app in a window, or plays input to it (bare.c). In a test it would end the app too early, or change
 * what the commands find. */
static const char *const left_out[] = {
    "BARE_CAPTURE=", "BARE_CAPTURE_FRAMES=", "BARE_RECORD=", "BARE_RECORD_SECONDS=", "BARE_RECORD_FPS=", "BARE_EVENTS=", "BARE_FIXED_DT=", "BARE_WINDOW=",
};
enum { LEFT_OUT = sizeof left_out / sizeof left_out[0] };

void bare_say_left_out(void) {
    char names[200] = "", name[40];
    int n = 0;
    for (int i = 0; i < LEFT_OUT; i++) {
        snprintf(name, sizeof name, "%.*s", (int)strlen(left_out[i]) - 1, left_out[i]);
        const char *value = getenv(name);
        if (!value || !*value) continue;
        size_t used = strlen(names);
        snprintf(names + used, sizeof names - used, "%s%s", n++ ? ", " : "", name);
    }
    if (n) printf("  note %s of the environment %s left out here. For a picture, use the command shot \"a.png\" of bare test\n", names, n > 1 ? "are" : "is");
}

char *bare_find_app(const char *app) {
    char *exe = join(app, bare_is_file(app) ? "" : ".exe");   /* build/bin/widgets, on every system */
    if (bare_is_file(exe)) return exe;
    free(exe);
    refuse("no such app: ", app);
    return NULL;
}

bool bare_launch(const Options *o, const char *exe, const char *commands, size_t size, BareLaunch *l) {
    memset(l, 0, sizeof *l);
    if (!bare_make_folder(l->folder, (int)sizeof l->folder)) {
        *l->folder = 0;
        refuse("can't make a temporary folder", "");
        return false;
    }
    char *script = join(l->folder, "/script.test"), *report = join(l->folder, "/report.txt");
    l->output = join(l->folder, "/output.txt");
    char options[128] = "BARE_TEST_OPTIONS=";
    snprintf(options, sizeof options, "BARE_TEST_OPTIONS=%s%s%s%s%s", o->script ? "" : "numbered;", o->tree ? "tree;" : "", o->all ? "all;" : "",
             o->gpu ? "gpu;" : "", o->time ? "time;" : "");
    size_t n = strlen(options);
    if (o->width) n += (size_t)snprintf(options + n, sizeof options - n, "size=%dx%d;", o->width, o->height);
    if (o->scale) {   /* four digits after the point: that is how run.c reads it */
        int part = (int)(o->scale * 10000 + 0.5);
        snprintf(options + n, sizeof options - n, "scale=%d.%04d", part / 10000, part % 10000);
    }
    char folder_here[4096], *here = join("BARE_TEST_FOLDER=", bare_current_folder(folder_here, (int)sizeof folder_here) ? folder_here : "");
    enum { GIVEN = 7, FIXED = GIVEN + LEFT_OUT };
    char *env[FIXED + PROFILE_VARIABLES] = { join("BARE_TEST=", script), join("BARE_TEST_REPORT=", report), picture_start(o), options,
                    here,
                    /* Linux: a window that the app opens itself finds no screen. Without WAYLAND_DISPLAY libwayland would try
                     * wayland-0, which is often the user's, so it gets a name that isn't there. */
                    "DISPLAY=", "WAYLAND_DISPLAY=bare-test-no-display" };
    for (int i = 0; i < LEFT_OUT; i++) env[GIVEN + i] = (char *)left_out[i];   /* without a value: removed */
    bool ran = false;
    FILE *f = bare_open(script, "wb");
    char *home = o->home ? join(o->home, "") : join(l->folder, "/home");
    if (!o->keep_profile) set_home(home, env + FIXED);
    bool profile = o->keep_profile || o->home || bare_new_home(home);
    bool written = profile && f && fwrite(commands, 1, size, f) == size && (!o->tree || fputs(LAST_TREE, f) >= 0);
    if (f && fclose(f)) written = false;
    if (!written) {
        refuse("can't write to ", l->folder);
    } else {
        BareSpawn s = { .exe = exe, .args = o->args, .arg_count = o->arg_count, .env = (const char *const *)env,
                        .env_count = o->keep_profile ? FIXED : FIXED + PROFILE_VARIABLES, .output = l->output, .timeout = o->timeout,
                        .over = bare_report_done, .user = report };
        l->end = bare_spawn(&s);
        if (l->end.interrupted) {
            refuse("interrupted, the app was killed", "");
        } else if (!l->end.started) {
            fprintf(stderr, "bare: can't run %s: %s\n", o->app, l->end.why);
        } else {
            l->report = bare_report_load(report);
            if (l->end.perhaps_abort && !l->report.text) l->end.crashed = true;   /* no report: no window yet, so nothing told abort() apart */
            ran = true;
        }
    }
    free(home), free(script), free(report), free(env[0]), free(env[1]), free(env[2]), free(here);
    for (int i = 0; i < PROFILE_VARIABLES; i++) free(env[FIXED + i]);   /* NULL with --keep-profile */
    return ran;
}

void bare_launch_end(BareLaunch *l) {
    bare_report_free(&l->report);
    if (*l->folder && !bare_delete_folder(l->folder)) fprintf(stderr, "bare: couldn't delete the test's folder %s\n", l->folder);
    free(l->output);
    memset(l, 0, sizeof *l);
}
