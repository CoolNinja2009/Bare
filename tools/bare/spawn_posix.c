/* spawn_posix.c: spawn.h on Linux and macOS. */
#if !defined(__APPLE__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "spawn.h"
#include "../../src/test/clock.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define END_S 5.0   /* the app's time to end once the script is done */

extern char **environ;

static void *need(void *p) {
    if (!p) { fprintf(stderr, "bare: out of memory\n"); exit(2); }
    return p;
}

/* This process' environment with s->env over it. Only the array is new. */
static char **environment(const BareSpawn *s) {
    size_t n = 0, at = 0;
    while (environ && environ[n]) n++;
    char **all = need(calloc(n + (size_t)s->env_count + 1, sizeof *all));
    for (size_t i = 0; i < n; i++) {
        bool replaced = false;
        for (int k = 0; k < s->env_count; k++) {
            size_t name = strcspn(s->env[k], "=") + 1;
            replaced = replaced || !strncmp(environ[i], s->env[k], name);
        }
        if (!replaced) all[at++] = environ[i];
    }
    for (int k = 0; k < s->env_count; k++)
        if (strchr(s->env[k], '=')[1]) all[at++] = (char *)s->env[k];
    return all;
}

/* ---- the launch ------------------------------------------------------------- */

static volatile sig_atomic_t stop;
static void on_signal(int sig) { (void)sig; stop = 1; }

static const int stops[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };
enum { STOPS = sizeof stops / sizeof stops[0] };

/* The app is in a group of its own, so Ctrl+C in the terminal doesn't reach it: this tool has to end it. */
static struct sigaction old[STOPS];

void bare_hold_stop(void) {
    struct sigaction ours;
    memset(&ours, 0, sizeof ours);
    ours.sa_handler = on_signal;   /* without SA_RESTART: it ends a sleep */
    sigemptyset(&ours.sa_mask);
    stop = 0;
    for (int i = 0; i < STOPS; i++) {
        sigaction(stops[i], NULL, &old[i]);
        if (old[i].sa_handler != SIG_IGN) sigaction(stops[i], &ours, NULL);   /* nohup stays */
    }
}

void bare_release_stop(void) {
    for (int i = 0; i < STOPS; i++) sigaction(stops[i], &old[i], NULL);
}

static int start(const BareSpawn *s, pid_t *pid) {
    posix_spawn_file_actions_t files;
    posix_spawnattr_t attr;
    int error = posix_spawn_file_actions_init(&files);
    if (error) return error;
    if ((error = posix_spawnattr_init(&attr))) {
        posix_spawn_file_actions_destroy(&files);
        return error;
    }
    char **args = need(calloc((size_t)s->arg_count + 2, sizeof *args)), **env = environment(s);
    args[0] = (char *)s->exe;
    for (int i = 0; i < s->arg_count; i++) args[i + 1] = (char *)s->args[i];
    sigset_t none, normal;
    sigemptyset(&none);
    sigemptyset(&normal);
    for (int i = 0; i < STOPS; i++) sigaddset(&normal, stops[i]);
    sigaddset(&normal, SIGCHLD);
    if (!error) error = posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    if (!error) error = posix_spawn_file_actions_addopen(&files, 1, s->output, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0600);
    if (!error) error = posix_spawn_file_actions_adddup2(&files, 1, 2);
    if (!error) error = posix_spawnattr_setpgroup(&attr, 0);
    if (!error) error = posix_spawnattr_setsigmask(&attr, &none);
    if (!error) error = posix_spawnattr_setsigdefault(&attr, &normal);
    if (!error) error = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    if (!error) error = posix_spawn(pid, s->exe, &files, &attr, args, env);
    free(args), free(env);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&files);
    return error;
}

/* Has it ended? Its exit code isn't fetched yet (WNOWAIT): until then no other process can get its number, so the kill that
 * follows can't hit a stranger. -1: the system lost it. */
static int ended(pid_t pid) {
    siginfo_t info;
    memset(&info, 0, sizeof info);
    int got;
    do got = waitid(P_PID, (id_t)pid, &info, WEXITED | WNOHANG | WNOWAIT);
    while (got < 0 && errno == EINTR);
    return got < 0 ? -1 : info.si_pid == pid;
}

