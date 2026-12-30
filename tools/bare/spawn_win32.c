/* spawn_win32.c: spawn.h on Windows 10 and newer. */
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00   /* PROC_THREAD_ATTRIBUTE_JOB_LIST; MinGW's default is Windows 7 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "spawn.h"
#include "../../src/test/clock.h"
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

#define END_S  5.0          /* the app's time to end once the script is done */
#define DESKTOP L"bare-test"   /* tests/test_unseen_win32.c, test_desktop_win32.c and apps/rude.c know this name */
#define KEEP_S  300         /* how long the hidden desktop stays, from when it was made */
#define HELD_S  2.0         /* a killed app goes within milliseconds, whatever its threads wait for, unless Windows itself holds one of them */
#define KILLED 0x62617265u  /* the exit code of what we kill, to tell it from an app that ended at that very moment */

/* ---- text ------------------------------------------------------------------- */

static void *need(void *p) {
    if (!p) { fprintf(stderr, "bare: out of memory\n"); exit(2); }
    return p;
}

static wchar_t *wide(const char *s) {   /* free it */
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = need(calloc((size_t)n + 1, sizeof *w));
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static char *narrow(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = need(calloc((size_t)n + 1, 1));
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

/* What Windows says about an error, in one line. */
static void explain(char *out, size_t cap, const char *what, DWORD error) {
    if (error == ERROR_BAD_EXE_FORMAT) {   /* Windows' own text has a gap for the name */
        snprintf(out, cap, "%sit isn't a program for this computer (error %lu)", what, error);
        return;
    }
    wchar_t text[300] = L"";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS | FORMAT_MESSAGE_MAX_WIDTH_MASK,
                   NULL, error, 0, text, 300, NULL);
    char *s = narrow(text);
    size_t n = strlen(s);
    while (n && s[n - 1] == ' ') s[--n] = 0;
    snprintf(out, cap, "%s%s (error %lu)", what, s, error);
    free(s);
}

/* One argument, so that the app's C runtime reads back the same: backslashes count only before a quote. Returns the new end.
 * It needs room for twice its length and 3 more. */
static wchar_t *quote(wchar_t *to, const wchar_t *arg) {
    *to++ = L'"';
    for (size_t slashes = 0;; arg++) {
        if (*arg == L'\\') { slashes++; continue; }
        for (size_t n = *arg && *arg != L'"' ? slashes : slashes * 2; n; n--) *to++ = L'\\';
        slashes = 0;
        if (!*arg) break;
        if (*arg == L'"') *to++ = L'\\';
        *to++ = *arg;
    }
    *to++ = L'"';
    return to;
}

static wchar_t *command_line(const BareSpawn *s) {
    size_t room = strlen(s->exe) + 4;
    for (int i = 0; i < s->arg_count; i++) room += strlen(s->args[i]) * 2 + 4;
    wchar_t *line = need(calloc(room, sizeof *line)), *exe = wide(s->exe), *at = line;
    /* The program's name has rules of its own: nothing in it is escaped, and a file name can't have a quote. */
    at += swprintf(at, room, L"\"%ls\"", exe);
    free(exe);
    for (int i = 0; i < s->arg_count; i++) {
        wchar_t *arg = wide(s->args[i]);
        *at++ = L' ';
        at = quote(at, arg);
        free(arg);
    }
    return line;
}

static bool same_name(const wchar_t *a, const wchar_t *b) {   /* of "NAME=value"; case doesn't matter here */
    while (*a != L'=' && towupper(*a) == towupper(*b)) a++, b++;
    return *a == L'=' && *b == L'=';
}

/* This process' environment with s->env over it. */
static wchar_t *environment(const BareSpawn *s) {
    wchar_t **own = need(calloc((size_t)s->env_count + 1, sizeof *own)), *all = GetEnvironmentStringsW();
    size_t room = 2;
    for (int i = 0; i < s->env_count; i++) own[i] = wide(s->env[i]), room += wcslen(own[i]) + 1;
    for (const wchar_t *e = all; e && *e; e += wcslen(e) + 1) room += wcslen(e) + 1;
    wchar_t *block = need(calloc(room, sizeof *block)), *at = block;
    for (const wchar_t *e = all; e && *e; e += wcslen(e) + 1) {
        bool replaced = false;   /* never for "=C:=C:\...", the current folder of each drive */
        for (int i = 0; i < s->env_count; i++) replaced = replaced || same_name(e, own[i]);
        if (!replaced) wcscpy(at, e), at += wcslen(e) + 1;
    }
    for (int i = 0; i < s->env_count; i++) {
        size_t n = wcslen(own[i]);
        if (wcschr(own[i], L'=')[1]) wcscpy(at, own[i]), at += n + 1;
        free(own[i]);
    }
    free(own);
    if (all) FreeEnvironmentStringsW(all);
    return block;
}

/* ---- how it ended ----------------------------------------------------------- */

/* Windows has no word for a crash: an unhandled exception ends the process with its code. Those codes are 0xCxxxxxxx (and two of the
 * debugger's), which exit() gives only to a program that asks for them; exit(-1) is 0xFFFFFFFF and isn't one. abort() ends
 * with 0xC0000409 or 3, depending on the C runtime and the build. From an app's first window on it is always the first (src/test/run.c),
 * so 3 is `perhaps_abort`, and the caller knows if there was a window. */
static bool is_crash(DWORD code, char *why, size_t cap) {
    static const struct { DWORD code; const char *text; } known[] = {
        { 3, "abort(), or an app that returns 3" },
        { 0xC0000409, "abort(), a failed assertion or a broken stack" },
        { 0xC0000005, "access violation, a bad pointer" },
        { 0xC00000FD, "stack overflow, endless recursion?" },
        { 0xC0000374, "the heap is corrupted" },
        { 0xC0000094, "integer division by zero" },
        { 0xC000001D, "illegal instruction" },
        { 0xC0000135, "a DLL that it needs is missing" },
        { 0xC0000139, "a DLL that it needs is another version" },
        { 0xC0000142, "a DLL failed to start; with many programs open, Windows can be out of desktop memory" },
        { 0x80000003, "a breakpoint" },
        { 0xE06D7363, "a C++ exception that nobody caught" },
    };
    const char *text = code >> 28 == 0xC ? "an exception" : NULL;
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) if (known[i].code == code) text = known[i].text;
    if (text) snprintf(why, cap, "%s (0x%08lX)", text, code);
    return text != NULL;
}

