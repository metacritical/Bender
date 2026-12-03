/* AI-authored opt-in telemetry. All of it compiles out of measured modules
 * except in separately clocked probes. Existing diagnostics stay compatible. */
#ifdef SMALL_MATRIX_CROSSINGS_PROBE
#ifndef SMALL_MATRIX_PROBE
#error "crossing diagnostics require the standard matrix counters"
#endif
/* Async checks, async denials, max products between interrupt checks,
 * transactions, sampled transactions, timer windows, window ns, timer floor ns. */
static BENDER_THREAD_LOCAL uint64_t crossing_metrics[8];

static inline int crossing_async(int ok) {
    crossing_metrics[0]++;
    if (!ok) crossing_metrics[1]++;
    return ok;
}
#define CROSS_ASYNC(ok) crossing_async(ok)
#define CROSS_CELL(n) do { \
    if (crossing_metrics[2] < (unsigned)(n)) crossing_metrics[2] = (n); \
} while (0)

#ifdef SMALL_MATRIX_CLOCK
/* Select ~1/64 of reservation transactions (including failures). This
 * counts the preflight and deferred settlement as separate windows. */
#define CROSS_BEGIN() \
    int cross_sample = ((uint32_t)(++crossing_metrics[3] * UINT32_C(0x9e3779b9)) >> 26) == 0; \
    uint64_t cross_start = cross_sample ? matrix_time_ns() : 0; \
    crossing_metrics[4] += cross_sample
#define CROSS_RESUME() do { if (cross_sample) cross_start = matrix_time_ns(); } while (0)
#define CROSS_PAUSE() do { if (cross_sample) { \
    crossing_metrics[6] += matrix_time_ns() - cross_start; \
    crossing_metrics[5]++; \
} } while (0)
#else
#define CROSS_BEGIN() (++crossing_metrics[3])
#define CROSS_PAUSE() ((void)0)
#define CROSS_RESUME() ((void)0)
#endif

static Bender matrix_crossings(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    if (bender_truthy(argv[0])) memset(crossing_metrics, 0, sizeof(crossing_metrics));
#ifdef SMALL_MATRIX_CLOCK
    else {
        uint64_t sum = 0;
        for (int i = 0; i < 8192; ++i) {
            uint64_t start = matrix_time_ns();
            sum += matrix_time_ns() - start;
        }
        crossing_metrics[7] = sum;
    }
#endif
    Bender *t = bender_tuple_begin(8);
    for (int i = 0; i < 8; ++i) t[i] = bender_wrap_number((double)crossing_metrics[i]);
    return bender_wrap_tuple(bender_tuple_end(t));
}
#else
#define CROSS_ASYNC(ok) (ok)
#define CROSS_CELL(n) ((void)0)
#define CROSS_BEGIN() ((void)0)
#define CROSS_PAUSE() ((void)0)
#define CROSS_RESUME() ((void)0)
#endif
