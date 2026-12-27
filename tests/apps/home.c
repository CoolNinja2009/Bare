/* Looks where the variables for the user's folders lead, and with `write` leaves things there that are awkward to delete.
 *   home REAL [write] [crash | hang] LOG
 * REAL is what the test says is the user's home: nothing is ever written there. LOG appears when everything is written, with all of its lines. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700   /* symlink */
#endif
#include "bare.h"
#include "log.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#include <shlobj.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static const char *const names[] = { "HOME", "USERPROFILE", "APPDATA", "LOCALAPPDATA", "XDG_CONFIG_HOME", "XDG_DATA_HOME",
                                     "XDG_CACHE_HOME", "XDG_STATE_HOME" };
enum { NAMES = sizeof names / sizeof names[0] };

static bool write_file(const char *folder, const char *name) {
    char path[2048];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fputs("a setting", f);
    return !fclose(f);
}

/* Every account has these, so an app may write there without making them. */
static const char *const usual[] = { "Documents", "Desktop", "Downloads", "Pictures", "Music",
#ifdef __APPLE__
                                     "Movies" };
#else
                                     "Videos" };
#endif

static int write_usual(const char *home) {
    char path[2048];
    int wrote = 0;
    for (size_t i = 0; i < sizeof usual / sizeof usual[0]; i++) {
        snprintf(path, sizeof path, "%s/%s", home, usual[i]);
        if (write_file(path, "new.txt")) wrote++;
    }
    return wrote;
}

/* The one that the system names. NULL: it is new and can be written to. */
static const char *documents_wrong(const char *home) {
    char path[2048];
#ifdef _WIN32
    if (SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, 0, path) != S_OK) return "unknown to the system";
    /* A user can have moved it to another drive. The system says so whatever the variables are, and nothing may be written there. */
    if (_strnicmp(path, home, strlen(home))) return strstr(path, "bare-test-") ? "in another test's folder" : NULL;
#else
    snprintf(path, sizeof path, "%s/Documents", home);
#endif
    return write_file(path, "by the system's name.txt") ? NULL : "not there";
}

/* A file that can't be written to, a folder in a folder, and links to the real home, which has to survive. */
static bool write_awkward(const char *home, const char *real) {
    char a[2048], b[2100];
    snprintf(a, sizeof a, "%s/deep", home);
    snprintf(b, sizeof b, "%s/deep/deeper", home);
#ifdef _WIN32
    char line[4500];
    bool ok = !_mkdir(a) && !_mkdir(b) && write_file(b, "fixed.txt");
    snprintf(line, sizeof line, "%s/fixed.txt", b);
    ok = ok && !_chmod(line, 0400);
    snprintf(line, sizeof line, "mklink /J \"%s\\link\" \"%s\"", a, real);
    for (char *c = strchr(line, '"'); *c; c++) if (*c == '/') *c = '\\';
    return ok && !system(line);
#else
    char link[2100], file[2100];
    snprintf(link, sizeof link, "%s/link", a);
    snprintf(file, sizeof file, "%s/precious.txt", real);
    bool ok = !mkdir(a, 0700) && !mkdir(b, 0700) && write_file(b, "fixed.txt") && !symlink(real, link);
    snprintf(link, sizeof link, "%s/link to a file", a);
    return ok && !symlink(file, link) && !chmod(b, 0);
#endif
}

int main(int argc, char **argv) {
    if (argc < 3) return 9;
    const char *real = argv[1], *how = argc > 3 ? argv[argc - 2] : "";
    bool new_home[NAMES] = { false }, writes = argc > 3 && !strcmp(argv[2], "write");
    int wrote = 0;
    for (int i = 0; i < NAMES; i++) {
        const char *at = getenv(names[i]);
        new_home[i] = at && strncmp(at, real, strlen(real)) && strstr(at, "bare-test-");
        if (writes && new_home[i] && write_file(at, "new.txt")) wrote++;
    }
    bool awkward = writes && new_home[0] && write_awkward(getenv("HOME"), real);
    char part[2048];   /* who waits for LOG must find all of it */
    snprintf(part, sizeof part, "%s.part", argv[argc - 1]);
    log_open(2, (char *[]){ argv[0], part });
    for (int i = 0; i < NAMES; i++) {
        const char *at = getenv(names[i]);
        say("%s is %s", names[i], new_home[i] ? "new" : at && !strncmp(at, real, strlen(real)) ? "real" : "something else");
    }
    if (writes) say("wrote %d files%s", wrote, awkward ? " and more" : "");
    if (writes && new_home[0]) {
        say("wrote in %d usual folders", write_usual(getenv("HOME")));
        const char *wrong = documents_wrong(getenv("HOME"));
        say("Documents is %s", wrong ? wrong : "new");
    }
    if (log_file == stdout || fclose(log_file)) return 8;
    remove(argv[argc - 1]);   /* an earlier start's: Windows renames over nothing */
    if (rename(part, argv[argc - 1])) return 8;
    if (!bare_window(200, 100, "Home")) return 1;
    while (bare_frame()) {
        if (!strcmp(how, "crash")) { volatile int *nowhere = NULL; *nowhere = 1; }
        for (volatile int busy = 1; !strcmp(how, "hang") && busy;) {}   /* volatile: a compiler may drop an endless loop that does nothing */
    }
    bare_quit();
}