/* ---- the launch ------------------------------------------------------------- */

static HANDLE stop, cleaned;   /* events, made once: on_ctrl can still wait for the second when main ends */

static BOOL WINAPI on_ctrl(DWORD kind) {   /* on a thread of its own */
    SetEvent(stop);
    /* The console closes, or the user logs off: Windows ends this process when this returns, or after 5 s. */
    if (kind != CTRL_C_EVENT && kind != CTRL_BREAK_EVENT) WaitForSingleObject(cleaned, INFINITE);
    return TRUE;
}

void bare_hold_stop(void) {
    if (!stop) stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!cleaned) cleaned = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!stop || !cleaned) return;   /* then Ctrl+C ends the tool, and the job the app */
    ResetEvent(stop), ResetEvent(cleaned);
    SetConsoleCtrlHandler(on_ctrl, TRUE);
}

void bare_release_stop(void) {
    /* In this order: the second call waits for a running on_ctrl (Windows holds a lock around it), and on_ctrl waits for this event. An
     * on_ctrl that starts in between returns at once, and after the second call none is left, so a later hold may reset the event. */
    if (cleaned) SetEvent(cleaned);
    SetConsoleCtrlHandler(on_ctrl, FALSE);
}

static HANDLE open_inherited(const wchar_t *path, DWORD access, DWORD how) {
    SECURITY_ATTRIBUTES inherit = { sizeof inherit, NULL, TRUE };
    DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    HANDLE h = CreateFileW(path, access, share, &inherit, how, FILE_ATTRIBUTE_NORMAL, NULL);
    return h == INVALID_HANDLE_VALUE ? NULL : h;
}

static void close(HANDLE h) { if (h) CloseHandle(h); }

/* A job takes the app's children along, and ends them all if this tool dies. */
static HANDLE make_job(void) {
    HANDLE job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = { 0 };
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    if (job && !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof limit)) close(job), job = NULL;
    return job;
}

static void kill_all(HANDLE job) {
    TerminateJobObject(job, KILLED);
    /* It returns before they are gone, and their files can't be deleted until then. */
    for (int i = 0; i < 500; i++) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION now;
        if (!QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &now, sizeof now, NULL) || !now.ActiveProcesses) return;
        Sleep(10);
    }
}