/* Until it ends or may not go on. False: the system lost it. */
static bool watch(const BareSpawn *s, pid_t pid, BareSpawnResult *r) {
    double end = r->started_at + s->timeout, asked = 0;
    bool over = false;
    for (int gone; (gone = ended(pid)) != 1;) {
        if (gone < 0) return false;
        double now = bare__clock();
        if (stop) { r->interrupted = true; return true; }
        if (!over && s->over && now - asked >= 0.05) {
            asked = now;
            if (s->over(s->user)) over = true, end = now + END_S;
        }
        if (now >= end) {
            if (!over && s->over && s->over(s->user)) { over = true, end = now + END_S; continue; }
            r->timed_out = true;
            return true;
        }
        nanosleep(&(struct timespec){ 0, 5000000 }, NULL);
    }
    return true;
}

/* A parent can leave SIGCHLD ignored, and exec keeps that. Then the system throws a child's exit code away. old_one: to put back. */
static void keep_exit_codes(struct sigaction *old_one) {
    struct sigaction normal;
    memset(&normal, 0, sizeof normal);
    normal.sa_handler = SIG_DFL;
    sigemptyset(&normal.sa_mask);
    sigaction(SIGCHLD, &normal, old_one);
}

#ifdef __APPLE__
bool bare_may_empty_cache(void) { return geteuid() == 0; }

bool bare_empty_cache(void) {
    char *args[] = { "purge", NULL };
    pid_t pid, got = -1;
    int status = 0;
    struct sigaction child;
    keep_exit_codes(&child);
    if (posix_spawn(&pid, "/usr/sbin/purge", NULL, NULL, args, environ)) pid = 0;
    if (pid) do got = waitpid(pid, &status, 0);
    while (got < 0 && errno == EINTR && !stop);
    sigaction(SIGCHLD, &child, NULL);
    return pid && got == pid && WIFEXITED(status) && !WEXITSTATUS(status);
}
#else
#define DROP "/proc/sys/vm/drop_caches"
bool bare_may_empty_cache(void) { return geteuid() == 0 && !access(DROP, W_OK); }   /* in a container root may not */

bool bare_empty_cache(void) {
    sync();   /* what isn't written yet would stay */
    int fd = open(DROP, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return false;
    bool ok = write(fd, "3", 1) == 1;
    return !close(fd) && ok;
}
#endif

BareSpawnResult bare_spawn(const BareSpawn *s) {
    BareSpawnResult r = { 0 };
    if (stop) { r.interrupted = true; return r; }
    struct sigaction child;
    keep_exit_codes(&child);
    pid_t pid = 0;
    r.started_at = bare__clock();
    int error = start(s, &pid);
    r.started = !error;
    if (error) snprintf(r.why, sizeof r.why, "%s", strerror(error));
    if (r.started) {
        /* When the system lost it, its number may be another's by now: no kill */
        if (watch(s, pid, &r)) kill(-pid, SIGKILL);   /* the app if it is there, and in any case its children */
        int status = 0;
        pid_t got;
        do got = waitpid(pid, &status, 0);
        while (got < 0 && errno == EINTR);
        if (got != pid) {
            r.started = false;   /* nobody knows how it ended, so there is no verdict */
            snprintf(r.why, sizeof r.why, "it started, but its end was lost: %s", strerror(errno));
        }
        bool by_signal = got == pid && WIFSIGNALED(status);
        if (!by_signal || WTERMSIG(status) != SIGKILL) r.timed_out = false;   /* it ended by itself just before */
        r.crashed = by_signal && !r.timed_out && !r.interrupted;
        r.exit_code = by_signal ? 128 + WTERMSIG(status) : got == pid ? WEXITSTATUS(status) : -1;
        if (r.crashed) snprintf(r.why, sizeof r.why, "%s (signal %d)", strsignal(WTERMSIG(status)), WTERMSIG(status));
    }
    sigaction(SIGCHLD, &child, NULL);
    return r;
}

/* ---- the same command, once more (bare cc) ------------------------------------ */

static volatile sig_atomic_t told, child_pid;

/* A terminal tells both programs, but make tells only this one. */
static void pass_on(int sig) {
    int was = errno;
    told = sig;
    if (child_pid > 0) kill((pid_t)child_pid, sig);
    errno = was;
}

int bare_run_rest(int from, char *const *argv, const char *output, bool *stopped) {
    posix_spawn_file_actions_t files;
    posix_spawnattr_t attr;
    struct sigaction ours, before[STOPS], child;
    sigset_t held, was;
    pid_t pid = 0;
    if (posix_spawn_file_actions_init(&files) || posix_spawnattr_init(&attr)) return 127;
    if (output) {
        posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&files, 1, output, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0600);
        posix_spawn_file_actions_adddup2(&files, 1, 2);
    }
    memset(&ours, 0, sizeof ours);
    ours.sa_handler = pass_on;
    sigemptyset(&ours.sa_mask);
    told = 0, child_pid = 0;
    keep_exit_codes(&child);
    sigemptyset(&held);
    for (int i = 0; i < STOPS; i++) sigaddset(&held, stops[i]);
    sigprocmask(SIG_BLOCK, &held, &was);        /* one that comes before the child has its number would be lost */
    for (int i = 0; i < STOPS; i++) {
        sigaction(stops[i], NULL, &before[i]);
        if (before[i].sa_handler != SIG_IGN) sigaction(stops[i], &ours, NULL);
    }
    posix_spawnattr_setsigmask(&attr, &was);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK);
    int error = posix_spawnp(&pid, argv[from], &files, &attr, argv + from, environ), status = 0;
    if (!error) child_pid = pid;
    sigprocmask(SIG_SETMASK, &was, NULL);
    pid_t got = -1;
    if (!error) do got = waitpid(pid, &status, 0);
    while (got < 0 && errno == EINTR);
    child_pid = 0;
    for (int i = 0; i < STOPS; i++) sigaction(stops[i], &before[i], NULL);
    sigaction(SIGCHLD, &child, NULL);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&files);
    if (error && !output) fprintf(stderr, "bare: can't start %s: %s\n", argv[from], strerror(error));
    bool by_signal = got == pid && !error && WIFSIGNALED(status);
    *stopped = told || by_signal;
    /* So that ninja and make see the same end. Not with an output: its folder is still there, and the caller deletes it. */
    if (!output && by_signal && told == WTERMSIG(status)) raise(told);
    return error || got != pid ? 127 : by_signal ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
}

