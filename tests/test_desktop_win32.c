/* Runs the bare tool twice, one after the other, and looks for its hidden desktop in between. It has to be the same one and still there:
 * Windows' compositor (dwm.exe) does work for every new desktop, and some of the load stays after it is gone (open_desktop in
 * tools/bare/spawn_win32.c).
 *
 *     test_desktop_win32 COMMAND... */
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static bool there(const char *name) {
    HDESK d = OpenDesktopA(name, 0, FALSE, DESKTOP_READOBJECTS);   /* closed at once: this test must not be what keeps it */
    if (d) CloseDesktop(d);
    return d != NULL;
}

/* False if the tool made a desktop of its own, or left none behind. */
static bool run(char *line) {
    STARTUPINFOA si = { .cb = sizeof si };
    PROCESS_INFORMATION p;
    char own[64];
    DWORD code = 1;
    if (!CreateProcessA(NULL, line, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &p)) {
        printf("can't start it: error %lu\n", GetLastError());
        return false;
    }
    snprintf(own, sizeof own, "bare-test-%lu", p.dwProcessId);
    bool made_one = false;
    while (WaitForSingleObject(p.hProcess, 1) == WAIT_TIMEOUT) made_one = made_one || there(own);
    GetExitCodeProcess(p.hProcess, &code);
    CloseHandle(p.hThread), CloseHandle(p.hProcess);
    Sleep(300);   /* what goes with the tool is gone by now */
    bool kept = there("bare-test");
    printf("exit code %lu, %s, the shared one is %s\n", code, made_one ? "made a desktop of its own" : "no desktop of its own", kept ? "there" : "gone");
    return !code && !made_one && kept;
}

int main(int argc, char **argv) {
    char line[8192] = "";
    for (int i = 1; i < argc; i++) {   /* no argument here has a quote */
        size_t n = strlen(line);
        snprintf(line + n, sizeof line - n, "\"%s\" ", argv[i]);
    }
    /* It is let go every few minutes, which can be right after a run: then the next one makes it again. */
    for (int i = 0; i < 2; i++) if (run(line) && run(line)) return 0;
    printf("FAIL the runs don't share one hidden desktop\n");
    return 1;
}