static bool start(const BareSpawn *s, HANDLE job, HANDLE in, HANDLE out, wchar_t *desktop, PROCESS_INFORMATION *p) {
    STARTUPINFOEXW si = { 0 };
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.lpDesktop = desktop;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_FORCEOFFFEEDBACK;   /* the second: no busy cursor on the user's desktop */
    si.StartupInfo.hStdInput = in;
    si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = out;
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(NULL, 2, 0, &size);
    si.lpAttributeList = need(malloc(size));
    HANDLE files[] = { in, out };
    bool ok = InitializeProcThreadAttributeList(si.lpAttributeList, 2, 0, &size);
    if (ok) {
        ok = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, files, sizeof files, NULL, NULL) &&
             UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &job, sizeof job, NULL, NULL);
        wchar_t *exe = wide(s->exe), *line = command_line(s), *env = environment(s);
        ok = ok && CreateProcessW(exe, line, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
                                  env, NULL, &si.StartupInfo, p);
        DWORD error = GetLastError();
        free(exe), free(line), free(env);
        DeleteProcThreadAttributeList(si.lpAttributeList);
        SetLastError(error);
    }
    DWORD error = GetLastError();
    free(si.lpAttributeList);
    SetLastError(error);
    return ok;
}

/* Something that has the desktop open for KEEP_S, or the next run would have to make another. A program of Windows' own, as bare.exe
 * couldn't be built again while a copy of it runs. A second one ends at once: the name it waits for is taken. If it can't start, the
 * desktop goes with the last run that uses it, so there is nothing to report. */
static void keep(HDESK desktop) {
    wchar_t folder[MAX_PATH], exe[MAX_PATH + 16], line[80], name[] = DESKTOP;
    DWORD session = 0;
    UINT n = GetSystemDirectoryW(folder, MAX_PATH);
    HANDLE nul = open_inherited(L"NUL", GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING);
    if (!nul || !n || n >= MAX_PATH) { close(nul); return; }
    ProcessIdToSessionId(GetCurrentProcessId(), &session);   /* the name is the whole computer's, a desktop only this user's */
    swprintf(exe, MAX_PATH + 16, L"%ls\\waitfor.exe", folder);
    STARTUPINFOEXW si = { 0 };
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.lpDesktop = name;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_FORCEOFFFEEDBACK;
    si.StartupInfo.hStdInput = si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = nul;
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &size);
    si.lpAttributeList = need(malloc(size));
    HANDLE given[] = { nul, (HANDLE)desktop };   /* not the pipe of whoever reads our output: they would wait for it to close */
    if (InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size)) {
        bool ok = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, given, sizeof given, NULL, NULL);
        /* Out of a job that ends with this run, where that is allowed. In Windows' folder: a current folder can't be deleted. */
        for (DWORD out = CREATE_BREAKAWAY_FROM_JOB; ok; out = 0) {
            PROCESS_INFORMATION p;
            swprintf(line, 80, L"waitfor.exe /t %d BareTestDesktop%lu", KEEP_S, session);   /* the call may write to it */
            if (CreateProcessW(exe, line, NULL, NULL, TRUE, out | DETACHED_PROCESS | EXTENDED_STARTUPINFO_PRESENT, NULL, folder, &si.StartupInfo, &p)) {
                close(p.hThread), close(p.hProcess);
                break;
            }
            if (!out) break;
        }
        DeleteProcThreadAttributeList(si.lpAttributeList);
    }
    free(si.lpAttributeList);
    close(nul);
}

/* The desktop for the app's windows. It is never shown: nobody switches to it. All runs share one, because Windows' compositor (dwm.exe)
 * works for every new desktop, and not all of that load ends with it: after 1,800 runs with one each, moving a window cost it about
 * twice as much for minutes. `name` gets its name. */
