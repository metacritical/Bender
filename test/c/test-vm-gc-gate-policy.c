/* AI-authored isolated GC dispatch-policy test. No VM or allocator is linked.
 * Include the real predicate and dispatch macro; fake callbacks only record
 * a decision. The fixture fields are not a runtime ABI or object layout. */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "GC gate fixture check failed: %s (%d)\n", #condition, __LINE__); \
    exit(1); \
} } while (0)

typedef struct BenderFiber {
    size_t gc_nursery_bytes, gc_minor_blocks;
    void *proc;
    bool heap_strict;
} BenderFiber;

typedef struct BenderVM {
    size_t next_collection, gc_interval, gc_major_live_blocks;
    size_t gc_minor_threshold, gc_young_bytes, block_count;
    BenderFiber *fiber;
} BenderVM;

typedef enum { NONE, MAJOR, GLOBAL_MINOR, FIBER_MINOR, PROCESS_MINOR } Route;
static BenderVM bender_vm;
static Route observed;
static unsigned calls;

static void choose(Route r) { observed = r; ++calls; }
static void bender_collect(void) { choose(MAJOR); }
static void bender_collect_minor(void) { choose(GLOBAL_MINOR); }
static void bender_collect_fiber_minor_probed(BenderFiber *f) {
    REQUIRE(f == bender_vm.fiber);
    choose(FIBER_MINOR);
}
static void bender_collect_process_probed(void *p) {
    REQUIRE(bender_vm.fiber != NULL && p != NULL && p == bender_vm.fiber->proc);
    choose(PROCESS_MINOR);
}

#define BENDER_UNLIKELY(x) (x)
#define BENDER_PRESSURE_SAFE(label) ((void)(label))
#include "vm_gc_gate_impl.h"

/* Fixed oracle values independent of the implementation's macros. */
#define KIB ((size_t)1024)
#define MIB (1024 * KIB)
#ifndef GC_GATE_EXPECT_PLAIN_BASE_KIB
#define GC_GATE_EXPECT_PLAIN_BASE_KIB 8192
#endif
#ifndef GC_GATE_EXPECT_PLAIN_SCALE
#define GC_GATE_EXPECT_PLAIN_SCALE 96
#endif
#define EXPECT_PLAIN_LIMIT(blocks) (256 * KIB + GC_GATE_EXPECT_PLAIN_BASE_KIB * KIB \
                                    + (size_t)(blocks) * GC_GATE_EXPECT_PLAIN_SCALE)
static const size_t base = 256 * KIB;
static const size_t interval = 4 * MIB;
static const size_t major_live = 53;
static const size_t live_blocks = 127;
static const size_t snapshot_blocks = 19;
static const size_t MAJOR_LIMIT = 4 * MIB + 53 * KIB;
static const size_t GLOBAL_LIMIT = 256 * KIB + 127 * 256;
static const size_t PLAIN_LIMIT = EXPECT_PLAIN_LIMIT(19);
static const size_t PROC_LIMIT = 256 * KIB + 19 * 256;
static unsigned checked;

static void trial(const char *label, BenderFiber *f, size_t pressure, size_t young, Route want) {
    bender_vm = (BenderVM){.next_collection = pressure, .gc_interval = interval,
        .gc_major_live_blocks = major_live, .gc_minor_threshold = base,
        .gc_young_bytes = young, .block_count = live_blocks, .fiber = f};
    observed = NONE;
    calls = 0;
    int due = vm_gc_due_at(&bender_vm,f);
    maybe_collect();
    if (due != (want != NONE) || observed != want || calls != (unsigned)(want != NONE)) {
        fprintf(stderr, "%s: want route %d, got %d (%u calls), predicate %d\n",
                label, (int)want, (int)observed, calls, due);
        exit(1);
    }
    ++checked;
}

static void plain_boundary(const char *below, const char *exact, size_t blocks, bool strict) {
    size_t limit = EXPECT_PLAIN_LIMIT(blocks);
    BenderFiber f = {.gc_nursery_bytes = limit - 1, .gc_minor_blocks = blocks,
                     .heap_strict = strict};
    trial(below, &f, 0, 0, NONE);
    f.gc_nursery_bytes = limit;
    trial(exact, &f, 0, 0, FIBER_MINOR);
}

