/* faults.c: see faults.h. The app asks this about itself: Windows forgets it when a process ends, and what comes after the first frame
 * doesn't matter. */
#include "faults.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>

/* The start of ntdll's SYSTEM_PROCESS_INFORMATION. The SDK's headers have it without these names. */
typedef struct Process {
    ULONG next;                    /* bytes to the next one, 0: the last */
    ULONG threads;
    LARGE_INTEGER private_bytes;
    ULONG hard_faults;
    ULONG most_threads;
    ULONGLONG cycles;
    LARGE_INTEGER times[3];
    struct { USHORT length, room; wchar_t *text; } name;
    LONG priority;
    HANDLE id;
} Process;

typedef LONG (NTAPI *Query)(int what, void *out, ULONG size, ULONG *needed);

long bare__hard_faults(void) {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    Query query = ntdll ? (Query)(void (*)(void))GetProcAddress(ntdll, "NtQuerySystemInformation") : NULL;
    ULONG size = 1 << 20, needed = 0;
    char *all = NULL;
    LONG status = -1;
    for (int i = 0; query && i < 8; i++) {   /* processes can start in between */
        if (!(all = malloc(size))) return -1;
        status = query(5 /* SystemProcessInformation */, all, size, &needed);
        if (status != (LONG)0xC0000004) break;   /* too small */
        free(all), all = NULL;
        size = (needed > size ? needed : size) + (1 << 16);
    }
    long faults = -1;
    for (const char *at = status >= 0 ? all : NULL; at;) {
        const Process *p = (const void *)at;
        if ((DWORD)(ULONG_PTR)p->id == GetCurrentProcessId()) { faults = (long)p->hard_faults; break; }
        at = p->next ? at + p->next : NULL;
    }
    free(all);
    return faults;
}

#else
#include <sys/resource.h>

long bare__hard_faults(void) {
    struct rusage used;
    return getrusage(RUSAGE_SELF, &used) ? -1 : used.ru_majflt;
}
#endif
