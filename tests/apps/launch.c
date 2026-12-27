/* Not an app: starts the bare tool in a way that a script can't, and returns its exit code.
 *   launch ignore COMMAND...      with SIGCHLD ignored, as some parents leave it (not on Windows)
 *   launch interrupt COMMAND...   and interrupts it: Ctrl+Break, SIGQUIT elsewhere
 *   launch close COMMAND...       and closes its console (only on Windows)
 * The last two wait until the file that the last argument names is there: the app runs then. */
#ifdef _WIN32
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#undef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000006   /* CreatePseudoConsole */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

static void append(char *line, size_t cap, const char *arg) {   /* no argument here has a quote */
    size_t n = strlen(line);
    snprintf(line + n, cap - n, "\"%s\" ", arg);
}

static int fail(const char *what) {
    fprintf(stderr, "launch: %s: error %lu\n", what, GetLastError());
    return 100;
}

static int finish(HANDLE process) {
    DWORD code = 100;
    WaitForSingleObject(process, INFINITE);
    GetExitCodeProcess(process, &code);
    return code == (DWORD)STATUS_CONTROL_C_EXIT ? 2 : (int)code;   /* closed: Windows can be faster than the end of main */
}

int main(int argc, char **argv) {
    static char line[8192];
    if (argc < 3) return 100;
    STARTUPINFOEXA si = { 0 };
    PROCESS_INFORMATION p;
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.StartupInfo.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.StartupInfo.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    const char *how = argv[1], *file = argv[argc - 1];
    DWORD flags = EXTENDED_STARTUPINFO_PRESENT;
    HPCON console = NULL;
    HANDLE in[2] = { 0 }, out[2] = { 0 };
    static char room[1024];
    if (!strcmp(how, "interrupt")) {   /* itself again with a console of its own, without a window: ctest may have none */
        append(line, sizeof line, argv[0]);
        append(line, sizeof line, "inner");
        flags |= CREATE_NO_WINDOW;
    } else if (!strcmp(how, "inner")) {
        flags |= CREATE_NEW_PROCESS_GROUP;
    } else {   /* a console that is only pipes. Closing it is what closing the terminal is */
        SIZE_T size = sizeof room;
        si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)room;
        if (!CreatePipe(&in[0], &in[1], NULL, 0) || !CreatePipe(&out[0], &out[1], NULL, 1 << 16) ||
            FAILED(CreatePseudoConsole((COORD){ 80, 25 }, in[0], out[1], 0, &console)) ||
            !InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size) ||
            !UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, console, sizeof console, NULL, NULL))
            return fail("the console");
    }
    for (int i = 2; i < argc; i++) append(line, sizeof line, argv[i]);
    if (!CreateProcessA(NULL, line, NULL, NULL, TRUE, flags, NULL, NULL, &si.StartupInfo, &p)) return fail(line);
    if (strcmp(how, "interrupt")) {
        while (GetFileAttributesA(file) == INVALID_FILE_ATTRIBUTES && WaitForSingleObject(p.hProcess, 20) == WAIT_TIMEOUT) {}
        if (!console && !GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, p.dwProcessId)) return fail("Ctrl+Break");
        if (console) CloseHandle(out[0]), ClosePseudoConsole(console);
    }
    return finish(p.hProcess);
}
#else
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 3) return 100;
    if (!strcmp(argv[1], "ignore")) {
        signal(SIGCHLD, SIG_IGN);
        execv(argv[2], argv + 2);
        return 100;
    }
    pid_t pid = fork();
    if (pid == 0) {
        execv(argv[2], argv + 2);
        _exit(100);
    }
    int status = 0;
    while (access(argv[argc - 1], F_OK) && waitpid(pid, &status, WNOHANG) == 0) nanosleep(&(struct timespec){ 0, 20000000 }, NULL);
    if (pid > 0 && !access(argv[argc - 1], F_OK)) kill(pid, SIGQUIT), waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 101;
}
#endif
