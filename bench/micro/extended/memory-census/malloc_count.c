/* AI-authored allocator-request counter for timing-free memory census runs.
 *
 * Counts calls to malloc, calloc, realloc, free (non-NULL), posix_memalign
 * and aligned_alloc in the whole process, plus requested bytes, and writes
 * one line to the file named by MALLOC_COUNT_OUT (or stderr) at exit:
 *
 *   malloc_count malloc=N calloc=N realloc=N free=N memalign=N bytes=N
 *
 * macOS: build a dylib and load it with DYLD_INSERT_LIBRARIES (interposing).
 *   cc -O2 -dynamiclib malloc_count.c -o malloc_count.dylib
 * Linux/glibc: build a shared object and load it with LD_PRELOAD.
 *   cc -O2 -shared -fPIC malloc_count.c -o malloc_count.so
 *
 * Counts are requests, not resident bytes; mmap-backed arenas are not seen.
 * Not used by any build or test target. */
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

static _Atomic unsigned long long n_malloc, n_calloc, n_realloc, n_free, n_memalign, n_bytes;

#define BUMP(c) atomic_fetch_add_explicit(&(c), 1, memory_order_relaxed)
#define ADD(c, v) atomic_fetch_add_explicit(&(c), (unsigned long long) (v), memory_order_relaxed)

#if defined(__APPLE__)
#define REAL(f) f
#define WRAP(f) mc_##f
#else
extern void *__libc_malloc(size_t);
extern void *__libc_calloc(size_t, size_t);
extern void *__libc_realloc(void *, size_t);
extern void __libc_free(void *);
extern void *__libc_memalign(size_t, size_t);
#define WRAP(f) f
#endif

void *WRAP(malloc)(size_t n) {
    BUMP(n_malloc); ADD(n_bytes, n);
#if defined(__APPLE__)
    return malloc(n);
#else
    return __libc_malloc(n);
#endif
}

void *WRAP(calloc)(size_t a, size_t b) {
    BUMP(n_calloc); ADD(n_bytes, a * b);
#if defined(__APPLE__)
    return calloc(a, b);
#else
    return __libc_calloc(a, b);
#endif
}

void *WRAP(realloc)(void *p, size_t n) {
    BUMP(n_realloc); ADD(n_bytes, n);
#if defined(__APPLE__)
    return realloc(p, n);
#else
    return __libc_realloc(p, n);
#endif
}

void WRAP(free)(void *p) {
    if (p) BUMP(n_free);
#if defined(__APPLE__)
    free(p);
#else
    __libc_free(p);
#endif
}

int WRAP(posix_memalign)(void **out, size_t align, size_t n) {
    BUMP(n_memalign); ADD(n_bytes, n);
#if defined(__APPLE__)
    return posix_memalign(out, align, n);
#else
    void *p = __libc_memalign(align, n);
    if (!p) return ENOMEM;
    *out = p;
    return 0;
#endif
}

void *WRAP(aligned_alloc)(size_t align, size_t n) {
    BUMP(n_memalign); ADD(n_bytes, n);
#if defined(__APPLE__)
    return aligned_alloc(align, n);
#else
    return __libc_memalign(align, n);
#endif
}

__attribute__((destructor)) static void mc_report(void) {
    char line[256];
    int len = snprintf(line, sizeof line,
        "malloc_count malloc=%llu calloc=%llu realloc=%llu free=%llu memalign=%llu bytes=%llu\n",
        (unsigned long long) n_malloc, (unsigned long long) n_calloc,
        (unsigned long long) n_realloc, (unsigned long long) n_free,
        (unsigned long long) n_memalign, (unsigned long long) n_bytes);
    const char *path = getenv("MALLOC_COUNT_OUT");
    int fd = path ? open(path, O_WRONLY | O_CREAT | O_APPEND, 0644) : 2;
    if (fd < 0) return;
    if (len > 0) (void) !write(fd, line, (size_t) len);
    if (path) close(fd);
}

#if defined(__APPLE__)
#define INTERPOSE(rep, orig) \
    __attribute__((used)) static struct { const void *r; const void *o; } \
    interpose_##orig __attribute__((section("__DATA,__interpose"))) = \
    { (const void *) (unsigned long) &rep, (const void *) (unsigned long) &orig }
INTERPOSE(mc_malloc, malloc);
INTERPOSE(mc_calloc, calloc);
INTERPOSE(mc_realloc, realloc);
INTERPOSE(mc_free, free);
INTERPOSE(mc_posix_memalign, posix_memalign);
INTERPOSE(mc_aligned_alloc, aligned_alloc);
#endif
