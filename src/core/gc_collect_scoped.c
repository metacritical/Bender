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


/* AI-authored module split: the scoped collections. The cross-fiber
 * remembered set's owner buckets, the per-fiber minor reset and its
 * no-candidate short circuits, the scoped-mode switch and the retire lists,
 * bender_collect_fiber_minor, the per-proc shared roots, the proc verifier, and
 * bender_collect_process. Moved verbatim from src/core/gc.c
 * (behavior-preserving refactor); see docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include <unistd.h>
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
#include "gc_minor_reclaim.h"
#include "gc_gen_barrier.h"
#endif

/* Step 1.3 per-fiber minor: free only the target's young unmarked
 * blocks. Marking is complete (full roots + every census fiber, so no
 * unreaped referrer can dangle, plus the cross-fiber remembered set),
 * which makes this at least as sound as a full minor; precision comes
 * from the sweep filter (foreign young unmarked floats until a global
 * collection). No aging, no global pressure reset, no weak dropping
 * (minor rules, unchanged): promotion and global cadence stay owned by
 * full minors/majors. Only the target's nursery counter resets. A stuck
 * remembered set degrades to a full minor (missing edges would be
 * unsound to ignore). */

/* Erlang-parity messaging fix, final form: true owner-bucketing at
 * insert time. Two attempts preceded this (a) full linear scan with
 * an owner filter -- O(n) per minor, O(n^2) overall; (b) a lazily
 * rebuilt sorted-by-owner index -- amortizes correctly only when
 * scans are rare between rebuilds, but this workload scans on almost
 * every insert, so its unsorted-tail scan cost stayed quadratic in
 * practice (directly profiled and self-corrected, see proc-lanes.md).
 * This append is O(1) amortized (same doubling-array pattern as the
 * main xfb array itself) and needs no sort of any kind. */
BENDERGC_PRIVATE void bender_xfb_bucket_append(BenderSlabState *ss, uint32_t owner, Bender cobj) {
    if (NULL == ss->xfb_buckets) {
        ss->xfb_buckets = bender_malloc(BENDER_XFB_NBUCKETS * sizeof(struct BenderXfbBucketNode *));
        if (NULL == ss->xfb_buckets) return;
        memset(ss->xfb_buckets, 0, BENDER_XFB_NBUCKETS * sizeof(struct BenderXfbBucketNode *));
    }
    size_t slot = owner % BENDER_XFB_NBUCKETS;
    struct BenderXfbBucketNode *node = ss->xfb_buckets[slot];
    while (NULL != node && node->owner != owner) node = node->next;
    if (NULL == node) {
        node = bender_malloc(sizeof(struct BenderXfbBucketNode));
        if (NULL == node) return;
        node->owner = owner;
        node->data = NULL;
        node->count = 0;
        node->cap = 0;
        node->next = ss->xfb_buckets[slot];
        ss->xfb_buckets[slot] = node;
    }
    if (node->count == node->cap) {
        size_t ncap = node->cap ? node->cap * 2 : 8;
        Bender *ndata = bender_realloc(node->data, ncap * sizeof(Bender));
        if (NULL == ndata) return;
        node->data = ndata;
        node->cap = ncap;
    }
    node->data[node->count++] = cobj;
}

/* Append unless cobj is already this owner's most recent entry (repeated
 * stores into one container record one edge). */
BENDERGC_PRIVATE void bender_xfb_bucket_append_once(BenderSlabState *ss, uint32_t owner, Bender cobj) {
    if (NULL != ss->xfb_buckets) {
        struct BenderXfbBucketNode *node = ss->xfb_buckets[owner % BENDER_XFB_NBUCKETS];
        while (NULL != node && node->owner != owner) node = node->next;
        if (NULL != node && node->count > 0 &&
                bender_unwrap_pointer(node->data[node->count - 1]) ==
                bender_unwrap_pointer(cobj)) {
            return;
        }
    }
    bender_xfb_bucket_append(ss, owner, cobj);
}

/* Erlang-parity messaging fix: mark exactly this owner's bucket --
 * O(1) hash lookup (chain length bounded by BENDER_XFB_NBUCKETS'
 * size relative to live owner count) + O(this owner's own entries).
 * No scan of any other owner's data at all; no sort, no rebuild. */
BENDERGC_PRIVATE void bender_xfb_mark_owned(BenderSlabState *ss, uint32_t owner) {
    if (NULL == ss->xfb_buckets) return;
    size_t slot = owner % BENDER_XFB_NBUCKETS;
    struct BenderXfbBucketNode *node = ss->xfb_buckets[slot];
    while (NULL != node && node->owner != owner) node = node->next;
    if (NULL == node) return;
    for (size_t i = 0; i < node->count; i++) {
        bender_mark(node->data[i]);
    }
}

