#ifndef FC_PLATFORM_H
#define FC_PLATFORM_H

#include <stdint.h>

#if defined(_WIN32)
  #include <windows.h>
  typedef HANDLE fc_file_t;
#else
  typedef int fc_file_t;
#endif

typedef struct {
    fc_file_t file;
#if defined(_WIN32)
    HANDLE    mapping;
#endif
    void     *base;
    uint64_t  size;
} fc_mmap_t;

/* Creates path as a directory if it doesn't already exist. Returns 0 if
 * the directory exists on return (whether just-created or pre-existing),
 * -1 on failure. Only creates the final path component -- like mkdir,
 * not mkdir -p; the parent must already exist. */
int  fc_ensure_dir(const char *path);

/* Opens path for read/write, creating it if absent. If created, the file
 * is extended to initial_size bytes and zero-filled. If it already
 * exists, it is mapped at its current on-disk size (initial_size is
 * ignored). Returns 0 on success. */
int  fc_open(const char *path, fc_mmap_t *out, uint64_t initial_size);

/* Extends the file to new_size and remaps it. new_size must be >=
 * current size. On success *m's base/size are updated; any pointer
 * previously derived from the old base is invalid -- callers must use
 * offsets/indices across a grow, never cache raw addresses. */
int  fc_grow(fc_mmap_t *m, uint64_t new_size);

int  fc_flush(fc_mmap_t *m);
void fc_close(fc_mmap_t *m);

/* Whole days since the Unix epoch (UTC), for compact due-date storage. */
int32_t fc_unix_day(void);

/* Monotonic wall clock in seconds, for benchmarking. */
double fc_wall_seconds(void);

#endif /* FC_PLATFORM_H */
