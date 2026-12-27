/* Opens windows behind Bare's back: one of its own and a message box, which blocks. Windows only.
 * On a desktop that isn't one of the tool's private ones it opens nothing and ends with 77: a broken tool, or someone who starts it by
 * hand, must never put these windows on the screen. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "bare.h"
#include <stdio.h>
#include <string.h>

#define REFUSED 77

static bool name_of(HDESK desktop, char *out, DWORD cap) {
    DWORD n;
    return desktop && GetUserObjectInformationA(desktop, UOI_NAME, out, cap, &n);
}

static bool is_private(void) {
    char mine[128], shown[128];
    HDESK input = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);   /* the one on the screen; NULL while it is locked */
    bool known = name_of(input, shown, sizeof shown);
    if (input) CloseDesktop(input);
    if (!name_of(GetThreadDesktop(GetCurrentThreadId()), mine, sizeof mine)) return false;
    return !strncmp(mine, "bare-test-", 10) && !(known && !strcmp(mine, shown));
}

int main(void) {
    if (!is_private()) {
        printf("rude: this is the user's desktop, so nothing was opened\n");
        return REFUSED;
    }
    if (!bare_window(200, 100, "Rude")) return 1;
    while (bare_frame()) {
        WNDCLASSA c = { .lpfnWndProc = DefWindowProcA, .hInstance = GetModuleHandleA(NULL), .lpszClassName = "rude" };
        RegisterClassA(&c);
        CreateWindowA("rude", "A window of its own", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 300, 200, NULL, NULL, c.hInstance, NULL);
        MessageBoxA(NULL, "Nobody can see this", "Rude", MB_OK | MB_SETFOREGROUND | MB_TOPMOST);
    }
    bare_quit();
}