/* Close a scoped collection's trigger accounting for fiber f: clear the
 * nursery and re-snapshot the live block count that this fiber's NEXT minor
 * trigger is scaled by. The two must always move together -- see the
 * gc_minor_blocks comment in bender.h for why the trigger is scaled by this
 * snapshot instead of a block_count read at trigger time. */
BENDERGC_PRIVATE void bender_fiber_minor_reset(BenderFiber *f) {
    if (NULL == f) return;
    f->gc_nursery_bytes = 0;
    f->gc_minor_blocks = bender_vm.block_count;
}

/* A proc minor can reclaim only young blocks belonging to its owner.
 * Mixed pages, old blocks and disabled objects survive regardless of marks. */
BENDERGC_PRIVATE int bender_proc_minor_has_candidates(BenderFiber *f) {
    BENDER_NP_LIST_ENTRY(); for (int kind = 0; kind < 3; kind++) {
        for (BenderGCObject *cur = f->heap_lists[kind]; cur; cur = cur->data.next) {
            if (!(cur->flags & BENDER_MEM_DISABLED) &&
                    !bender_slab_obj_old(cur) &&
                    bender_slab_obj_owner(cur) == f->gc_owner &&
                    BENDER_MEMORY_FIBER != bender_gc_type(cur)) return 1;
        }
    }
    return 0;
}

/* With no reclaimable blocks, reproduce the sweep's maintenance only. */
BENDERGC_PRIVATE void bender_proc_minor_clear_stamps(BenderFiber *f) {
    for (int kind = 0; kind < 3; kind++) {
        for (BenderGCObject *cur = f->heap_lists[kind]; cur; cur = cur->data.next) {
            if (!(cur->flags & BENDER_MEM_DISABLED))
                cur->flags &= ~BENDER_MEM_EPOCH_MASK;
        }
    }
    bender_sweep_drain_pending();
    bender_heap_verify("proc-owned-no-young");
}

/* Scoped-collection marking (gc.h BENDER_GC_SCOPED_*), read once.
 *
 * A scoped collection (fiber minor, strict per-proc collection) sweeps only
 * its owner's lists, but it used to mark only its own fiber, its xfb bucket
 * and a few C roots, with the run and timer queues marked shallowly and the
 * park list and I/O-parked fibers not at all. Any young object of the owner
 * that only another, non-running fiber could reach was freed: a spawner's
 * closure in a queued or sleeping child's frame, a producer's handoff to a
 * consumer that took it and sleeps, and after any major (which empties the
 * buckets and makes every page young) anything a bucket entry had kept
 * (test/suite-gc-queued-fiber-mark.ben).
 *
 * Now a scoped collection marks the full root set of a global minor
 * (bender_mark_roots: the root fiber, every queued, timer-parked and parked
 * fiber deep, roots, the code cache, xfb) before its owner-filtered sweep.
 * That is the same marking BENDER_GC_VERIFY proves complete for young
 * objects in global minors, so every block the sweep frees is unreachable:
 * correct by construction. The cost is O(live) per scoped collection, which
 * the proportional trigger amortizes for nursery-pressure minors
 * (gc_minor_blocks, vm.c maybe_collect). Completion minors are unscaled (one
 * per death), so they are skipped instead (ev.c bender_loop1): the dead
 * fiber's lists move to the global lists and its nursery counts as global
 * young (bender_fiber_gc_retire_lists).
 *
 * BENDER_GC_SCOPED_MODE=global makes every scoped collection a global minor
 * instead. BENDER_GC_SCOPED_FULLROOTS=0 restores the old narrow marking and
 * the completion minor. */
static volatile int bender_gc_scoped_mode_slot = -1;
int bender_gc_scoped_mode(void) {
    int v = bender_gc_scoped_mode_slot;
    if (v < 0) {
        const char *off = getenv("BENDER_GC_SCOPED_FULLROOTS");
        const char *mode = getenv("BENDER_GC_SCOPED_MODE");
        if (NULL != off && 0 == strcmp(off, "0")) v = BENDER_GC_SCOPED_NARROW;
        else if (NULL != mode && 0 == strcmp(mode, "global")) v = BENDER_GC_SCOPED_GLOBAL;
        else v = BENDER_GC_SCOPED_FULL;
        bender_gc_scoped_mode_slot = v;
    }
    return v;
}

