/* Something is loaded on the app's own thread for a second, behind a spinner. "still" as the first argument: without a spinner, so the app
 * sleeps until the thread wakes it. "after-wait": as still, but the thread starts only when the script's wait is over. The app sees that by
 * its clock, so it doesn't matter how long the start of the app and of the script takes on a busy computer. */
#include "bare.h"
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

static volatile int loaded;

static void load(void) {
#ifdef _WIN32
    Sleep(1000);
#else
    sleep(1);
#endif
    loaded = 42;
    bare_wake();
}

#ifdef _WIN32
static DWORD WINAPI loader(LPVOID arg) { (void)arg; load(); return 0; }
#else
static void *loader(void *arg) { (void)arg; load(); return NULL; }
#endif

#ifdef _WIN32
static HANDLE thread;
static void start(void) { thread = CreateThread(NULL, 0, loader, NULL, 0, NULL); }
static void finish(void) {
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
}
#else
static pthread_t thread;
static void start(void) { pthread_create(&thread, NULL, loader, NULL); }
static void finish(void) { pthread_join(thread, NULL); }
#endif

int main(int argc, char **argv) {
    bool after_wait = argc > 1 && !strcmp(argv[1], "after-wait"), still = after_wait || (argc > 1 && !strcmp(argv[1], "still"));
    bool started = !after_wait;
    if (!bare_window(300, 200, "Loader")) return 1;
    if (started) start();
    double last = bare_time();
    while (bare_frame()) {
        if (!started && bare_time() - last > 1) {
            started = true;
            start();
        }
        last = bare_time();
        bare_continuous(!loaded && !still);
        bare_column(.padding = 20, .gap = 10) {
            if (loaded) {
                bare_textf("Loaded %d", loaded);
            } else {
                bare_text("Loading", .size = 14);
                if (!still) bare_box(.width = 20 + (float)((int)(bare_time() * 30) % 20), .height = 6, .color = bare_theme()->accent);
            }
        }
    }
    if (started) finish();
    bare_quit();
    return 0;
}
