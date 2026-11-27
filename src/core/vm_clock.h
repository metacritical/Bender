/* AI-authored isolated clock abstraction; not yet used by the scheduler. */
#ifndef BENDER_VM_CLOCK_H
#define BENDER_VM_CLOCK_H
#include <stdint.h>

/* Return 1 and write nanoseconds on success, otherwise return 0 (including
 * unrepresentable conversions); zero is a valid reading. available() probes
 * the same source and may succeed even if a later read fails. Callers must
 * fall back to a bounded poll count on ANY failed read, not wall time.
 * The chosen monotonic clock may exclude sleep. A successful but stalled
 * clock cannot be detected here and provides no time bound. Readings are
 * uint64 nanoseconds, not a wrapping deadline: backwards, wrap, and intervals
 * ambiguous under the caller's observation bound must be treated as failure.
 * Source parameters use lock-free atomic caching where available; otherwise
 * they are queried each time. POSIX source selection requires lock-free
 * 32-bit atomics; otherwise it is unavailable. Production calls are thread-safe.
 * Scheduler fallback, exact-T and wrap-ambiguity tests are deferred to step
 * (c); this module supplies readings, not scheduler policy. Platform evidence:
 * only macOS and host-simulated Plan 9 have been compiled; Windows and Linux
 * are unverified because their toolchains were not available. */
int bender_clock_now_ns(uint64_t *out);
int bender_clock_available(void);
#ifdef BENDER_CLOCK_TEST
/* Single-threaded control: the fake supplies nanoseconds directly, independently
 * of the tick conversion seam. Production builds contain no fake hooks. */
void bender_clock_test_set(uint64_t value);
void bender_clock_test_advance(uint64_t delta);
void bender_clock_test_fail(int fail);
void bender_clock_test_real(void);
unsigned bender_clock_test_queries(void);
int bender_clock_test_cache_available(void);
#ifdef BENDER_CLOCK_TEST_POSIX
void bender_clock_test_posix_reset(int raw_error, int mono_error);
void bender_clock_test_posix_errors(int raw_error, int mono_error);
unsigned bender_clock_test_posix_reads(int raw);
#endif
int bender_clock_test_convert(uint64_t ticks, uint64_t numer, uint64_t denom, uint64_t *out);
#endif
#endif