static HDESK open_desktop(wchar_t *name, size_t cap) {
    SECURITY_ATTRIBUTES inherit = { sizeof inherit, NULL, TRUE };
    swprintf(name, cap, L"%ls", DESKTOP);
    HDESK desktop = OpenDesktopW(name, 0, FALSE, GENERIC_ALL);
    if (desktop) return desktop;
    if (GetLastError() == ERROR_ACCESS_DENIED) {   /* made by a run with administrator rights: one of our own, this once */
        swprintf(name, cap, L"%ls-%lu", DESKTOP, GetCurrentProcessId());
        return CreateDesktopW(name, NULL, NULL, 0, GENERIC_ALL, NULL);
    }
    desktop = CreateDesktopW(name, NULL, NULL, 0, GENERIC_ALL, &inherit);   /* opens it if another run was faster */
    DWORD error = GetLastError();
    if (desktop) keep(desktop);
    SetLastError(error);
    return desktop;
}

/* Until it ends or may not go on. */
static void watch(const BareSpawn *s, HANDLE process, BareSpawnResult *r) {
    double end = r->started_at + s->timeout;
    bool over = false;
    HANDLE both[] = { process, stop };
    for (;;) {
        double left = end - bare__clock();
        DWORD got = WaitForMultipleObjects(stop ? 2 : 1, both, FALSE, left <= 0 ? 0 : left < 0.05 ? (DWORD)(left * 1000) + 1 : 50);
        if (got == WAIT_OBJECT_0) return;
        if (got == WAIT_OBJECT_0 + 1) { r->interrupted = true; return; }
        if (!over && s->over && s->over(s->user)) over = true, end = bare__clock() + END_S;
        else if (left <= 0) { r->timed_out = true; return; }
    }
}

typedef LONG (NTAPI *Set)(int what, void *in, ULONG size);

static bool cache_right(LUID *id) { return LookupPrivilegeValueW(NULL, L"SeProfileSingleProcessPrivilege", id); }

/* Only looks whether this account has the right. Windows gives it out turned off. */
bool bare_may_empty_cache(void) {
    HANDLE token;
    LUID id;
    DWORD size = 0;
    if (!cache_right(&id) || !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    GetTokenInformation(token, TokenPrivileges, NULL, 0, &size);
    TOKEN_PRIVILEGES *all = need(calloc(1, size + sizeof *all));
    bool has = false;
    if (GetTokenInformation(token, TokenPrivileges, all, size, &size))
        for (DWORD i = 0; i < all->PrivilegeCount; i++)
            has = has || (all->Privileges[i].Luid.LowPart == id.LowPart && all->Privileges[i].Luid.HighPart == id.HighPart);
    free(all);
    CloseHandle(token);
    return has;
}

/* The right is on only for the call: the app that starts next inherits what this process has. */
bool bare_empty_cache(void) {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    Set set = ntdll ? (Set)(void (*)(void))GetProcAddress(ntdll, "NtSetSystemInformation") : NULL;
    HANDLE token;
    TOKEN_PRIVILEGES on = { .PrivilegeCount = 1 }, before = { 0 };
    DWORD size = sizeof before;
    on.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (!set || !cache_right(&on.Privileges[0].Luid)) return false;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) return false;
    /* Without the right the call succeeds too, and only the error says so. */
    bool ok = AdjustTokenPrivileges(token, FALSE, &on, sizeof before, &before, &size) && GetLastError() == ERROR_SUCCESS;
    if (ok) {
        int purge_standby_list = 4;
        ok = set(80 /* SystemMemoryListInformation */, &purge_standby_list, sizeof purge_standby_list) >= 0;
        /* Nothing in `before`: it was on already */
        if (before.PrivilegeCount && (!AdjustTokenPrivileges(token, FALSE, &before, 0, NULL, NULL) || GetLastError() != ERROR_SUCCESS)) ok = false;
    }
    CloseHandle(token);
    return ok;
}

