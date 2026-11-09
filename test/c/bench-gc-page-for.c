/* G1a go/no-go microbenchmark (docs/internals/g1-arena-implementation-plan.md
 * §2.5). NOT part of `make test`; run through
 * bench/results/g1a-arena/run-gate.py, which builds this against
 * build/libbender.a and runs each case in child processes with
 * BENDER_GC_ARENA=0 and =1 interleaved (the switch is read when the VM's
 * slab state is created, i.e. in bender_init).
 *
 *   bench-gc-page-for L <pages>   lookup: bender_gc_scoped_immune over a
 *                                 shuffled set of objects spread over
 *                                 <pages> slab pages (512 B class, 7/page)
 *   bench-gc-page-for B <pages>   barrier: bender_gc_barrier(old array,
 *                                 young table) for random pairs; containers
 *                                 fill <pages> pages (64 B class)
 *   bench-gc-page-for M <arrays>  minor: wall time of bender_collect_minor
 *                                 over <arrays> rooted old arrays
 *
 * Prints one line: "case=.. n=.. ns_per_op=.. checksum=.." (median of 7
 * timed rounds after one warm-up). */

#include <bender.h>
#include "gc.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double) ts.tv_sec * 1e9 + (double) ts.tv_nsec;
}

static uint64_t rng_state = 0x9E3779B97F4A7C15ull;
static uint64_t rng(void) {
    uint64_t x = rng_state;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    rng_state = x;
    return x * 0x2545F4914F6CDD1Dull;
}

static void shuffle(uint32_t *a, size_t n) {
    for (size_t i = n - 1; i > 0; i--) {
        size_t j = (size_t) (rng() % (i + 1));
        uint32_t t = a[i]; a[i] = a[j]; a[j] = t;
    }
}

static int cmp_double(const void *a, const void *b) {
    double x = *(const double *) a, y = *(const double *) b;
    return (x > y) - (x < y);
}

#define ROUNDS 7

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s L|B|M <count>\n", argv[0]);
        return 2;
    }
    char mode = argv[1][0];
    size_t count = (size_t) strtoull(argv[2], NULL, 10);
    bender_init();
    double rounds[ROUNDS];
    uint64_t checksum = 0;
    size_t n = 0;

    if ('L' == mode) {
        /* ~500 B tuples land in the 512 B class: 7 per page. */
        n = count * 7;
        BenderArray *keep = bender_array((int32_t) n);
        bender_gcroot(bender_wrap_array(keep));
        void **objs = malloc(sizeof(void *) * n);
        for (size_t i = 0; i < n; i++) {
            Bender *t = bender_tuple_begin(58);
            for (int k = 0; k < 58; k++) t[k] = bender_wrap_nil();
            const Bender *tt = bender_tuple_end(t);
            bender_array_push(keep, bender_wrap_tuple(tt));
            objs[i] = (void *) bender_tuple_head(tt);
        }
        uint32_t *perm = malloc(sizeof(uint32_t) * n);
        for (size_t i = 0; i < n; i++) perm[i] = (uint32_t) i;
        shuffle(perm, n);
        size_t ops = 20u * 1000u * 1000u;
        for (int r = -1; r < ROUNDS; r++) {
            double t0 = now_ns();
            size_t j = 0;
            for (size_t i = 0; i < ops; i++) {
                checksum += (uint64_t) bender_gc_scoped_immune(objs[perm[j]]);
                if (++j == n) j = 0;
            }
            double t1 = now_ns();
            if (r >= 0) rounds[r] = (t1 - t0) / (double) ops;
        }
    } else if ('B' == mode) {
        /* Empty arrays are 64 B class objects: 63 per page. */
        n = count * 63;
        BenderArray *keep = bender_array((int32_t) n);
        bender_gcroot(bender_wrap_array(keep));
        BenderArray **cs = malloc(sizeof(BenderArray *) * n);
        for (size_t i = 0; i < n; i++) {
            cs[i] = bender_array(0);
            bender_array_push(keep, bender_wrap_array(cs[i]));
        }
        /* Two minors age the container pages old (no major: majors reset
         * page ages to young). */
        bender_collect_minor();
        bender_collect_minor();
        size_t nv = 1u << 16;
        BenderArray *vkeep = bender_array((int32_t) nv);
        bender_gcroot(bender_wrap_array(vkeep));
        Bender *vals = malloc(sizeof(Bender) * nv);
        for (size_t i = 0; i < nv; i++) {
            vals[i] = bender_wrap_table(bender_table(0));
            bender_array_push(vkeep, vals[i]);
        }
        uint32_t *perm = malloc(sizeof(uint32_t) * n);
        for (size_t i = 0; i < n; i++) perm[i] = (uint32_t) i;
        shuffle(perm, n);
        size_t ops = 20u * 1000u * 1000u;
        for (int r = -1; r < ROUNDS; r++) {
            double t0 = now_ns();
            size_t j = 0;
            for (size_t i = 0; i < ops; i++) {
                bender_gc_barrier(cs[perm[j]], vals[i & (nv - 1)]);
                if (++j == n) j = 0;
            }
            double t1 = now_ns();
            if (r >= 0) rounds[r] = (t1 - t0) / (double) ops;
        }
        checksum = (uint64_t) n;
    } else if ('M' == mode) {
        n = count;
        BenderArray *keep = bender_array((int32_t) n);
        bender_gcroot(bender_wrap_array(keep));
        for (size_t i = 0; i < n; i++) bender_array_push(keep, bender_wrap_array(bender_array(0)));
        bender_collect_minor();
        bender_collect_minor();
        for (int r = -1; r < ROUNDS; r++) {
            double t0 = now_ns();
            bender_collect_minor();
            double t1 = now_ns();
            if (r >= 0) rounds[r] = (t1 - t0) / (double) n;
        }
        checksum = (uint64_t) keep->count;
    } else {
        fprintf(stderr, "unknown case %c\n", mode);
        return 2;
    }
    qsort(rounds, ROUNDS, sizeof(double), cmp_double);
    BenderGcArenaStats st;
    bender_gc_arena_stats(&st);
    printf("case=%c count=%zu n=%zu ns_per_op=%.3f min=%.3f max=%.3f arena=%d "
           "arena_pages=%zu fallback_pages=%zu checksum=%llu\n",
           mode, count, n, rounds[ROUNDS / 2], rounds[0], rounds[ROUNDS - 1],
           st.on, st.listed_pages, st.fallback_pages, (unsigned long long) checksum);
    bender_deinit();
    return 0;
}
