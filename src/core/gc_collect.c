/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/


/* AI-authored module split: the collection entry points. The per-lane probe
 * clock, the probed minor/proc/local minor entry points, the major-census log
 * switch, bender_collect, and the minor and full collect bodies. Moved
 * verbatim from src/core/gc.c (behavior-preserving refactor); see
 * docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "symcache.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_young.h"
#include "proc.h"
#include "util.h"
#include "fiber.h"
#include "ev.h"
#include "vector.h"
#include "compile.h"
#include "arena.h"
#include "gc_stats.h"
#include "gc_minor_reclaim.h"
#include "gc_gen_barrier.h"
#include "vm_clock.h"
#endif

#ifdef BENDER_WINDOWS
#include <windows.h>
#endif

/* Minor collection (Phase 2b-iii policy): mark from the same roots (old-
 * clean tables/arrays prune via the gate; old→young edges arrive via
 * the barrier-dirtied pages, which are traversed like everything else),
 * then sweep young dead blocks only. Weak-ref dropping waits for majors
 * (conservative: weak-held young objects float until then). Afterwards
 * young pages age (cap old) and dirty flags clear. */
static void bender_collect_minor_body(void);
static void bender_collect_body(void);

/* ---- P0 per-lane GC probe (see gc.h) ---------------------------------- */
BenderLaneProbe bender_lane_probes[BENDER_LANE_PROBE_SLOTS];
BENDER_THREAD_LOCAL int bender_fiber_minor_last_kind = 0;

uint64_t bender_probe_now_ns(void) {
#ifdef BENDER_WINDOWS
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (uint64_t) ((double) count.QuadPart * 1e9 / (double) freq.QuadPart);
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    if (0 != clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
    return (uint64_t) ts.tv_sec * 1000000000ull + (uint64_t) ts.tv_nsec;
#else
    uint64_t ns;
    return bender_clock_now_ns(&ns) ? ns : 0;
#endif
}

BenderLaneProbe *bender_lane_probe_self(void) {
    int32_t lane = bender_vm.lane_id;
    if (lane < 0 || lane >= BENDER_LANE_PROBE_SLOTS) lane = 0;
    return &bender_lane_probes[lane];
}

void bender_collect_minor(void) {
#ifdef BENDER_NATIVE_V2_TEST
    bender_native_v2_test_effect();
#endif
    if (bender_vm.gc_suspend || bender_vm.gc_active) { BN_INVALIDATE(); return; }
    /* AI-authored: the old generation outgrew its pacing limit (see
     * bender_gc_promotion_due); a major collects it and the young pages. */
    if (bender_gc_promotion_due() || bender_gen_minor_due()) {
        bender_collect();
        return;
    }
    bender_gen_verify_invariant("minor-start"); /* AI-authored (G1 Step 5): V1 */
    uint64_t t0 = bender_gc_stats_begin();
    /* AI-authored: collection callbacks must not reenter the collector.
     * Active state is VM-local, not exchanged on fiber switches, and
     * touches only collection entry/exit, never the allocation hot path. */
    bender_vm.gc_signal_boundary = bender_vm.signal_buf;
    BENDER_NP_LIST_ENTRY(); bender_vm.gc_active++; BN_BEGIN();
    bender_collect_minor_body();
    bender_vm.gc_active--;
    bender_gc_stats_end(BENDER_GCS_MINOR, t0);
    BenderLaneProbe *pr = bender_lane_probe_self();
    double ns = (double) (bender_probe_now_ns() - t0);
    pr->gminor += 1;
    pr->gminor_ns += ns;
    if (ns > pr->gminor_max_ns) pr->gminor_max_ns = ns;
}

void bender_collect_fiber_minor_probed(BenderFiber *f) {
    int is_proc = (NULL != f->proc);
    uint64_t t0 = bender_gc_stats_begin();
    bender_collect_fiber_minor(f);
    bender_gc_stats_end(BENDER_GCS_FIBER_MINOR, t0);
    double ns = (double) (bender_probe_now_ns() - t0);
    BenderLaneProbe *pr = bender_lane_probe_self();
    if (is_proc) {
        pr->sm_proc += 1;
        pr->sm_proc_ns += ns;
    } else {
        pr->sm_other += 1;
        pr->sm_other_ns += ns;
    }
    if (ns > pr->sm_max_ns) pr->sm_max_ns = ns;
}

void bender_collect_process_probed(struct BenderProcess *proc) {
    uint64_t t0 = bender_gc_stats_begin();
    bender_collect_process(proc);
    bender_gc_stats_end(BENDER_GCS_PROC, t0);
    double ns = (double) (bender_probe_now_ns() - t0);
    BenderLaneProbe *pr = bender_lane_probe_self();
    pr->pc += 1;
    pr->pc_ns += ns;
}

/* BENDER_GC_MAJOR_LOG=1 (read once): one stderr line per major collection
 * with the trigger inputs (vm.c maybe_collect: next_collection >= gc_interval
 * + gc_major_live_blocks * BENDER_FULL_SCALE) before the collection, the
 * block count and next threshold after it, and a slab page census (total,
 * mixed, owner-0, and pages flipped to mixed by code-cache pinning). Pages
 * are BENDER_SLAB_PAGE_SIZE bytes. Diagnostic only; O(pages) per major. */
static volatile int bender_gc_major_log_slot = -1;
typedef struct {
    size_t pages, mixed, owner0;
} BenderSlabCensus;
static BenderSlabCensus bender_slab_census(void) {
    BenderSlabCensus c = {0, 0, 0};
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return c;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        for (BenderSlabPage *p = ss->pages[i]; NULL != p; p = p->next) {
            c.pages++;
            if (p->mixed) c.mixed++;
            else if (0 == p->owner) c.owner0++;
        }
    }
    return c;
}

