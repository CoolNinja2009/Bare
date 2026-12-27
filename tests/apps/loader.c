/* Something is loaded on the app's own thread for a second, behind a spinner. "still" as the first argument: without a spinner, so the app
 * sleeps until the thread wakes it. */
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

int main(int argc, char **argv) {
    bool still = argc > 1 && !strcmp(argv[1], "still");
    if (!bare_window(300, 200, "Loader")) return 1;
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, loader, NULL, 0, NULL);
#else
    pthread_t thread;
    pthread_create(&thread, NULL, loader, NULL);
#endif
    while (bare_frame()) {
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
#ifdef _WIN32
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
#else
    pthread_join(thread, NULL);
#endif
    bare_quit();
    return 0;
}