BareSpawnResult bare_spawn(const BareSpawn *s) {
    BareSpawnResult r = { 0 };
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);   /* the app inherits it: no crash dialogs */
    if (stop && WaitForSingleObject(stop, 0) == WAIT_OBJECT_0) { r.interrupted = true; return r; }
    wchar_t name[64], *path = wide(s->output);
    HDESK desktop = open_desktop(name, 64);
    if (!desktop) explain(r.note, sizeof r.note, "no private desktop, a window of the app's own could show: ", GetLastError());
    HANDLE job = make_job(), in = open_inherited(L"NUL", GENERIC_READ, OPEN_EXISTING);
    HANDLE out = open_inherited(path, GENERIC_WRITE, CREATE_ALWAYS);
    PROCESS_INFORMATION p = { 0 };
    r.started_at = bare__clock();
    r.started = job && in && out && start(s, job, in, out, desktop ? name : NULL, &p);
    if (!r.started) explain(r.why, sizeof r.why, "", GetLastError());
    close(in), close(out), close(p.hThread);
    if (r.started) {
        watch(s, p.hProcess, &r);
        double killed_at = bare__clock();
        kill_all(job);
        DWORD code = 0;
        bool gone = WaitForSingleObject(p.hProcess, 5000) == WAIT_OBJECT_0;
        double held = bare__clock() - killed_at;
        GetExitCodeProcess(p.hProcess, &code);
        if (gone && code != KILLED) r.timed_out = false;   /* it ended by itself just before */
        if (r.timed_out && held > HELD_S && !*r.note)
            snprintf(r.note, sizeof r.note, "the app took %.1f s to go after it was killed, so Windows was holding it (a disk or a driver that didn't answer?), and it "
                     "may not be the app's fault. Run it again", held);
        r.perhaps_abort = !r.timed_out && !r.interrupted && code == 3;
        r.crashed = !r.timed_out && !r.interrupted && is_crash(code, r.why, sizeof r.why) && code != 3;
        r.exit_code = (int)code;
    }
    close(p.hProcess), close(job);
    if (desktop) CloseDesktop(desktop);
    free(path);
    return r;
}

/* ---- the same command, once more (bare cc) ------------------------------------ */

/* Where argument number `n` starts in this process' own command line, by the rules of CommandLineToArgvW. Passed on from there, every
 * quote and backslash stays as it was. */
static wchar_t *raw_argument(int n) {
    wchar_t *p = GetCommandLineW();
    bool quoted = false;
    for (; *p && (quoted || (*p != L' ' && *p != L'\t')); p++) if (*p == L'"') quoted = !quoted;   /* the program: no escapes */
    for (;; n--) {
        while (*p == L' ' || *p == L'\t') p++;
        if (n <= 1 || !*p) return p;
        size_t slashes = 0;
        for (quoted = false; *p && (quoted || (*p != L' ' && *p != L'\t')); p++) {
            if (*p == L'"' && slashes % 2 == 0) {
                if (quoted && p[1] == L'"') p++;   /* "" within quotes is a quote */
                else quoted = !quoted;
            }
            slashes = *p == L'\\' ? slashes + 1 : 0;
        }
    }
}

static volatile LONG interrupted;

/* The console tells both programs. This one waits for the other, and both are gone soon. */
static BOOL WINAPI on_interrupt(DWORD kind) {
    InterlockedExchange(&interrupted, 1);
    return kind == CTRL_C_EVENT || kind == CTRL_BREAK_EVENT;
}

int bare_run_rest(int from, char *const *argv, const char *output, bool *stopped) {
    STARTUPINFOW si = { .cb = sizeof si, .dwFlags = STARTF_USESTDHANDLES };
    PROCESS_INFORMATION p = { 0 };
    DWORD code = 127;
    wchar_t *path = output ? wide(output) : NULL, *line = _wcsdup(raw_argument(from));
    HANDLE in = output ? open_inherited(L"NUL", GENERIC_READ, OPEN_EXISTING) : NULL;
    HANDLE out = output ? open_inherited(path, GENERIC_WRITE, CREATE_ALWAYS) : NULL;
    si.hStdInput = output ? in : GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = output ? out : GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = output ? out : GetStdHandle(STD_ERROR_HANDLE);
    HANDLE all[] = { si.hStdInput, si.hStdOutput, si.hStdError };
    for (int i = 0; i < 3; i++) if (all[i]) SetHandleInformation(all[i], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    SetConsoleCtrlHandler(on_interrupt, TRUE);
    if (line && (!output || (in && out)) && CreateProcessW(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &p)) {
        WaitForSingleObject(p.hProcess, INFINITE);
        GetExitCodeProcess(p.hProcess, &code);
    } else if (!output) {
        char why[400];
        explain(why, sizeof why, "", GetLastError());
        fprintf(stderr, "bare: can't start %s: %s\n", argv[from], why);
    }
    SetConsoleCtrlHandler(on_interrupt, FALSE);
    *stopped = interrupted || code == 0xC000013A;   /* STATUS_CONTROL_C_EXIT */
    close(p.hThread), close(p.hProcess), close(in), close(out);
    free(path), free(line);
    return (int)code;
}

/* ---- files ------------------------------------------------------------------ */

char **bare_arguments(int *argc, char **argv) {
    int n = 0;
    wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!w) return argv;
    char **utf8 = need(calloc((size_t)n + 1, sizeof *utf8));
    for (int i = 0; i < n; i++) utf8[i] = narrow(w[i]);
    LocalFree(w);
    *argc = n;
    return utf8;
}

