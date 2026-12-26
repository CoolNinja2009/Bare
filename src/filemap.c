/* filemap.c: see filemap.h. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#  define _POSIX_C_SOURCE 200809L
#endif
#include "filemap.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

const void *bare__file_map(const char *path, size_t *size) {
    wchar_t wide[1024];
    LARGE_INTEGER n;
    const void *view = NULL;
    *size = 0;
    if (!path || !MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024)) return NULL;
    HANDLE f = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    if (GetFileSizeEx(f, &n) && n.QuadPart > 0 && n.QuadPart < 1 << 30) {
        HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL);
        if (m) {
            view = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);   /* the view keeps the file open by itself */
            CloseHandle(m);
        }
    }
    CloseHandle(f);
    if (view) *size = (size_t)n.QuadPart;
    return view;
}

void bare__file_unmap(const void *data, size_t size) {
    (void)size;
    if (data) UnmapViewOfFile(data);
}

#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

const void *bare__file_map(const char *path, size_t *size) {
    struct stat st;
    void *view = MAP_FAILED;
    *size = 0;
    int f = path ? open(path, O_RDONLY) : -1;
    if (f < 0) return NULL;
    if (fstat(f, &st) == 0 && st.st_size > 0 && st.st_size < 1 << 30)
        view = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, f, 0);
    close(f);
    if (view == MAP_FAILED) return NULL;
    *size = (size_t)st.st_size;
    return view;
}

void bare__file_unmap(const void *data, size_t size) {
    if (data) munmap((void *)data, size);
}
#endif