void bender_fiber_gc_retire_lists(BenderFiber *f) {
    /* AI-authored (nursery Step 1): hand the young chains over before the
     * small-fiber early return below, or such a fiber would strand them.
     * Step 2: first, so its sync charges the cursor pages' births to the
     * nursery bytes moved below. */
    bender_young_handover(f);
    /* Nursery to global young: O(1), for every death. */
    bender_vm.gc_young_bytes += f->gc_nursery_bytes;
    f->gc_nursery_bytes = 0;
    /* The splice walks each list to its tail, touching every block the fiber
     * still lists. For a small fiber (below the P3a attach threshold) that is
     * one cold-cache walk per death for almost nothing to reclaim: the 1M
     * single-VM wave lost ~170 ms to it. Its lists stay on the dead fiber,
     * as on the P3a skip path, and are reclaimed when the fiber object is
     * swept (deinit moves them to the globals) or by a major. A fiber past
     * the threshold pays a walk proportional to what it allocated. */
    if (f->gc_total_bytes < bender_gc_attach_bytes()) return;
    BENDER_NP_LIST_OWNER(f); void **globals[3] = {(void **) &bender_vm.blocks, (void **) &bender_vm.string_blocks,
                         (void **) &bender_vm.weak_blocks};
    for (int k = 0; k < 3; k++) {
        BenderGCObject *fl = (BenderGCObject *) f->heap_lists[k];
        if (NULL == fl) continue;
        BenderGCObject *tail = fl;
        while (NULL != tail->data.next) tail = tail->data.next;
        tail->data.next = (BenderGCObject *) *globals[k];
        *globals[k] = (void *) fl;
        f->heap_lists[k] = NULL;
    }
}

void bender_collect_fiber_minor(BenderFiber *f) {
    BenderSlabState *ss;
    if (bender_vm.gc_suspend || bender_vm.gc_active) { BN_INVALIDATE(); return; }
    /* AI-authored (G1 Step 5.4, 5.5, design 3.2 and 5.1): the log is
     * incomplete, a minor holding it never finished, or (generational) the
     * old generation outgrew its pacing limit: this collection runs as a
     * major. */
    ss = (BenderSlabState *) bender_vm.slab_state;
    if (bender_gen_minor_due() || (NULL != ss && ss->gen_on && bender_gc_promotion_due())) {
        bender_fiber_minor_last_kind = 0;
        bender_collect();
        bender_fiber_minor_reset(f);
        return;
    }
    bender_gen_verify_invariant("fiber-minor-start"); /* AI-authored (G1 Step 5): V1 */
    if (BENDER_GC_SCOPED_GLOBAL == bender_gc_scoped_mode()) {
        bender_fiber_minor_last_kind = 0;
        bender_collect_minor();
        bender_fiber_minor_reset(f);
        return;
    }
    int fullroots = (BENDER_GC_SCOPED_FULL == bender_gc_scoped_mode());
    /* Fallbacks delegate to the global minor; count only actual scopes. */
    if (NULL == f || 0 == f->gc_owner) {
        /* D1 (plain-fiber form): the global minor never clears the
         * caller's gc_nursery_bytes. */
        bender_fiber_minor_last_kind = 0;
        bender_collect_minor();
        bender_fiber_minor_reset(f);
        return;
    }
    ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL != ss && ss->xfb_stuck) {
        bender_fiber_minor_last_kind = 0;
        bender_collect_minor();
        bender_fiber_minor_reset(f);
        return;
    }
    /* No free decision can depend on tracing when the scoped sweep has no
     * eligible objects. Leave epochs, visit cycles and incoming edges alone;
     * any later collection that can reclaim objects performs its full mark. */
    if (NULL != f->proc && !bender_proc_minor_has_candidates(f)) {
        bender_fiber_minor_last_kind = 1;
        bender_proc_minor_clear_stamps(f); BN_INVALIDATE();
        bender_fiber_minor_reset(f);
        return;
    }
    bender_fiber_minor_last_kind = 2;
    /* AI-authored: fallbacks above enter their own guarded collector. */
    bender_vm.gc_signal_boundary = bender_vm.signal_buf;
    BENDER_NP_LIST_ENTRY(); bender_vm.gc_active++; BN_BEGIN();
    BENDER_GC_WORK_TICK(work_gc_fiber_minor);
    size_t stamp_seg = bender_stamp_log_begin();
    bender_gc_epoch_next();
    depth = BENDER_RECURSION_GUARD;
    bender_vm.gc_mark_phase = 1;
    bender_vm.gc_minor_phase = 1;
    /* Phase 1 census removal: a fiber minor marks its OWN world plus
     * the cross-fiber remember set — NOT every registered fiber (the
     * old loop was O(N fibers x stack) per minor) and NOT the root
     * env (the 100k-spawn profile showed mark_roots as the quadratic
     * term: each child's minor walked the root env, which the
     * workload's own bookkeeping fills with N proc handles).
     * Soundness: only f's lists are swept, so foreign blocks survive
     * unmarked; foreign references INTO this heap — including any
     * root env entry — went through the write barrier and are
     * recorded in xfb, marked here; a stuck remember set already
     * degraded to a global minor above. Registered fibers prune
     * synchronously at deinit (census_remove), so no dangling
     * registry reads.
     * That soundness argument was wrong: fiber frames and stacks are not
     * barriered. With BENDER_GC_SCOPED_FULL (the default) the full root set
     * is marked here; see bender_gc_scoped_mode. */
    bender_gc_minor_pruned = 0;
    size_t deferred_base = bender_vm.root_count;
    /* AI-authored (G1 Step 5.4): a full-root plain-fiber minor is
     * generational; proc and strict fibers trace fully (design 4.1). */
    int gen = bender_gen_minor_begin(fullroots && NULL == f->proc && !f->heap_strict);
    if (fullroots) bender_mark_roots();
    bender_mark_fiber(f);
