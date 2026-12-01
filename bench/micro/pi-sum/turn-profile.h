/* AI-authored macOS probe, included only in a scratch amalgamation running
 * the single-lane pi-sum fixture. A "turn" here is a Bender scheduler turn,
 * not an OS thread context switch. */
#include <mach/mach_time.h>

static int measure_turns;
static BenderFiber *last_yield;
static uint64_t yield_time, gap_ticks, gap_count, compare_ticks, compare_count;

__attribute__((constructor)) static void setup_turn_probe(void) {
    measure_turns = getenv("PI_MEASURE_TURNS") != NULL;
}

static void before_resume(BenderFiber *fiber) {
    if (last_yield == fiber) {
        gap_ticks += mach_absolute_time() - yield_time;
        gap_count++;
    }
    last_yield = NULL;
}

static void after_resume(BenderFiber *fiber, BenderSignal sig) {
    if (sig == BENDER_SIGNAL_INTERRUPT) {
        last_yield = fiber;
        yield_time = mach_absolute_time();
    }
}

__attribute__((destructor)) static void report_turn_probe(void) {
    if (!measure_turns) return;
    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    double ms = (double)scale.numer / scale.denom / 1e6;
    /* Control for the nonzero cost of two adjacent clock reads. Report it
     * separately rather than treating subtraction as exact. */
    uint64_t empty = 0;
    for (int i = 0; i < 100000; ++i) {
        uint64_t start = mach_absolute_time();
        empty += mach_absolute_time() - start;
    }
    fprintf(stderr, "turns %llu %.9f %llu %.9f %.9f\n",
            (unsigned long long)gap_count, gap_ticks * ms,
            (unsigned long long)compare_count, compare_ticks * ms, empty * ms / 100000);
}