/* ---- files ------------------------------------------------------------------ */

char **bare_arguments(int *argc, char **argv) { (void)argc; return argv; }
FILE *bare_open(const char *path, const char *mode) { return fopen(path, mode); }

bool bare_is_file(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode);
}

bool bare_current_folder(char *out, int cap) { return getcwd(out, (size_t)cap) != NULL; }

bool bare_make_folder(char *out, int cap) {
    const char *temp = getenv("TMPDIR");
    if (!temp || *temp != '/') temp = "/tmp";   /* a relative one would mean another place once the app changes its folder */
    int n = snprintf(out, (size_t)cap, "%s/bare-test-XXXXXX", temp);
    return n > 0 && n < cap && mkdtemp(out);
}

bool bare_new_folder(const char *path) { return !mkdir(path, 0700); }

/* What `name` is in the folder `in`. Only a real folder is opened (O_NOFOLLOW), and its contents are deleted by way of that opening, so
 * no link leads out, also not one that takes a folder's place meanwhile. */
static bool delete_all(int in, const char *name) {
    if (!unlinkat(in, name, 0) || errno == ENOENT) return true;
    const int how = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    struct stat st;
    int fd = openat(in, name, how);
    if (fd < 0 && errno == EACCES && !fstatat(in, name, &st, AT_SYMLINK_NOFOLLOW) && S_ISDIR(st.st_mode) && !fchmodat(in, name, 0700, 0))
        fd = openat(in, name, how);   /* the app took its own rights away */
    if (fd < 0) return false;
    fchmod(fd, 0700);
    DIR *all = fdopendir(fd);
    if (!all) { close(fd); return false; }
    bool gone = true;
    for (struct dirent *e; (e = readdir(all)) != NULL;)
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && !delete_all(fd, e->d_name)) gone = false;
    closedir(all);
    return !unlinkat(in, name, AT_REMOVEDIR) && gone;
}

bool bare_delete_folder(const char *path) {
    bool gone = false;
    for (int i = 0; i < 40 && !gone; i++) {
        if (i) nanosleep(&(struct timespec){ 0, 50000000 }, NULL);
        gone = delete_all(AT_FDCWD, path);
    }
    return gone;
}