#ifdef BENDER_EV
    /* Pending routed spawns are C-owned, not on the producer stack. Mark
     * only this bounded graph; scanning every C root here revisits unrelated
     * fibers/process graphs on each actor completion and destroys scaling. */
    bender_proc_spawn_batch_mark();
    /* Code-cache funcdefs are NOT marked here: their pages are pinned
     * shared at pin/install time (bender_gc_pin_funcdef_shared), so this
     * owner-filtered sweep cannot free them; global collections mark the
     * tables. */
#endif
    /* C-side VM roots: containers mutated by C code WITHOUT the bender
     * write barrier — the roots-free design's explicit pin set. The
     * profile table (PGO auto-collect runs it in every AOT binary)
     * holds function keys allocated young on whatever fiber was
     * running; unmarked, a child minor sweeps them and deinit's
     * profile_dump walks freed keys (the AOT teardown SEGV,
     * faulting in bender_profile_rows at 0x11). top_dyns is the same
     * class. Both are small; child minors are rare. */
    if (bender_vm.top_dyns) {
        bender_mark(bender_wrap_table(bender_vm.top_dyns));
    }
    if (bender_vm.profile_table) {
        bender_mark(bender_wrap_table(bender_vm.profile_table));
    }
    /* AI-authored Tier-A authority root: the VM-owned table and its original
     * FUNCTION/FuncDef graph must survive owner-filtered scoped sweeps even
     * when NARROW marking omits the general root array. No page promotion. */
    if (bender_vm.native_leaf_originals) {
        bender_mark(bender_wrap_table(bender_vm.native_leaf_originals));
    }
    /* B7.1 named proc registry: third member of the same pin set. A
     * proc/register that ran on some fiber stored a proc handle into
     * this table without a write barrier, so a LATER actor's own minor
     * would otherwise sweep that handle (the registry entry then holds
     * a freed proc). Marked here exactly as top_dyns is. */
    if (bender_vm.proc_registry) {
        bender_mark(bender_wrap_table(bender_vm.proc_registry));
    }
    /* Event-loop C roots: the spawn task queue and the timeout queue
     * are naked C arrays that hold queued wakeups — task fibers and
     * resume values — allocated young on ANY fiber's heap (a channel
     * claim schedules the parked reader with a value born mid-push;
     * the loop schedules freshly spawned fibers before their parent
     * ever references them). A fiber-scoped minor that skips them can
     * sweep another fiber's queued wakeup: the drain then pops a
     * swept task, the expected_sched_id check drops it silently, and
     * the loop parks in poll forever with an empty spawn queue (the
     * bulk proc fan-in lost-wakeup). bender_ev_mark is the same root
     * set every full collect applies.
     *
     * CORRECTED (Erlang-parity messaging fix, see proc-lanes.md): the
     * "bounded by live queued work, so cheap here" claim above was
     * WRONG -- confirmed via live lldb backtraces. A queued fiber
     * (e.g. a driver script parked on ev/sleep mid spawn-burst) can
     * have an arbitrarily large live stack, and bender_ev_mark's full
     * bender_mark_fiber on every queued fiber walks that whole stack
     * on EVERY actor's own per-actor minor: O(N) per minor x N actors
     * = O(N^2), the exact cause of the bench/agents.ben wall. This
     * scoped collector only needs to keep a queued fiber's OWN block
     * from being swept if it happens to live on THIS heap, not to
     * prove its full reachability (that is whichever collection
     * actually owns and sweeps it) -- use the shallow variant.
     *
     * ORDER: the shallow mark runs after bender_xfb_mark_owned below, as
     * the last marking step. It sets the same epoch stamp that
     * bender_mark_fiber's early-out tests, so a deep mark after it skips
     * the stamped fiber's frames: a queued proc reached only through this
     * owner's bucket (lane registry -> proc -> fiber) then lost the young
     * closure the dispatcher had just unmarshalled for it (a :spawn-batch
     * use-after-free; test/suite-gc-shallow-mark-order.ben). */
    /* Erlang-parity messaging fix, part 3 (final form: true owner-
     * bucketing, see docs/internals/proc-lanes.md): bender_xfb_mark_owned
     * marks only this owner's bucket (O(1) hash lookup + O(this
     * owner's own entries)) instead of linearly scanning every xfb
     * entry on every single actor's own minor. Safety argument: an
     * entry's owner (fixed at insert time) can only ever degrade to
     * mixed/0, which makes it immune to any single-owner's scoped
     * sweep regardless of marking, so there is no premature-free
     * risk from bucketing by it. */
    bender_xfb_mark_owned(ss, f->gc_owner);
