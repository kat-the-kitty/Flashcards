#if !defined(_WIN32)

#define _GNU_SOURCE /* mremap/MREMAP_MAYMOVE on Linux glibc */
#include "platform.h"

#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <string.h>
#include <errno.h>

static int grow_file(int fd, uint64_t size) {
    if (ftruncate(fd, (off_t)size) != 0) return -1;
    return 0;
}

int fc_ensure_dir(const char *path) {
    if (mkdir(path, 0755) == 0) return 0;
    return (errno == EEXIST) ? 0 : -1;
}

int fc_open(const char *path, fc_mmap_t *out, uint64_t initial_size) {
    memset(out, 0, sizeof(*out));

    int fd = open(path, O_RDWR | O_CREAT, 0644);
    if (fd < 0) return -1;

    struct stat st;
    if (fstat(fd, &st) != 0) { close(fd); return -1; }

    uint64_t size = (uint64_t)st.st_size;
    if (size == 0) {
        size = initial_size;
        if (grow_file(fd, size) != 0) { close(fd); return -1; }
    }

    void *base = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (base == MAP_FAILED) { close(fd); return -1; }

    out->file = fd;
    out->base = base;
    out->size = size;
    return 0;
}

int fc_grow(fc_mmap_t *m, uint64_t new_size) {
    if (new_size <= m->size) return 0;
    if (grow_file(m->file, new_size) != 0) return -1;

    /* mremap is Linux-specific but this whole file only builds for
     * non-Windows targets, and munmap+mmap is the portable-POSIX
     * fallback if porting to a BSD/macOS build later. */
#if defined(__linux__)
    void *base = mremap(m->base, m->size, new_size, MREMAP_MAYMOVE);
    if (base == MAP_FAILED) return -1;
#else
    if (munmap(m->base, m->size) != 0) return -1;
    void *base = mmap(NULL, new_size, PROT_READ | PROT_WRITE, MAP_SHARED, m->file, 0);
    if (base == MAP_FAILED) return -1;
#endif

    m->base = base;
    m->size = new_size;
    return 0;
}

int fc_flush(fc_mmap_t *m) {
    return msync(m->base, m->size, MS_ASYNC);
}

void fc_close(fc_mmap_t *m) {
    if (m->base) munmap(m->base, m->size);
    if (m->file >= 0) close(m->file);
    memset(m, 0, sizeof(*m));
}

int32_t fc_unix_day(void) {
    return (int32_t)(time(NULL) / 86400);
}

double fc_wall_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

#endif /* !_WIN32 */
