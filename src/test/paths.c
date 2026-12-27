/* paths.c: see paths.h. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700   /* realpath */
#endif
#include "paths.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static char folder[BARE_PATH_BYTES];   /* the tool's, "" = unknown */

#ifdef _WIN32
#define SLASH '\\'
static bool is_slash(char c) { return c == '/' || c == '\\'; }

static bool wide(const char *s, wchar_t *out) { return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, out, BARE_PATH_BYTES) > 0; }
static bool narrow(const wchar_t *s, char *out, size_t size) { return WideCharToMultiByte(CP_UTF8, 0, s, -1, out, (int)size, NULL, NULL) > 0; }

bool bare__path_env(const char *name, char *out, size_t size) {   /* getenv can't have every name */
    static wchar_t w_name[BARE_PATH_BYTES], w[BARE_PATH_BYTES];
    DWORD n = wide(name, w_name) ? GetEnvironmentVariableW(w_name, w, BARE_PATH_BYTES) : 0;
    return n > 0 && n < BARE_PATH_BYTES && narrow(w, out, size);
}

static bool here(char *out, size_t size) {
    static wchar_t w[BARE_PATH_BYTES];
    DWORD n = GetCurrentDirectoryW(BARE_PATH_BYTES, w);
    return n > 0 && n < BARE_PATH_BYTES && narrow(w, out, size);
}

/* C:\x, \\server\x. Not C:x or \x, which depend on where the app is: they are put together with the tool's folder below. */
static bool whole(const char *p) { return (p[0] && p[1] == ':' && is_slash(p[2])) || (is_slash(p[0]) && is_slash(p[1])); }

BarePathKind bare__path_kind(const char *path) {
    static wchar_t w[BARE_PATH_BYTES];
    DWORD a = wide(path, w) ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
    return a == INVALID_FILE_ATTRIBUTES ? BARE_PATH_NONE : a & FILE_ATTRIBUTE_DIRECTORY ? BARE_PATH_FOLDER : BARE_PATH_FILE;
}

static void make_folder(const char *path) {
    static wchar_t w[BARE_PATH_BYTES];
    if (wide(path, w)) _wmkdir(w);
}

FILE *bare__path_open(const char *path, const char *mode) {
    static wchar_t w[BARE_PATH_BYTES];
    wchar_t m[4] = { (wchar_t)mode[0], (wchar_t)mode[1] };
    return wide(path, w) ? _wfopen(w, m) : NULL;
}
#else
#define SLASH '/'
static bool is_slash(char c) { return c == '/'; }

bool bare__path_env(const char *name, char *out, size_t size) {
    const char *s = getenv(name);
    if (!s || !*s || strlen(s) >= size) return false;
    strcpy(out, s);
    return true;
}

static bool here(char *out, size_t size) { return getcwd(out, size) != NULL; }
static bool whole(const char *p) { return *p == '/'; }

BarePathKind bare__path_kind(const char *path) {
    struct stat s;
    return stat(path, &s) ? BARE_PATH_NONE : S_ISDIR(s.st_mode) ? BARE_PATH_FOLDER : BARE_PATH_FILE;
}

static void make_folder(const char *path) { mkdir(path, 0777); }
FILE *bare__path_open(const char *path, const char *mode) { return fopen(path, mode); }
#endif

void bare__path_start(void) {
    if (!bare__path_env("BARE_TEST_FOLDER", folder, sizeof folder) && !here(folder, sizeof folder)) folder[0] = 0;
}

#ifndef _WIN32
/* After a symbolic link .. is the folder above the one that it leads to, and only the system knows that. It leaves the folders as they are
 * when they don't exist, so that nothing is found that the system wouldn't find. */
static bool resolve(const char *path, char *out, size_t size) {
    const char *name = bare__path_name(path);
    bool all = bare__path_ends_as_folder(path);
    char *in = malloc((size_t)(name - path) + 1);
    if (in) memcpy(in, path, (size_t)(name - path)), in[name - path] = 0;
    char *real = in ? realpath(all ? path : in, NULL) : NULL;
    int n = !real ? snprintf(out, size, "%s", path) : all ? snprintf(out, size, "%s", real) :
            snprintf(out, size, "%s%s%s", real, strcmp(real, "/") ? "/" : "", name);
    free(in);
    free(real);
    return n >= 0 && (size_t)n < size;
}

static bool goes_up(const char *path) {
    for (const char *s = path; (s = strstr(s, "/..")) != NULL; s += 3) if (!s[3] || s[3] == '/') return true;
    return false;
}
#endif

/* How much of a whole path isn't a folder's name and can't be left with ..: C:\ or \\server\share\ or / */
static size_t root_of(const char *p) {
#ifdef _WIN32
    if (p[1] == ':') return 3;
    size_t n = 2;
    for (int parts = 0; p[n] && parts < 2; n++) if (is_slash(p[n])) parts++;
    return n;
#else
    (void)p;
    return 1;
#endif
}