static void check_plain_snapshots(void) {
    plain_boundary("strict plain below scaled", "strict plain exact scaled", snapshot_blocks, true);
    plain_boundary("zero snapshot below fixed base", "zero snapshot at fixed base", 0, false);
    plain_boundary("strict zero snapshot below fixed base", "strict zero snapshot at fixed base", 0, true);
    /* The stock (8 MiB + 96 per block) and old (256 per block) thresholds
     * cross between these snapshots. Both policies must pass either side. */
    plain_boundary("plain crossover low: below", "plain crossover low: exact", 52428, false);
    plain_boundary("plain crossover high: below", "plain crossover high: exact", 52429, false);
    plain_boundary("plain large snapshot: below unclamped", "plain large snapshot: exact unclamped", 70000, false);
}

int main(void) {
    /* Clamp work to exact boundary vectors, not elapsed time or real GC. */
    int process;
    BenderFiber f = {.gc_minor_blocks = snapshot_blocks};
    trial("no fiber below both",NULL,MAJOR_LIMIT-1,GLOBAL_LIMIT-1,NONE);
    trial("no fiber exact global",NULL,MAJOR_LIMIT-1,GLOBAL_LIMIT,GLOBAL_MINOR);
    trial("no fiber exact major",NULL,MAJOR_LIMIT,GLOBAL_LIMIT,MAJOR);
    f.gc_nursery_bytes = PLAIN_LIMIT-1;
    trial("plain below scaled",&f,MAJOR_LIMIT-1,GLOBAL_LIMIT-1,NONE);
    trial("declined plain falls through",&f,MAJOR_LIMIT-1,GLOBAL_LIMIT,GLOBAL_MINOR);
    trial("major before declined plain",&f,MAJOR_LIMIT,GLOBAL_LIMIT-1,MAJOR);
    f.gc_nursery_bytes = PLAIN_LIMIT;
    trial("plain at exact snapshot threshold",&f,MAJOR_LIMIT-1,GLOBAL_LIMIT-1,FIBER_MINOR);
    trial("one collection when plain and global due",&f,MAJOR_LIMIT-1,GLOBAL_LIMIT,FIBER_MINOR);
    trial("major before due plain",&f,MAJOR_LIMIT,GLOBAL_LIMIT,MAJOR);
    f.heap_strict = true;
    f.gc_nursery_bytes = base;
    trial("strict flag alone is still plain",&f,0,0,NONE);
    check_plain_snapshots();
    f.proc = &process;
    f.gc_nursery_bytes = base-1;
    trial("strict proc below base",&f,0,0,NONE);
    trial("strict proc below base, global due",&f,0,GLOBAL_LIMIT,GLOBAL_MINOR);
    f.gc_nursery_bytes = base;
    trial("strict proc exactly base",&f,0,GLOBAL_LIMIT,PROCESS_MINOR);
    trial("major before strict proc",&f,MAJOR_LIMIT,GLOBAL_LIMIT,MAJOR);
    f.heap_strict = false;
    f.gc_nursery_bytes = PROC_LIMIT-1;
    trial("nonstrict proc below exact scale",&f,0,0,NONE);
    trial("nonstrict proc declines, global due",&f,0,GLOBAL_LIMIT,GLOBAL_MINOR);
    f.gc_nursery_bytes = PROC_LIMIT;
    trial("nonstrict proc exact snapshot",&f,0,0,FIBER_MINOR);
    f.gc_minor_blocks = 70000;
    f.gc_nursery_bytes = 16*MIB;
    trial("proc declines at former clamp",&f,0,0,NONE);
    f.gc_nursery_bytes = 256*KIB+70000u*256u;
    trial("proc reaches unclamped threshold",&f,0,0,FIBER_MINOR);
    BenderVM detached = bender_vm;
    detached.fiber = NULL;
    REQUIRE(!vm_gc_due_at(&detached,NULL));
    REQUIRE(vm_gc_due_at(&detached,&f));
    detached.next_collection = MAJOR_LIMIT;
    REQUIRE(vm_gc_due_at(&detached,NULL));
    checked += 3;
    printf("GC gate policy: %u exact predicate and dispatch checks\n",checked);
    return 0;
}