/* A request made by a collection callback is a no-op, not a recursive
 * collection or an immediate post-sweep retry. Later pressure must cross
 * the normal threshold to trigger the next collection. */
void bender_collect(void) {
#ifdef BENDER_NATIVE_V2_TEST
    bender_native_v2_test_effect();
#endif
    if (bender_vm.gc_suspend || bender_vm.gc_active) {
        bender_collect_body(); /* keeps its own suspend handling */
        return;
    }
    int log = bender_env_flag_once(&bender_gc_major_log_slot, "BENDER_GC_MAJOR_LOG");
    size_t blocks0 = 0, next0 = 0, interval0 = 0, live0 = 0;
    BenderSlabCensus c0 = {0, 0, 0};
    const char *who = "none";
    uint32_t who_serial = 0;
    double spawned0 = 0;
    if (log) {
        blocks0 = bender_vm.block_count;
        next0 = bender_vm.next_collection;
        interval0 = bender_vm.gc_interval;
        live0 = bender_vm.gc_major_live_blocks;
        c0 = bender_slab_census();
        BenderFiber *f = bender_vm.fiber;
        if (NULL != f) {
            who = (NULL != f->proc) ? "proc" : "non-proc";
            if (NULL != f->proc) who_serial = (uint32_t) ((f->proc->pid >> 32) & 0xFFFFFFu);
        }
        spawned0 = bender_lane_probe_self()->procs_spawned;
    }
    uint64_t t0 = bender_gc_stats_begin();
    bender_collect_body();
    bender_gc_stats_end(BENDER_GCS_MAJOR, t0);
    BenderLaneProbe *pr = bender_lane_probe_self();
    double ns = (double) (bender_probe_now_ns() - t0);
    pr->major += 1;
    pr->major_ns += ns;
    if (ns > pr->major_max_ns) pr->major_max_ns = ns;
    if (log) {
        static BENDER_THREAD_LOCAL double spawned_at_last = 0;
        BenderSlabCensus c1 = bender_slab_census();
        size_t threshold0 = interval0 + live0 * 1024;
        size_t threshold1 = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
        fprintf(stderr,
                "[gc-major] lane=%d n=%.0f dur_ms=%.1f who=%s slot=%u "
                "procs_spawned=%.0f procs_since_last=%.0f "
                "next_collection=%zu interval=%zu live_prev=%zu threshold=%zu overshoot=%td "
                "blocks_before=%zu blocks_after=%zu interval_after=%zu threshold_after=%zu "
                "pages_before=%zu mixed_before=%zu owner0_before=%zu "
                "pages_after=%zu mixed_after=%zu owner0_after=%zu pin_flipped=%zu page_bytes=%d\n",
                bender_vm.lane_id, pr->major, ns / 1e6, who, who_serial,
                spawned0, spawned0 - spawned_at_last,
                next0, interval0, live0, threshold0, (ptrdiff_t) (next0 - threshold0),
                blocks0, bender_vm.block_count, bender_vm.gc_interval, threshold1,
                c0.pages, c0.mixed, c0.owner0, c1.pages, c1.mixed, c1.owner0,
                bender_gc_pin_flipped_pages, (int) BENDER_SLAB_PAGE_SIZE);
        spawned_at_last = spawned0;
    }
}

