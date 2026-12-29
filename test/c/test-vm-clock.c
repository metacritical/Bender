/* AI-authored clock tests. */
#include "bender-features.h"
#include "vm_clock.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <errno.h>
#if defined(__APPLE__) && !defined(BENDER_PLAN9) && !defined(__plan9__) && !defined(BENDER_CLOCK_TEST_POSIX)
#include <pthread.h>
static void *read_clock(void *arg) { uint64_t v; (void)arg; assert(bender_clock_now_ns(&v)); return NULL; }
#endif

int main(void) {
    uint64_t x;
#if !defined(BENDER_CLOCK_TEST_POSIX) && !defined(BENDER_PLAN9) && !defined(__plan9__)
    uint64_t last;
#endif
    int i;
    assert(!bender_clock_now_ns(NULL));
    bender_clock_test_set(UINT64_MAX - 1);
    assert(bender_clock_available() && bender_clock_now_ns(&x) && x == UINT64_MAX - 1);
    bender_clock_test_advance(3);
    assert(bender_clock_now_ns(&x) && x == 1); /* explicit fake wrap */
    bender_clock_test_fail(1);
    assert(!bender_clock_available() && !bender_clock_now_ns(&x));
    bender_clock_test_set(7);
    assert(bender_clock_now_ns(&x) && x == 7); /* backward is observable */
    assert(!bender_clock_test_convert(1, 1, 0, &x));
    assert(bender_clock_test_convert(UINT64_MAX, UINT64_MAX, UINT64_MAX, &x) && x == UINT64_MAX);
    assert(bender_clock_test_convert(UINT64_MAX, 1, 2, &x) && x == UINT64_MAX / 2);
    assert(!bender_clock_test_convert(UINT64_MAX, 2, 1, &x));
#if defined(__SIZEOF_INT128__)
    { uint64_t seed = 12345; for (i = 0; i < 10000; ++i) {
        uint64_t t, n, d; __uint128_t expected;
        seed = seed * UINT64_C(6364136223846793005) + 1; t = seed;
        seed = seed * UINT64_C(6364136223846793005) + 1; n = seed;
        seed = seed * UINT64_C(6364136223846793005) + 1; d = seed | 1;
        expected = (__uint128_t)t * n / d;
        if (expected > UINT64_MAX) assert(!bender_clock_test_convert(t, n, d, &x));
        else assert(bender_clock_test_convert(t, n, d, &x) && x == (uint64_t)expected);
    } }
#endif
    bender_clock_test_real();
#if defined(__APPLE__) && !defined(BENDER_PLAN9) && !defined(__plan9__) && !defined(BENDER_CLOCK_TEST_POSIX)
    { pthread_t threads[8]; unsigned before, after;
      for (i = 0; i < 8; ++i) assert(!pthread_create(&threads[i], NULL, read_clock, NULL));
      for (i = 0; i < 8; ++i) assert(!pthread_join(threads[i], NULL));
      before = bender_clock_test_queries();
      assert(bender_clock_now_ns(&x)); after = bender_clock_test_queries();
      if (bender_clock_test_cache_available()) assert(before > 0 && before == after); }
#endif
#if defined(BENDER_CLOCK_TEST_POSIX)
    bender_clock_test_posix_reset(EINVAL, 0);
    assert(bender_clock_now_ns(&x) && x == UINT64_C(2000000000));
    assert(bender_clock_test_posix_reads(1) == 1 && bender_clock_test_posix_reads(0) == 1);
    assert(bender_clock_now_ns(&x) && bender_clock_test_posix_reads(1) == 1 && bender_clock_test_posix_reads(0) == 2);
    bender_clock_test_posix_reset(EINVAL, EINVAL);
    assert(!bender_clock_available());
    bender_clock_test_posix_reset(0, 0);
    assert(bender_clock_now_ns(&x) && x == UINT64_C(1000000000));
    assert(bender_clock_now_ns(&x) && bender_clock_test_posix_reads(0) == 0);
    bender_clock_test_posix_errors(EINVAL, 0);
    assert(!bender_clock_now_ns(&x) && bender_clock_test_posix_reads(0) == 0);
    bender_clock_test_posix_reset(EIO, 0);
    assert(!bender_clock_now_ns(&x) && bender_clock_test_posix_reads(0) == 0);
#elif defined(BENDER_PLAN9) || defined(__plan9__)
    assert(!bender_clock_available());
#else
    assert(bender_clock_available());
    assert(bender_clock_now_ns(&last));
    for (i = 0; i < 10000; ++i) { assert(bender_clock_now_ns(&x)); assert(x >= last); last = x; }
#endif
    puts("clock tests passed"); return 0;
}