bool bare__path_full(const char *path, char *out, size_t size) {
    static char all[BARE_PATH_BYTES * 2];
    if (!whole(path) && !folder[0]) return false;
#ifdef _WIN32
    if (path[0] && path[1] == ':' && !whole(path)) return false;       /* C:x: on a drive that has its own current folder */
    int drive = is_slash(path[0]) && !whole(path) ? 2 : BARE_PATH_BYTES;   /* \x: on the drive of the tool's folder */
#else
    int drive = BARE_PATH_BYTES;
#endif
    int n = whole(path) ? snprintf(all, sizeof all, "%s", path) : snprintf(all, sizeof all, "%.*s%c%s", drive, folder, SLASH, path);
    if (n < 0 || (size_t)n >= sizeof all) return false;
#ifndef _WIN32
    if (goes_up(all)) return resolve(all, out, size);
#endif
    size_t root = root_of(all), to = 0;
    if (root >= size || root > (size_t)n) return false;
    for (; to < root; to++) out[to] = is_slash(all[to]) ? SLASH : all[to];
    for (const char *s = all + root; *s;) {
        const char *end = s;
        while (*end && !is_slash(*end)) end++;
        size_t part = (size_t)(end - s);
        if (part == 2 && s[0] == '.' && s[1] == '.') {
            while (to > root && !is_slash(out[to - 1])) to--;
            if (to > root) to--;                                        /* its slash */
        } else if (part && !(part == 1 && *s == '.')) {
            if (to + part + 2 > size) return false;
            if (to > root) out[to++] = SLASH;
            memcpy(out + to, s, part);
            to += part;
        }
        s = *end ? end + 1 : end;
    }
    out[to] = 0;
    return true;
}

const char *bare__path_name(const char *path) {
    const char *name = path;
    for (; *path; path++) if (is_slash(*path)) name = path + 1;
    return name;
}

bool bare__path_ends_as_folder(const char *path) {
    const char *name = bare__path_name(path);
    return !*name || !strcmp(name, ".") || !strcmp(name, "..");
}

bool bare__path_loses_end(const char *path) {
#ifdef _WIN32
    for (const char *s = path; *s;) {
        const char *end = s;
        while (*end && !is_slash(*end)) end++;
        size_t n = (size_t)(end - s);
        bool dots = (n == 1 && *s == '.') || (n == 2 && s[0] == '.' && s[1] == '.');
        if (n && !dots && (end[-1] == '.' || end[-1] == ' ')) return true;
        s = *end ? end + 1 : end;
    }
#else
    (void)path;
#endif
    return false;
}

bool bare__path_folder(const char *path, char *out, size_t size) {
    size_t n = (size_t)(bare__path_name(path) - path);
    if (!n || n >= size) return false;
    memcpy(out, path, n);
    out[n] = 0;
    return true;
}

bool bare__path_can_be_named(const char *path) {
    if (bare__path_ends_as_folder(path)) return false;
#ifdef _WIN32
    const char *name = bare__path_name(path);
    if (strpbrk(name, "<>:\"|?*")) return false;
    static const char *const devices[] = { "con", "prn", "aux", "nul", "com", "lpt" };   /* also nul.txt; the last two with a digit */
    size_t n = strcspn(name, ".");
    for (int i = 0; i < 6; i++)
        if (n == (i < 4 ? 3u : 4u) && !_strnicmp(name, devices[i], 3) && (i < 4 || (name[3] >= '1' && name[3] <= '9'))) return false;
#endif
    return true;
}

void bare__path_make_folders(const char *path) {
    char part[BARE_PATH_BYTES];
    size_t n = strlen(path);
    if (n >= sizeof part) return;
    for (size_t i = root_of(path); i < n; i++) {
        if (!is_slash(path[i])) continue;
        memcpy(part, path, i);
        part[i] = 0;
        make_folder(part);
    }
}

/* Its name leaves the environment: a Bare app that this one starts is hidden too, but must not write its own `done` into this report. */
bool bare__path_report(char *out, size_t size) {
    static char path[BARE_PATH_BYTES];
    if (!bare__path_env("BARE_TEST_REPORT", path, sizeof path)) {
        fprintf(stderr, "bare: BARE_TEST is set, but not BARE_TEST_REPORT, so nobody would see this app or its test. Start it with: bare test APP\n");
        exit(2);
    }
    if (!strcmp(path, "-") || strlen(path) >= size) return false;
    strcpy(out, path);
#ifdef _WIN32
    SetEnvironmentVariableW(L"BARE_TEST_REPORT", L"-");
#else
    setenv("BARE_TEST_REPORT", "-", 1);
#endif
    return true;
}