static void bender_collect_minor_body(void) {
    BENDER_GC_WORK_TICK(work_gc_minor); BENDER_PRESSURE_CHECK("minor-entry");
#ifdef BENDER_GC_COUNT
    g_n_minor++;
#endif
    /* Same invariant as full collects: marking requires all REACHABLE
     * bits clear. Scoped process collects set bits on blocks living in
     * OTHER fibers' lists and sweep only their own, so foreign bits can
     * be stale-set here; a conservative minor that early-returns on a
     * stale old container orphans every young object reachable only
     * through it (proven: closures mid-suite swept while live). */
    size_t stamp_seg = bender_stamp_log_begin();
    bender_gc_epoch_next();
    depth = BENDER_RECURSION_GUARD;
    bender_vm.gc_mark_phase = 1;
    bender_vm.gc_minor_phase = 1;
    bender_gc_minor_pruned = 0;
    /* AI-authored (G1 Step 5.4): global minors are generational. */
    int gen = bender_gen_minor_begin(1);
    bender_mark_roots();
    bender_vm.gc_mark_phase = 0;
    if (!bender_gen_minor_verify() && BENDER_GC_VERIFY_ON()) {
        if (bender_gc_verify_minor()) {
            fprintf(stderr, "gc-verify: minor mark incomplete, aborting\n");
            abort();
        }
    }
    BN_VERIFY(NULL, 0); BN_END();
    bender_gc_minor_sweep_begin(0);
    /* AI-authored (nursery Step 1): orphan young chains only, before the
     * global list sweep (live fibers chains wait for their own minors). */
    bender_young_sweep_orphans();
    bender_sweep_heaps(0);
    bender_gc_minor_sweep_end();
    bender_gen_minor_end(gen, stamp_seg);
    bender_stamp_log_end(stamp_seg);
    bender_vm.gc_minor_phase = 0;
    bender_gen_verify_unstamped("minor");
    /* Age surviving young pages. Dirty flags deliberately persist until
     * the next major: a young referee needs several minors to age out,
     * so clearing per-minor would drop coverage while it is still young
     * (old container + young entry swept live). Stale-dirty pages cost
     * only extra traversal, never correctness. */
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    /* AI-authored (G1 Step 5.5, design 4.4): under generational collection
     * the generation is the OLD bit, and tenure feeds promotion pacing; page
     * ages stay 0, so a minor may free any unmarked listed object. */
    if (NULL != ss && !gen) {
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            for (BenderSlabPage *p = ss->pages[i]; NULL != p; p = p->next) {
                if (p->age < BENDER_SLAB_OLD_AGE) {
                    p->age++;
                    /* Promotion barrier (Phase 2b-iii): edges stored while
                     * the page was young were never write-barriered (young
                     * pages are always traversed, so the barrier correctly
                     * early-outs). Dirty the page exactly once at the
                     * young->old transition so its first minor as an old
                     * page traverses those edges; stores made while old are
                     * covered by the regular bender_gc_barrier. */
                    if (p->age == BENDER_SLAB_OLD_AGE) {
                        p->dirty = 1;
                        bender_gc_stats_promoted((size_t) p->live * bender_slab_classes[i]);
                        bender_gc_promoted((size_t) p->live * bender_slab_classes[i]);
                    }
                }
            }
        }
    }
    if (NULL != ss) bender_vm.gc_young_bytes = 0;
}