#ifdef BENDER_EV
    /* AI-authored: drain the deferred roots BEFORE the shallow event-loop
     * mark. bender_ev_mark_shallow stamps the epoch that
     * bender_mark_fiber's early-out tests, so a fiber that is both queued
     * and sitting in the deferred array would skip its frames if the
     * shallow mark ran first. Drain, shallow-mark, then drain again for
     * anything the shallow mark itself deferred. */
    if (!fullroots) {
        bender_mark_drain_deferred(deferred_base);
        bender_ev_mark_shallow();
    }
#endif
    /* AI-authored: the steps after bender_mark_roots (the fiber, the pin
     * set, this owner's xfb bucket -- whose entries can be dead containers
     * holding deep young graphs) defer values past the mark depth too. */
    bender_mark_drain_deferred(deferred_base);
    bender_vm.gc_mark_phase = 0;
    /* Full-root marking is a global minor's marking, so the same verifier
     * applies before the owner-filtered sweep. */
    if (!bender_gen_minor_verify() && fullroots && BENDER_GC_VERIFY_ON()) {
        if (bender_gc_verify_minor()) {
            fprintf(stderr, "gc-verify: scoped minor mark incomplete, aborting\n");
            abort();
        }
    }
    /* Erlang-parity messaging fix (docs/internals/proc-lanes.md): the
     * real O(n^2) root cause, confirmed by direct code inspection (no
     * profiling ambiguity) -- bender_sweep_heaps_owned's wide path
     * (bender_sweep_fiber_owned -> bender_sweep_kind with walk_fibers=1)
     * loops over EVERY registered fiber in the global census on
     * EVERY call. bender_collect_fiber_minor is called once per actor
     * per minor, so a plain proc/spawn burst of N actors pays O(N)
     * census walk x N actors' own minors = O(N^2). This is the gap
     * P3.5c ("the linearizer", a5d9168e) left behind: it only
     * extended owner-attribution + narrow O(own) sweep
     * (bender_sweep_proc_owned, vm.c:122's heap_strict check) to
     * STRICT/isolated procs; plain (non-strict) procs were
     * deliberately left on the wide path ("no scale win claimed",
     * a739009e). A plain proc's fiber still has f->proc set (proc.c's
     * cfun_proc_spawn_impl sets it unconditionally), so route ANY
     * proc fiber -- strict or plain -- to the already-proven-safe
     * narrow sweep. Marking above is UNCHANGED (still the full
     * xfb/ev_mark/profile_table C-roots walk, still correct and
     * necessary for a plain proc's genuine cross-heap sharing); only
     * the SWEEP's redundant wide census walk is narrowed. Fibers with
     * no proc (raw tasklets, boot/image-generation's own fibers) keep
     * the wide path exactly as before -- that is the documented
     * "crashes boot image generation deterministically" risk
     * (a739009e), which this change does not touch. */
    BN_VERIFY(f, 1); BN_END();
    bender_gc_minor_sweep_begin(f->gc_owner);
    /* AI-authored (nursery Step 1): the young sweep runs BEFORE the list
     * sweep; its promoted survivors carry their stamps into it. */
#ifndef BENDER_YOUNG_TEST_SWEEP_LATE
    bender_young_sweep_fiber(f);
#endif
    if (NULL != f->proc) {
        bender_sweep_proc_owned(f);
    } else {
        bender_sweep_heaps_owned(f);
    }
    bender_gc_minor_sweep_end();
    bender_gen_minor_end(gen, stamp_seg);
    bender_stamp_log_end(stamp_seg);