FILE *bare_open(const char *path, const char *mode) {
    wchar_t *p = wide(path), *m = wide(mode);
    FILE *f = _wfopen(p, m);
    free(p), free(m);
    return f;
}

bool bare_is_file(const char *path) {
    wchar_t *p = wide(path);
    DWORD a = GetFileAttributesW(p);
    free(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool bare_current_folder(char *out, int cap) {
    DWORD n = GetCurrentDirectoryW(0, NULL);
    wchar_t *path = n ? malloc(n * sizeof *path) : NULL;
    DWORD got = path ? GetCurrentDirectoryW(n, path) : 0;
    bool ok = got && got < n && WideCharToMultiByte(CP_UTF8, 0, path, -1, out, cap, NULL, NULL) > 0;
    free(path);
    return ok;
}

bool bare_make_folder(char *out, int cap) {
    wchar_t temp[MAX_PATH + 2], full[MAX_PATH + 2], path[MAX_PATH + 64];
    DWORD n = GetTempPathW(MAX_PATH + 2, temp), m = n ? GetFullPathNameW(temp, MAX_PATH + 2, full, NULL) : 0;
    if (!m || m > MAX_PATH + 1) return false;
    for (int i = 0; i < 1000; i++) {   /* one can be left from a tool that was killed */
        swprintf(path, sizeof path / sizeof path[0], L"%lsbare-test-%lu-%d", full, GetCurrentProcessId(), i);
        if (CreateDirectoryW(path, NULL)) return WideCharToMultiByte(CP_UTF8, 0, path, -1, out, cap, NULL, NULL) > 0;
        if (GetLastError() != ERROR_ALREADY_EXISTS) return false;
    }
    return false;
}

bool bare_new_folder(const char *path) {
    wchar_t *p = wide(path);
    bool made = CreateDirectoryW(p, NULL);
    free(p);
    return made;
}

#define LONGEST 32768   /* what Windows takes with \\?\ before it. An app can make a path that is longer than MAX_PATH */

/* What `path` names; `path` has room for LONGEST and is the same afterwards. The calls that take attributes or a name act on a link
 * itself, and only a real folder is looked into. */
static bool delete_all(wchar_t *path, DWORD attributes) {
    if (attributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) return DeleteFileW(path);
    bool gone = true;
    size_t n = wcslen(path);
    if (!(attributes & FILE_ATTRIBUTE_REPARSE_POINT) && n + 2 < LONGEST) {
        WIN32_FIND_DATAW f;
        wcscpy(path + n, L"\\*");
        HANDLE all = FindFirstFileW(path, &f);
        for (BOOL more = all != INVALID_HANDLE_VALUE; more; more = FindNextFileW(all, &f)) {
            if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
            if (n + 1 + wcslen(f.cFileName) >= LONGEST) { gone = false; continue; }
            wcscpy(path + n + 1, f.cFileName);
            if (!delete_all(path, f.dwFileAttributes)) gone = false;
        }
        if (all != INVALID_HANDLE_VALUE) FindClose(all);
        path[n] = 0;
    }
    return RemoveDirectoryW(path) && gone;
}

bool bare_delete_folder(const char *path) {
    wchar_t *p = wide(path), *full = need(calloc(LONGEST, sizeof *full));
    bool network = p[0] == L'\\' && p[1] == L'\\', gone = false;
    if (wcslen(p) + 10 < LONGEST) swprintf(full, LONGEST, L"%ls%ls", network ? L"\\\\?\\UNC\\" : L"\\\\?\\", network ? p + 2 : p);
    for (int i = 0; i < 40 && !gone; i++) {
        if (i) Sleep(50);
        DWORD a = GetFileAttributesW(full);
        gone = a == INVALID_FILE_ATTRIBUTES ? GetLastError() == ERROR_FILE_NOT_FOUND : delete_all(full, a);
    }
    free(p), free(full);
    return gone;
}