/* Run garbage collection */
BENDERGC_PRIVATE void bender_collect_body(void) {
#ifdef BENDER_GC_COUNT
    fprintf(stderr, "gc-count: minor=%ld major=%ld owned=%ld proc=%ld\n",
            g_n_minor, g_n_major, g_n_owned, g_n_proc);
    fflush(stderr);
#endif
    if (bender_vm.gc_suspend || bender_vm.gc_active) { BN_INVALIDATE(); return; }
    bender_vm.gc_signal_boundary = bender_vm.signal_buf;
    BENDER_NP_LIST_ENTRY(); bender_vm.gc_active++; BN_BEGIN();
    BENDER_GC_WORK_TICK(work_gc_major); BENDER_PRESSURE_CHECK("major-entry");
#ifdef BENDER_GC_COUNT
    g_n_major++;
#endif
    bender_gc_epoch_next();
    depth = BENDER_RECURSION_GUARD;
    bender_vm.gc_mark_phase = 1;
    /* AI-authored (G1 Step 5.4): the OLD stop is off and the log is dropped;
     * the old-list sweep rebuilds it (gc_gen_old.c). */
    bender_gen_major_begin();
    /* Pre-clear every listed block's epoch stamp before marking. This
     * restores the invariant bender_clear_all_reachable_bits was written
     * for (its comment says "full collects therefore pre-clear every
     * bit before marking") but which was never actually invoked.
     * Scoped collections (per-fiber/per-proc minors) mark foreign-listed
     * blocks through shared C roots (top_dyns, the proc registry, xfb,
     * the ev queues) and then sweep only their own lists, so those
     * foreign blocks carry stamps past the sweep that should have
     * cleared them. Left in place, a 15-collection epoch wrap can turn
     * such a stale stamp into a false bender_gc_reachable verdict:
     * bender_mark's early return then skips re-marking a LIVE block's
     * subtree and the sweep below frees its unmarked children while
     * reachable. O(listed blocks), the same order as the major. */
    bender_clear_all_reachable_bits();
    /* Try to prevent many major collections back to back.
     * A full collection will take O(bender_vm.block_count) time.
     * If we have a large heap, make sure our interval is not too
     * small so we won't make many collections over it. This is just a
     * heuristic for automatically changing the gc interval */
    if (bender_vm.block_count * 8 > bender_vm.gc_interval) {
        bender_vm.gc_interval = bender_vm.block_count * sizeof(BenderGCObject);
    }
    bender_mark_roots();
    bender_vm.gc_mark_phase = 0;
    bender_vm.gc_minor_release = 0;
    BN_VERIFY(NULL, 0); BN_END(); bender_sweep(); BENDER_PRESSURE_CHECK("major-reset");
    /* AI-authored: survivors are known; copy parked oversized stacks down. */
    bender_stack_shrink_parked();
    bender_vm.gc_major_live_blocks = bender_vm.block_count;
    bender_gc_major_done();
    bender_vm.next_collection = 0; BENDER_PRESSURE_RESET();
    bender_gen_verify_invariant("major-rebuild"); /* AI-authored (G1 Step 5.4): V1 */
    bender_gen_verify_unstamped("major");
    bender_vm.gc_active--;
    /* NOTE (Phase 2a root discipline): scratch memory is deliberately NOT
     * reclaimed here. Scratch lifetimes belong to their C scopes (compile
     * buffers, vectors, table storage, ...), which routinely span Bender
     * allocations and therefore collections; freeing it per-collect
     * invalidates live scratch (use-after-free, then an "invalid
     * bender_sfree" abort). Panic-leaked scratch is still recovered at
     * shutdown in bender_clear_memory. */
}
