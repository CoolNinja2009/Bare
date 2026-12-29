/* Runs the bare tool and looks at the windows of every desktop meanwhile. None of the test's processes may have one on a desktop that
 * the user can see, or be the one in front. It only looks: it opens, moves and closes nothing.
 *
 *     test_unseen_win32 EXIT WINDOWS COMMAND...
 *
 * EXIT is the exit code to expect. WINDOWS: how many windows the app opens by itself. They have to be seen on the tool's hidden
 * desktop, which also shows that this test can see windows at all. 0: not even there may one be visible. A graphics driver makes hidden
 * ones for itself (--gpu), which are fine there. */
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOST 128

typedef struct Processes { DWORD count, id[MOST]; } Processes;

static struct {
    HANDLE job;
    Processes now;
    char private_name[64], desktop[128];
    bool is_private;
    int  hidden, most_hidden;   /* visible windows on the private desktop, where they are hidden from the user */
    int  bad;
} w;

static Processes processes(void) {
    struct { JOBOBJECT_BASIC_PROCESS_ID_LIST list; ULONG_PTR more[MOST]; } l;
    Processes p = { 0 };
    memset(&l, 0, sizeof l);
    if (!QueryInformationJobObject(w.job, JobObjectBasicProcessIdList, &l, sizeof l, NULL) && GetLastError() != ERROR_MORE_DATA) return p;
    for (DWORD i = 0; i < l.list.NumberOfProcessIdsInList && i < MOST; i++) p.id[p.count++] = (DWORD)l.list.ProcessIdList[i];
    return p;
}

static bool has(const Processes *p, DWORD id) {
    for (DWORD i = 0; i < p->count; i++) if (p->id[i] == id) return true;
    return false;
}

/* Asked again: the number of a process that ended since can be a stranger's by now. */
static bool is_ours(HWND window, DWORD *id) {
    *id = 0;
    GetWindowThreadProcessId(window, id);
    if (!*id || !has(&w.now, *id)) return false;
    Processes again = processes();
    return has(&again, *id);
}

static void complain(const char *what, HWND window, DWORD id) {
    char title[100] = "", name[100] = "";
    GetWindowTextA(window, title, sizeof title);
    GetClassNameA(window, name, sizeof name);
    printf("FAIL %s: process %lu, class \"%s\", title \"%s\", %s\n", what, id, name, title, IsWindowVisible(window) ? "visible" : "not visible");
    w.bad++;
}

static bool none_visible;   /* WINDOWS is 0 */

static BOOL CALLBACK on_window(HWND window, LPARAM unused) {
    (void)unused;
    DWORD id;
    if (!is_ours(window, &id)) return TRUE;
    if (!w.is_private) complain(w.desktop, window, id);
    else if (IsWindowVisible(window) && none_visible) complain("a visible window on the private desktop", window, id);
    else if (IsWindowVisible(window)) w.hidden++;
    return w.bad < 10;
}

static BOOL CALLBACK on_desktop(LPSTR name, LPARAM unused) {
    (void)unused;
    HDESK d = OpenDesktopA(name, 0, FALSE, DESKTOP_READOBJECTS | DESKTOP_ENUMERATE);
    if (!d) return TRUE;   /* that of the login screen, and nothing of ours can be on it */
    snprintf(w.desktop, sizeof w.desktop, "a window on the desktop %s", name);
    w.is_private = !strcmp(name, w.private_name);
    w.hidden = 0;
    EnumDesktopWindows(d, on_window, 0);
    if (w.hidden > w.most_hidden) w.most_hidden = w.hidden;
    CloseDesktop(d);
    return TRUE;
}

static void look(void) {
    DWORD id;
    w.now = processes();
    EnumDesktopsA(GetProcessWindowStation(), on_desktop, 0);
    HWND front = GetForegroundWindow();
    if (front && is_ours(front, &id)) complain("it is in front", front, id);
}

static int run(int argc, char **argv, const char *timeout, DWORD *code) {
    static char line[8192];
    line[0] = 0;
    for (int i = 3; i < argc; i++) {   /* no argument here has a quote */
        size_t n = strlen(line);
        snprintf(line + n, sizeof line - n, "\"%s\" ", argv[i]);
    }
    if (timeout) snprintf(line + strlen(line), sizeof line - strlen(line), "--timeout %s", timeout);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = { 0 };
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    w.job = CreateJobObjectA(NULL, NULL);
    STARTUPINFOA si = { .cb = sizeof si, .dwFlags = STARTF_USESTDHANDLES };
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION p;
    printf("%s\n", line);
    fflush(stdout);
    /* the tool's own job for the app is inside this one, so its processes are in both */
    if (!w.job || !SetInformationJobObject(w.job, JobObjectExtendedLimitInformation, &limit, sizeof limit) ||
        !CreateProcessA(NULL, line, NULL, NULL, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW, NULL, NULL, &si, &p)) {
        printf("can't start it: error %lu\n", GetLastError());
        return 1;
    }
    snprintf(w.private_name, sizeof w.private_name, "bare-test");   /* other tests' windows are on it too: is_ours */
    if (!AssignProcessToJobObject(w.job, p.hProcess)) {
        printf("no job: error %lu\n", GetLastError());
        TerminateProcess(p.hProcess, 1);
        return 1;
    }
    ResumeThread(p.hThread);
    int looks = 0;
    do look(), looks++; while (w.bad < 10 && WaitForSingleObject(p.hProcess, 2) == WAIT_TIMEOUT);
    if (w.bad >= 10) TerminateJobObject(w.job, 1);
    WaitForSingleObject(p.hProcess, INFINITE);
    GetExitCodeProcess(p.hProcess, code);
    CloseHandle(p.hThread), CloseHandle(p.hProcess), CloseHandle(w.job);
    printf("exit code %lu, looked %d times, at most %d windows on the private desktop\n", *code, looks, w.most_hidden);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 4) return 100;
    DWORD want = (DWORD)atoi(argv[1]), code = 0;
    int windows = atoi(argv[2]);
    none_visible = !windows;
    /* An app that blocks gets 3 s. A slow machine may need more to come that far. */
    static const char *const times[] = { "3", "10", "25" };
    for (int i = 0; i < 3; i++) {
        if (run(argc, argv, windows ? times[i] : NULL, &code)) return 1;
        if (w.bad || code != want || w.most_hidden >= windows) break;
    }
    if (code != want) printf("FAIL expected exit code %lu\n", want), w.bad++;
    if (w.most_hidden < windows) printf("FAIL the app's %d windows were never there, so this proves nothing\n", windows), w.bad++;
    return w.bad != 0;
}
