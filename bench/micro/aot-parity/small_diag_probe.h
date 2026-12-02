/* AI-authored counters for the unscored small matrix diagnostic only.
 * The normal library compiles out every probe. */
#ifdef SMALL_MATRIX_PROBE
#include <string.h>
#ifdef SMALL_MATRIX_CLOCK
#include <time.h>
static uint64_t matrix_time_ns(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) bender_panic("small-matrix: clock_gettime failed");
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}
#define MATRIX_BEGIN() uint64_t matrix_start = matrix_time_ns()
#define MATRIX_END_TIME() (matrix_metrics[8] += matrix_time_ns() - matrix_start)
#else
#define MATRIX_BEGIN() ((void)0)
#define MATRIX_END_TIME() ((void)0)
#endif

/* Calls, pairs, charged pairs, room checks, failed checks, reservations,
 * max products per C call, max products between checks, inclusive C ns. */
static BENDER_THREAD_LOCAL uint64_t matrix_metrics[9];

static inline int matrix_checked(int ok) {
    matrix_metrics[3]++;
    if (!ok) matrix_metrics[4]++;
    return ok;
}
#define MATRIX_ROOM(ok) matrix_checked(ok)
#define MATRIX_RESERVE(n, charged) do { \
    matrix_metrics[2] += (charged); \
    matrix_metrics[5]++; \
    if (matrix_metrics[7] < (unsigned)(n)) matrix_metrics[7] = (n); \
} while (0)
#define MATRIX_END(n) do { \
    matrix_metrics[0]++; \
    matrix_metrics[1] += (n); \
    if (matrix_metrics[6] < (unsigned)(n)) matrix_metrics[6] = (n); \
    MATRIX_END_TIME(); \
} while (0)

static Bender matrix_diagnostics(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    if (bender_truthy(argv[0])) memset(matrix_metrics, 0, sizeof(matrix_metrics));
    Bender *t = bender_tuple_begin(9);
    for (int i = 0; i < 9; ++i) t[i] = bender_wrap_number((double)matrix_metrics[i]);
    return bender_wrap_tuple(bender_tuple_end(t));
}
#else
#define MATRIX_ROOM(ok) (ok)
#define MATRIX_RESERVE(n, charged) ((void)0)
#define MATRIX_BEGIN() ((void)0)
#define MATRIX_END(n) ((void)0)
#endif
