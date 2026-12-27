/* Stops answering in its first frame. hang after: only when the test is over. hang before: before it opens a window.
 * hang child FILE: also starts itself as hang keep FILE, which goes on writing to FILE until it is killed. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L   /* nanosleep, fork */
#endif
#include "bare.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#include <windows.h>
#else
#include <time.h>
#include <unistd.h>
#endif

static void nap(void) {   /* 20 ms */
#ifdef _WIN32
    Sleep(20);
#else
    nanosleep(&(struct timespec){ 0, 20000000 }, NULL);
#endif
}

static void keep(const char *path) {
    for (;; nap()) {
        FILE *f = fopen(path, "ab");
        if (!f) continue;
        fputc('.', f);
        fclose(f);
    }
}

static void start_child(const char *self, const char *path) {
#ifdef _WIN32
    char me[1024], file[1024];   /* _spawnl joins the arguments with spaces and quotes nothing */
    snprintf(me, sizeof me, "\"%s\"", self);
    snprintf(file, sizeof file, "\"%s\"", path);
    if (_spawnl(_P_NOWAIT, self, me, "keep", file, NULL) == -1) perror("child");
#else
    if (fork() == 0) {
        execl(self, self, "keep", path, (char *)NULL);
        _exit(1);
    }
#endif
}

int main(int argc, char **argv) {
    const char *how = argc > 1 ? argv[1] : "";
    if (!strcmp(how, "keep") && argc > 2) keep(argv[2]);
    if (!strcmp(how, "child") && argc > 2) start_child(argv[0], argv[2]);
    while (!strcmp(how, "before")) nap();
    if (!bare_window(200, 100, "Hang")) return 1;
    while (bare_frame())
        while (strcmp(how, "after")) nap();
    for (;;) nap();
}
