/* AI-authored C1a observational pressure oracle. No trigger changes. */
#ifndef BENDER_AMALG
#include "gc_internal.h"
#endif
#if BENDER_GC_PRESSURE_ORACLE || BENDER_NURSERY_COUNT
#include <stdarg.h>
#if defined(BENDER_WINDOWS)
#include <windows.h>
#include <io.h>
static SRWLOCK diag_lock = SRWLOCK_INIT;
#define DIAG_LOCK() AcquireSRWLockExclusive(&diag_lock)
#define DIAG_UNLOCK() ReleaseSRWLockExclusive(&diag_lock)
#define DIAG_WRITE _write
#define DIAG_FILENO _fileno
#else
#include <pthread.h>
#include <unistd.h>
static pthread_mutex_t diag_lock = PTHREAD_MUTEX_INITIALIZER;
#define DIAG_LOCK() pthread_mutex_lock(&diag_lock)
#define DIAG_UNLOCK() pthread_mutex_unlock(&diag_lock)
#define DIAG_WRITE write
#define DIAG_FILENO fileno
#endif
/* Format before locking; one append write per complete diagnostic line. */
void bender_gc_diag_printf(const char *format, ...) {
    va_list ap, copy;
    va_start(ap, format);
    va_copy(copy, ap);
    int n = vsnprintf(NULL, 0, format, copy);
    va_end(copy);
    if (n < 0) { va_end(ap); return; }
    char local[1024];
    char *line = (size_t)n < sizeof(local) ? local : malloc((size_t)n + 1);
    if (!line) { va_end(ap); return; }
    vsnprintf(line, (size_t)n + 1, format, ap);
    va_end(ap);
    DIAG_LOCK();
    static int initialized;
    static FILE *out;
    if (!initialized) {
        const char *path = getenv("BENDER_GC_DIAG_LOG");
        out = stderr;
        if (path) {
            FILE *file = fopen(path, "a");
            if (file) out = file;
            else fprintf(stderr, "gc diagnostics: cannot open log; using stderr\n");
        }
        initialized = 1;
    }
    (void)DIAG_WRITE(DIAG_FILENO(out), line, (size_t)n);
    DIAG_UNLOCK();
    if (line != local) free(line);
}
#endif
#if BENDER_GC_PRESSURE_ORACLE
static int pressure_on(void) {
    const char *v = getenv("BENDER_GC_PRESSURE_ORACLE");
    return v && !strcmp(v, "1");
}
void bender_pressure_reset(void) {
    bender_vm.pressure_bytes = 0;
    bender_vm.pressure_modulo = 0;
    bender_vm.pressure_saturated = 0;
    memset(bender_vm.pressure_category, 0, sizeof(bender_vm.pressure_category));
    memset(bender_vm.pressure_category_modulo, 0, sizeof(bender_vm.pressure_category_modulo));
    bender_vm.pressure_category_saturated = 0;
    bender_vm.pressure_epoch_seen = 0;
}
void bender_pressure_charge(size_t bytes, unsigned category) {
    bender_assert(category < 7, "pressure category");
    bender_vm.pressure_modulo += bytes;
    bender_vm.pressure_category_modulo[category] += bytes;
    if (UINT64_MAX - bender_vm.pressure_bytes < bytes) {
        bender_vm.pressure_bytes = UINT64_MAX;
        bender_vm.pressure_saturated = 1;
    } else bender_vm.pressure_bytes += bytes;
    uint64_t *v = bender_vm.pressure_category + category;
    if (UINT64_MAX - *v < bytes) {
        *v = UINT64_MAX;
        bender_vm.pressure_category_saturated |= 1u << category;
    } else *v += bytes;
}
/* Per-legacy-epoch diagnostic: -1 means indeterminate (overflow). */
static int pressure_due(uint64_t object, uint64_t promoted, uint64_t interval,
                        uint64_t live, uint64_t *threshold) {
    if (live > (UINT64_MAX - interval) / 1024) {
        *threshold = UINT64_MAX;
        return -1;
    }
    *threshold = interval + live * 1024;
    if (UINT64_MAX - object < promoted) return -1;
    return object + promoted >= *threshold;
}
void bender_pressure_check(const char *kind) {
    if (!pressure_on()) return;
    size_t sum = 0;
    for (unsigned i = 0; i < 7; i++) sum += bender_vm.pressure_category_modulo[i];
    bender_assert(sum == bender_vm.pressure_modulo, "pressure category sum");
    bender_assert(sum == bender_vm.next_collection, "pressure oracle modulo mismatch");
    if (!bender_vm.pressure_saturated)
        bender_assert((size_t)bender_vm.pressure_bytes == sum, "pressure oracle total mismatch");
    uint64_t threshold;
    int due = pressure_due(bender_vm.pressure_category[0], bender_vm.pressure_category[6],
                           bender_vm.gc_interval, bender_vm.gc_major_live_blocks, &threshold);
    if (bender_vm.pressure_category_saturated & ((1u << 0) | (1u << 6))) due = -1;
    bender_gc_diag_printf("[pressure-oracle] kind=%s legacy_sum=%llu modulo=%zu legacy=%zu saturated=%u object=%llu array=%llu fiber=%llu wrap=%llu explicit=%llu external=%llu promoted=%llu threshold=%llu epoch_due=%s\n",
            kind, (unsigned long long)bender_vm.pressure_bytes, sum, bender_vm.next_collection,
            bender_vm.pressure_saturated,
            (unsigned long long)bender_vm.pressure_category[0],
            (unsigned long long)bender_vm.pressure_category[1],
            (unsigned long long)bender_vm.pressure_category[2],
            (unsigned long long)bender_vm.pressure_category[3],
            (unsigned long long)bender_vm.pressure_category[4],
            (unsigned long long)bender_vm.pressure_category[5],
            (unsigned long long)bender_vm.pressure_category[6],
            (unsigned long long)threshold, due < 0 ? "indeterminate" : due ? "due" : "not-due");
}
void bender_pressure_safe(const char *site) {
    if (!pressure_on()) return;
    uint64_t threshold;
    int due = pressure_due(bender_vm.pressure_category[0], bender_vm.pressure_category[6],
                           bender_vm.gc_interval, bender_vm.gc_major_live_blocks, &threshold);
    if (bender_vm.pressure_category_saturated & ((1u << 0) | (1u << 6))) due = -1;
    if (due != 0 && !bender_vm.pressure_epoch_seen) {
        bender_vm.pressure_epoch_seen = 1;
        bender_gc_diag_printf("[pressure-epoch] site=%s spawned=%.0f object=%llu promoted=%llu threshold=%llu state=%s\n",
                site, bender_lane_probe_self()->procs_spawned,
                (unsigned long long)bender_vm.pressure_category[0],
                (unsigned long long)bender_vm.pressure_category[6], (unsigned long long)threshold,
                due < 0 ? "indeterminate" : "due");
    }
}
#endif