#ifdef BENDER_YOUNG_TEST_SWEEP_LATE
    /* Mutant: the young sweep runs after the stamps are gone. */
    bender_vm.gc_minor_release = 1;
    bender_young_sweep_fiber(f);
    bender_vm.gc_minor_release = 0;
#endif
    if (BENDER_ROOT_TRACE_ON()) {
        static long cfmi = 0;
        if (++cfmi <= 12 || 0 == cfmi % 2000)
            fprintf(stderr, "[CFM2] n=%ld fiber=%p owner=%u nurs=%d xfb=%d\n",
                    cfmi, (void *) f, f->gc_owner,
                    (int) f->gc_nursery_bytes, (int) ss->xfb_count);
    }
#ifdef BENDER_GC_COUNT
    g_n_owned++;
#endif
    bender_vm.gc_minor_phase = 0;
    bender_fiber_minor_reset(f);
    bender_gen_verify_unstamped("fiber-minor");
    bender_vm.gc_active--;
}

/* P3.4 selective C roots for per-proc majors: everything mark_roots
 * covers EXCEPT fibers and the spawn queue (foreign stacks are the
 * point of skipping). Mirrors the shared parts (small, stable). */
BENDERGC_PRIVATE void bender_mark_proc_shared(uint32_t owner_id) {
    uint32_t i;
    size_t orig_rootcount = bender_vm.root_count;
    if (bender_vm.top_dyns) {
        bender_mark(bender_wrap_table(bender_vm.top_dyns));
    }
    if (bender_vm.profile_table) {
        bender_mark(bender_wrap_table(bender_vm.profile_table));
    }
    /* B7.1 named proc registry (same pin set as top_dyns; see the
     * long note in bender_mark_roots). */
    if (bender_vm.proc_registry) {
        bender_mark(bender_wrap_table(bender_vm.proc_registry));
    }
    {
        BenderCompiler *comp;
        for (comp = bender_vm.compiler_stack; comp; comp = comp->compiler_next) {
            bender_mark_compiler(comp);
        }
    }
    for (i = 0; i < orig_rootcount; i++)
        bender_mark(bender_vm.roots[i]);
#ifdef BENDER_EV
    bender_proc_parked_mark();
#endif
    for (i = 0; i < bender_vm.shadow_count; i++)
        bender_mark(bender_vm.shadow_roots[i]);
    /* Remembered cross-owner containers (holes route through here —
     * keep + traverse, never trust). Erlang-parity messaging fix:
     * same bender_xfb_mark_owned indexed lookup as the fiber minor
     * (same O(n^2) risk for a strict-proc spawn burst otherwise). */
    {
        BenderSlabState *xss = (BenderSlabState *) bender_vm.slab_state;
        if (NULL != xss) {
            bender_xfb_mark_owned(xss, owner_id);
        }
    }
    bender_gen_minor_mark(); /* AI-authored (G1 Step 5.4): the log's entries */
}

/* P3.4 verify support: does Bender value x point at object o
 * (object-start-exact, same head discipline as the barrier)? */
BENDERGC_PRIVATE int bender_verify_points_at(Bender x, BenderGCObject *o) {
    void *p = NULL;
    switch (bender_type(x)) {
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            return 0;
        case BENDER_ARRAY:
            p = (void *) bender_unwrap_array(x);
            break;
        case BENDER_TUPLE:
            p = (void *) bender_tuple_head(bender_unwrap_tuple(x));
            break;
        case BENDER_TABLE:
            p = (void *) bender_unwrap_table(x);
            break;
        case BENDER_STRUCT:
            p = (void *) bender_struct_head(bender_unwrap_struct(x));
            break;
        case BENDER_BUFFER:
            p = (void *) bender_unwrap_buffer(x);
            break;
        case BENDER_FUNCTION:
            p = (void *) bender_unwrap_function(x);
            break;
        case BENDER_ABSTRACT:
            p = (void *) bender_abstract_gcobject(bender_unwrap_abstract(x));
            break;
        case BENDER_FIBER:
            p = (void *) bender_unwrap_fiber(x);
            break;
        default:
            return 0;
    }
    return p == (void *) o;
}

/* P3.4 verify (BENDER_PROC_VERIFY=1, dev only): audit that no swept
 * candidate is reachable from a foreign stack (struct fields, stack
 * slots, fiber env tables shallow). Candidates were P-owned young
 * unmarked — any hit is a would-be-unsound free: report + abort. */
