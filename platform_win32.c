#if defined(_WIN32)

#include "platform.h"

#include <string.h>
#include <time.h>

int fc_ensure_dir(const char *path) {
    if (CreateDirectoryA(path, NULL)) return 0;
    return (GetLastError() == ERROR_ALREADY_EXISTS) ? 0 : -1;
}

static int set_file_size(HANDLE h, uint64_t size) {
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)size;
    if (!SetFilePointerEx(h, li, NULL, FILE_BEGIN)) return -1;
    if (!SetEndOfFile(h)) return -1;
    return 0;
}

static int map_view(fc_mmap_t *m, uint64_t size) {
    HANDLE mapping = CreateFileMappingA(m->file, NULL, PAGE_READWRITE,
                                         (DWORD)(size >> 32), (DWORD)(size & 0xFFFFFFFFu), NULL);
    if (!mapping) return -1;

    void *base = MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, (SIZE_T)size);
    if (!base) { CloseHandle(mapping); return -1; }

    m->mapping = mapping;
    m->base = base;
    m->size = size;
    return 0;
}

int fc_open(const char *path, fc_mmap_t *out, uint64_t initial_size) {
    memset(out, 0, sizeof(*out));

    HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return -1;

    LARGE_INTEGER cur;
    if (!GetFileSizeEx(h, &cur)) { CloseHandle(h); return -1; }

    uint64_t size = (uint64_t)cur.QuadPart;
    if (size == 0) {
        size = initial_size;
        if (set_file_size(h, size) != 0) { CloseHandle(h); return -1; }
    }

    out->file = h;
    if (map_view(out, size) != 0) { CloseHandle(h); return -1; }
    return 0;
}

int fc_grow(fc_mmap_t *m, uint64_t new_size) {
    if (new_size <= m->size) return 0;

    if (m->base) UnmapViewOfFile(m->base);
    if (m->mapping) CloseHandle(m->mapping);
    m->base = NULL;
    m->mapping = NULL;

    if (set_file_size(m->file, new_size) != 0) return -1;
    return map_view(m, new_size);
}

int fc_flush(fc_mmap_t *m) {
    return FlushViewOfFile(m->base, m->size) ? 0 : -1;
}

void fc_close(fc_mmap_t *m) {
    if (m->base) UnmapViewOfFile(m->base);
    if (m->mapping) CloseHandle(m->mapping);
    if (m->file && m->file != INVALID_HANDLE_VALUE) CloseHandle(m->file);
    memset(m, 0, sizeof(*m));
}

int32_t fc_unix_day(void) {
    return (int32_t)(time(NULL) / 86400);
}

double fc_wall_seconds(void) {
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (double)count.QuadPart / (double)freq.QuadPart;
}

#endif /* _WIN32 */
