/* AI-authored live GC gate regression. Seed pressure counters at a real
 * call boundary; no allocator hook, synthetic heap object, or timing. */
#include "state.h"
#include <stdio.h>
#include <stdlib.h>

#ifndef BENDER_NATIVE_EXECUTORS
#error "Live GC gate fixture requires native work counters"
#endif

#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "live GC gate check failed: %s (line %d)\n", #expr, __LINE__); \
    exit(1); \
} } while (0)

enum { NONE, MAJOR, GLOBAL_MINOR, FIBER_MINOR, PROCESS_MINOR, ROUTES };
static const int stats[ROUTES] = {
    0, BENDER_NATIVE_STAT_GC_MAJOR, BENDER_NATIVE_STAT_GC_MINOR,
    BENDER_NATIVE_STAT_GC_FIBER_MINOR, BENDER_NATIVE_STAT_GC_PROCESS_MINOR
};
#define KIB ((size_t)1024)
#define BASE (256*KIB)
#ifndef GC_GATE_EXPECT_PLAIN_BASE_KIB
#define GC_GATE_EXPECT_PLAIN_BASE_KIB 8192
#endif
#ifndef GC_GATE_EXPECT_PLAIN_SCALE
#define GC_GATE_EXPECT_PLAIN_SCALE 96
#endif
#define PLAIN (BASE+GC_GATE_EXPECT_PLAIN_BASE_KIB*KIB+19*GC_GATE_EXPECT_PLAIN_SCALE)
#define INTERVAL (4*1024*KIB)
#define MAJOR_LIMIT (INTERVAL+53*KIB)

static const struct Case {
    size_t nursery, pressure;
    int global_due, route;
} cases[] = {
    {PLAIN-1, MAJOR_LIMIT-1, 0, NONE},
    {PLAIN,   MAJOR_LIMIT-1, 0, FIBER_MINOR},
    {PLAIN-1, MAJOR_LIMIT-1, 1, GLOBAL_MINOR},
    {PLAIN,   MAJOR_LIMIT-1, 1, FIBER_MINOR},
    {PLAIN,   MAJOR_LIMIT,   1, MAJOR},
    {PLAIN-1, MAJOR_LIMIT,   0, MAJOR},
};
static const struct Case *current;
static BenderFiber *active;
static uint64_t before[ROUTES];
static int direct, armed, checked;

static void verify_counts(int route) {
    for (int i = MAJOR; i < ROUTES; ++i) {
        uint64_t after = bender_native_stat(stats[i]);
        if (after != before[i] + (uint64_t)(route == i)) {
            fprintf(stderr, "case %ld direct=%d: route %d count %llu -> %llu; expected route %d\n",
                    (long)(current-cases), direct, i, (unsigned long long)before[i],
                    (unsigned long long)after, route);
            exit(1);
        }
    }
}

static void verify(BenderFiber *f) {
    REQUIRE(f == active && f == bender_vm.fiber && armed == 1);
    verify_counts(current->route);
    if (current->route == FIBER_MINOR) {
        REQUIRE(f->gc_nursery_bytes == 0);
        REQUIRE(f->gc_minor_blocks == bender_vm.block_count);
    } else if (current->route == MAJOR) {
        REQUIRE(bender_vm.next_collection == 0);
    } else if (current->route == NONE) {
        REQUIRE(f->gc_nursery_bytes == current->nursery);
    }
    ++checked;
}

static Bender arm(int32_t argc, Bender *argv) {
    bender_fixarity(argc,1);
    BenderFiber *f = bender_vm.fiber;
    REQUIRE(f == active && f != NULL && f->proc == NULL && !f->heap_strict && !armed);
    REQUIRE(f->gc_owner != 0 && !bender_vm.gc_suspend && !bender_vm.gc_active);
    armed = 1;
    bender_vm.gc_promoted = 0;
    for (int i = MAJOR; i < ROUTES; ++i) before[i] = bender_native_stat(stats[i]);
    bender_vm.gc_interval = INTERVAL;
    bender_vm.gc_major_live_blocks = 53;
    bender_vm.next_collection = current->pressure;
    bender_vm.gc_minor_threshold = BASE;
    f->gc_nursery_bytes = current->nursery;
    f->gc_minor_blocks = 19;
    bender_vm.gc_young_bytes = current->global_due ? BASE+256*(size_t)bender_vm.block_count : 0;
    if (direct) {
        size_t young = bender_vm.gc_young_bytes;
        REQUIRE(bender_native_gc_due() == (current->route != NONE));
        verify_counts(NONE);
        REQUIRE(bender_vm.next_collection == current->pressure && bender_vm.gc_young_bytes == young);
        REQUIRE(f->gc_nursery_bytes == current->nursery && f->gc_minor_blocks == 19);
        bender_native_maybe_collect();
        verify(f);
        /* The ordinary C-return gate must not trigger a second collection. */
        bender_vm.next_collection = bender_vm.gc_young_bytes = f->gc_nursery_bytes = 0;
    }
    return argv[0];
}

static Bender inspect(int32_t argc, Bender *argv) {
    bender_fixarity(argc,1);
    if (!direct) verify(bender_vm.fiber);
    else {
        REQUIRE(checked == 1 && armed == 1);
        verify_counts(current->route);
    }
    /* Clean up only artificial pressure before returning to other VM code. */
    bender_vm.next_collection = bender_vm.gc_young_bytes = active->gc_nursery_bytes = 0;
    return argv[0];
}

int main(void) {
    REQUIRE(bender_init() == 0);
    bender_native_work_counters(1);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env,"fixture-arm",bender_wrap_cfunction(arm),NULL);
    bender_def(env,"fixture-inspect",bender_wrap_cfunction(inspect),NULL);
    Bender fn, out;
    /* Both calls non-tail. The second observes the first VM C-return gate. */
    REQUIRE(bender_dostring(env,"(fn [] (fixture-arm 1) (fixture-inspect 2) 3)","live-gc-gate",&fn) == 0);
    REQUIRE(bender_checktype(fn,BENDER_FUNCTION));
    bender_gcroot(fn);
    unsigned total = 0;
    for (direct = 0; direct <= 1; ++direct) {
        for (size_t i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
            current = &cases[i];
            active = bender_fiber(bender_unwrap_function(fn),64,0,NULL);
            REQUIRE(active != NULL);
            Bender fiber = bender_wrap_fiber(active);
            bender_gcroot(fiber);
            armed = checked = 0;
            REQUIRE(bender_continue(active,bender_wrap_nil(),&out) == BENDER_SIGNAL_OK);
            REQUIRE(bender_equals(out,bender_wrap_integer(3)) && checked == 1);
            ++total;
            bender_gcunroot(fiber);
        }
    }
    bender_gcunroot(fn);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    printf("Live GC gate: %u exact VM C-return and native helper dispatch checks\n",total);
    return 0;
}