#define BENDER_PROC_VERIFY_MAXCAND 4096
BENDERGC_PRIVATE void bender_proc_verify(BenderProcess *proc, BenderGCObject **cands, size_t ncand) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t ci, fi;
    if (NULL == ss) return;
    for (fi = 0; fi < ss->fibers_count; fi++) {
        BenderFiber *f = ss->fibers[fi];
        if (f == proc->fiber) continue;
        for (ci = 0; ci < ncand; ci++) {
            int32_t s;
            for (s = 0; s < f->stacktop; s++) {
                if (bender_verify_points_at(f->data[s], cands[ci])) {
                    fprintf(stderr, "proc-verify: foreign stack holds swept candidate %p\n",
                            (void *) cands[ci]);
                    abort();
                }
            }
            if (bender_verify_points_at(f->last_value, cands[ci]) ||
                    bender_verify_points_at(f->in_value, cands[ci]) ||
                    bender_verify_points_at(f->out_payload, cands[ci])) {
                fprintf(stderr, "proc-verify: foreign fiber field holds swept candidate %p\n",
                        (void *) cands[ci]);
                abort();
            }
            if (NULL != f->env) {
                int32_t k;
                for (k = 0; k < f->env->capacity; k++) {
                    BenderKV *kv = &f->env->data[k];
                    if (bender_verify_points_at(kv->key, cands[ci]) ||
                            bender_verify_points_at(kv->value, cands[ci])) {
                        fprintf(stderr, "proc-verify: foreign env holds swept candidate %p\n",
                                (void *) cands[ci]);
                        abort();
                    }
                }
            }
        }
    }
}

/* P3.4 per-proc major: free only the target strict proc's young
 * unmarked blocks (foreign young floats until a global collection).
 * Marking is P-roots (fiber + struct fields + env) plus shared C
 * roots plus the remembered set — foreign FIBER stacks are skipped,
 * which is sound exactly when no P-young is reachable from them:
 * spawn-copy entry (P3.2) + export panics (P3.3 table/array puts +
 * plain-channel gives) + copy sends close every programmatic path;
 * FFI/manual C smuggling stays documented-unsound and is what
 * BENDER_PROC_VERIFY=1 audits for. No aging, no global pressure
 * reset, no weak dropping (minor rules); only the fiber's nursery
 * counter resets. Non-strict, unowned, or dead fibers degrade to a
 * full minor (never unsound, just global). Running fibers collect
 * like fiber minors (instruction-boundary stacks are consistent).
 */
