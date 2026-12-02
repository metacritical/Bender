/* AI-authored single-lane diagnostic, included only by a scratch amalgamation.
 * Clock just one pair of boundaries per sampled turn. In particular, no
 * clock calls are made inside the two stack switches being measured. */
#include <mach/mach_time.h>

enum handoff_mark {
    RETURNED, REQUEUED, LOOP_ENTER, RESUME, SWAP_IN, ON_FIBER, VM_ENTER,
    VM_RETURN, SWAP_OUT, ON_CALLER, NEXT_RETURN
};
static const enum handoff_mark starts[] = {
    RETURNED, REQUEUED, LOOP_ENTER, RESUME, SWAP_IN, ON_FIBER, VM_RETURN, SWAP_OUT, ON_CALLER
};
static const enum handoff_mark ends[] = {
    REQUEUED, LOOP_ENTER, RESUME, SWAP_IN, ON_FIBER, VM_ENTER, SWAP_OUT, ON_CALLER, NEXT_RETURN
};
enum { HANDOFF_COUNT = sizeof(starts) / sizeof(starts[0]) };
static BenderFiber *observed_fiber;
static uint64_t interrupts, attempted, counts[HANDOFF_COUNT], ticks[HANDOFF_COUNT];
static uint64_t start_tick, stop_tick;
static unsigned selected, seen;
static int enabled, sampling;

__attribute__((constructor)) static void setup_handoff_probe(void) {
    enabled = getenv("PI_MEASURE_TURNS") != NULL;
}

static inline void handoff_mark(enum handoff_mark m) {
    if (!sampling) return;
    if (m == starts[selected]) {
        start_tick = mach_absolute_time();
        seen = seen == 0 ? 1 : 3;
    } else if (m == ends[selected]) {
        stop_tick = mach_absolute_time();
        seen = seen == 1 ? 2 : 3;
    }
}

static inline void before_resume(BenderFiber *fiber) {
    if (sampling && fiber != observed_fiber) sampling = 0;
    handoff_mark(RESUME);
}

static inline void after_resume(BenderFiber *fiber, BenderSignal sig) {
    handoff_mark(NEXT_RETURN);
    if (sampling && sig == BENDER_SIGNAL_INTERRUPT && seen == 2) {
        ticks[selected] += stop_tick - start_tick;
        ++counts[selected];
    }
    sampling = 0;
    if (enabled && sig == BENDER_SIGNAL_INTERRUPT && ++interrupts % 29 == 0) {
        sampling = 1;
        observed_fiber = fiber;
        selected = attempted++ % HANDOFF_COUNT;
        seen = 0;
        handoff_mark(RETURNED);
    }
}

__attribute__((destructor)) static void report_handoff(void) {
    if (!enabled) return;
    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    double ns = (double)scale.numer / scale.denom;
    uint64_t empty_ticks = 0;
    for (int i = 0; i < 100000; ++i) {
        uint64_t a = mach_absolute_time();
        empty_ticks += mach_absolute_time() - a;
    }
    fprintf(stderr, "handoff %llu %llu %.4f", (unsigned long long)interrupts,
            (unsigned long long)attempted, empty_ticks * ns / 100000);
    for (unsigned i = 0; i < HANDOFF_COUNT; ++i)
        fprintf(stderr, " %llu %.4f", (unsigned long long)counts[i],
                ticks[i] * ns / (counts[i] ? counts[i] : 1));
    fputc('\n', stderr);
}