void bender_collect_process(BenderProcess *proc) {
    /* The NULL-proc fallback short-circuits before assigning f. */
    BenderFiber *f = NULL;
    if (bender_vm.gc_suspend || bender_vm.gc_active) { BN_INVALIDATE(); return; }
    /* AI-authored (G1 Step 5.4): an incomplete log makes this a major too;
     * the full trace below would otherwise miss children that only the
     * log keeps alive (gc_gen_old.c). */
    if (bender_gen_minor_due()) {
        if (NULL != proc && NULL != (f = proc->fiber)) bender_fiber_minor_reset(f);
        bender_collect();
        return;
    }
    /* Stuck remember set: cross-fiber stores past BENDER_XFB_MAX go
     * unrecorded, so the narrow per-proc mark+sweep would free young
     * blocks still referenced from old foreign containers (the
     * ~900k-proc / ~225k-per-lane density crash: the next mark walk
     * hashed a reused slot). Degrade to the global minor exactly like
     * bender_collect_fiber_minor already does — a global minor marks
     * every registered fiber, so missing remembered edges are moot. */
    {
        BenderSlabState *dss = (BenderSlabState *) bender_vm.slab_state;
        if (NULL != dss && dss->xfb_stuck) {
            if (NULL != proc && NULL != (f = proc->fiber)) {
                bender_fiber_minor_reset(f);
            }
            bender_collect_minor();
            return;
        }
    }
    if (BENDER_GC_SCOPED_GLOBAL == bender_gc_scoped_mode()) {
        if (NULL != proc && NULL != (f = proc->fiber)) bender_fiber_minor_reset(f);
        bender_collect_minor();
        return;
    }
    if (NULL == proc || NULL == (f = proc->fiber) || 0 == f->gc_owner ||
            !proc->isolated_heap || !bender_fiber_can_resume(f)) {
        /* Phase 1.1 D1: the global minor never clears the caller's
         * nursery counter, so the next VM instruction re-fires this
         * path — an infinite loop of O(world) minors. Clear it here.
         * (A fiber-scoped fallback that pins proc fields is WRONG
         * here: pinning a done proc's channels keeps chan_deinit from
         * running, and its parked readers then wait forever.) */
        bender_collect_minor();
        bender_fiber_minor_reset(f);
        return;
    }
    bender_vm.gc_signal_boundary = bender_vm.signal_buf;
    BENDER_NP_LIST_ENTRY(); bender_vm.gc_active++; BN_BEGIN();
    BENDER_GC_WORK_TICK(work_gc_process_minor);
    size_t stamp_seg = bender_stamp_log_begin();
    bender_gc_epoch_next();
    depth = BENDER_RECURSION_GUARD;
    bender_vm.gc_mark_phase = 1;
    bender_vm.gc_minor_phase = 1;
    /* Full roots by default (bender_gc_scoped_mode): a strict proc's young
     * value can still sit on another fiber's stack (a coroutine it resumed),
     * and fibers are what the narrow shared set skips. */
    bender_gc_minor_pruned = 0;
    size_t deferred_base = bender_vm.root_count;
    bender_gen_minor_begin(0); /* AI-authored (G1 Step 5.4): traces through old objects */
    if (BENDER_GC_SCOPED_FULL == bender_gc_scoped_mode()) bender_mark_roots();
    else bender_mark_proc_shared(f->gc_owner);
    bender_mark_fiber(f);
    if (NULL != f->env) bender_mark(bender_wrap_table(f->env));
#ifdef BENDER_EV
    if (NULL != proc->mbox) bender_mark(bender_wrap_abstract(proc->mbox));
    bender_proc_mailbox_mark(proc);
    if (NULL != proc->sup) bender_mark(bender_wrap_abstract(proc->sup));
#endif
    if (NULL != proc->stash) bender_mark(bender_wrap_array(proc->stash));
    if (NULL != proc->monitors) bender_mark(bender_wrap_array(proc->monitors));
    bender_mark(proc->exit_reason);
    /* AI-authored: bender_mark_proc_shared does not drain, and the marks
     * after either root path can defer values too. */
    bender_mark_drain_deferred(deferred_base);
    bender_vm.gc_mark_phase = 0;
    if (BENDER_PROC_VERIFY_ON()) {
        /* Gather P-owned young unmarked candidates (bounded sample).
         * P3.5b Slice A: candidates live in per-fiber lists too. */
        BenderGCObject *cands[BENDER_PROC_VERIFY_MAXCAND];
        size_t ncand = 0;
        BenderSlabState *pss = (BenderSlabState *) bender_vm.slab_state;
        size_t pnfi = (NULL != pss) ? pss->fibers_count : 0;
        size_t ppass;
        for (ppass = 0; ppass <= pnfi && ncand < BENDER_PROC_VERIFY_MAXCAND; ppass++) {
        BenderGCObject *lists[3];
        if (ppass == pnfi) {
            lists[0] = (BenderGCObject *) bender_vm.blocks;
            lists[1] = (BenderGCObject *) bender_vm.string_blocks;
            lists[2] = (BenderGCObject *) bender_vm.weak_blocks;
        } else {
            BenderFiber *pf = pss->fibers[ppass];
            lists[0] = (BenderGCObject *) pf->heap_lists[0];
            lists[1] = (BenderGCObject *) pf->heap_lists[1];
            lists[2] = (BenderGCObject *) pf->heap_lists[2];
        }
        int li;
        for (li = 0; li < 3; li++) {
            BenderGCObject *cur;
            for (cur = lists[li]; NULL != cur; cur = cur->data.next) {
                if (ncand == BENDER_PROC_VERIFY_MAXCAND) break;
                if (bender_gc_reachable(cur) || (cur->flags & BENDER_MEM_DISABLED)) continue;
                if (bender_slab_obj_old(cur)) continue;
                if (bender_slab_obj_owner(cur) != f->gc_owner) continue;
                cands[ncand++] = cur;
            }
        }
        }
        /* AI-authored (nursery Step 1): unlisted young objects too. */
        bender_young_proc_candidates(f->gc_owner, cands, &ncand, BENDER_PROC_VERIFY_MAXCAND);
        bender_proc_verify(proc, cands, ncand);
    }
    /* P3.5b Slice B: strict process collections sweep O(own) (narrow
     * marking already scoped them; see sweep_proc_owned). */
    BN_VERIFY(f, 2); BN_END();
    bender_gc_minor_sweep_begin(f->gc_owner);
    bender_sweep_proc_owned(f);
    bender_gc_minor_sweep_end();
    bender_stamp_log_end(stamp_seg);
#ifdef BENDER_GC_COUNT
    g_n_proc++;
#endif
    bender_vm.gc_minor_phase = 0;
    bender_fiber_minor_reset(f);
    bender_gen_verify_unstamped("proc-collect");
    bender_vm.gc_active--;
}
