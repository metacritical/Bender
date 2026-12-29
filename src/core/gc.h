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

#ifndef BENDER_GC_H
#define BENDER_GC_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

/* Slab size classes (ceiling byte sizes): BENDER_SLAB_NCLASSES lives in
 * gc_slab_classes.h, shared with the nursery-pages metadata. The per-fiber
 * nursery cursor array in BenderFiber is sized by a literal. */
#ifndef BENDER_AMALG
#include "gc_slab_classes.h"
#endif

/* The metadata header associated with an allocated block of memory */
#define bender_gc_header(mem) ((BenderGCObject *)(mem))

/* AI-authored (G1 Step 5, docs/internals/gc-generational-step5-design.md
 * section 1): the memory type takes the low five bits (19 types, largest
 * value 18). Bits 5-7 of the old type byte are GC bits: 0x80 REMEMBERED,
 * 0x40 AGED, 0x20 reserved. bender.h exports the same mask as
 * BENDER_GC_TYPE_MASK. */
#define BENDER_MEM_TYPEBITS 0x1F
/* AI-authored (G1/G2 nursery Step 1): bit 8 marks an object born on a young
 * (unlisted, bump-only) slab page. It was the plain REACHABLE bit, unused since
 * the epoch stamp replaced it; it is set at birth on a young page and cleared
 * when the object is listed at promotion. gc_young.h asserts it is disjoint
 * from every other header bit. */
#define BENDER_MEM_YOUNG 0x100
#define BENDER_MEM_DISABLED 0x200
/* P3.3 strict heaps: set when the owning fiber is strict (spawn-
 * isolated). Slab objects inherit their page's bit (claim-time, so
 * recycled slots agree with the page owner); malloc-large objects
 * take the allocating fiber's flag. Read by the barrier for the
 * export rule; never cleared except by recycle-zero + recompute. */
#define BENDER_MEM_ISOLATED 0x400

#define bender_gc_settype(m, t) ((bender_gc_header(m)->flags |= (BENDER_MEM_TYPEBITS & (t))))
#define bender_gc_type(m) (bender_gc_header(m)->flags & BENDER_MEM_TYPEBITS)

/* The epoch stamp, values 1-15 in bits 11-14. Bit 15 is not part of the
 * mask, so every epoch clear (`flags &= ~BENDER_MEM_EPOCH_MASK`) keeps OLD. */
#define BENDER_MEM_EPOCH_MASK 0x7800
#define BENDER_MEM_EPOCH_SHIFT 11

/* AI-authored (G1 Step 5, design section 1.3). OLD: sticky, set only by
 * tenure, cleared only when the slot is freed or reborn (both write the whole
 * word). REMEMBERED: the object is in the remembered log; implies OLD.
 * AGED: a listed non-old object survived one minor. Nothing sets any of them
 * until generational minors land (Step 5.4). */
#define BENDER_MEM_OLD 0x8000
#define BENDER_MEM_REMEMBERED 0x80
#define BENDER_MEM_AGED 0x40

/* Memory types for the GC. Different from BenderType to include funcenv and funcdef. */
enum BenderMemoryType {
    BENDER_MEMORY_NONE,
    BENDER_MEMORY_STRING,
    BENDER_MEMORY_SYMBOL,
    BENDER_MEMORY_ARRAY,
    BENDER_MEMORY_TUPLE,
    BENDER_MEMORY_TABLE,
    BENDER_MEMORY_STRUCT,
    BENDER_MEMORY_FIBER,
    BENDER_MEMORY_BUFFER,
    BENDER_MEMORY_FUNCTION,
    BENDER_MEMORY_ABSTRACT,
    BENDER_MEMORY_FUNCENV,
    BENDER_MEMORY_FUNCDEF,
    BENDER_MEMORY_THREADED_ABSTRACT,
    /* AI-authored: GC record (docs/internals/records-design.md section 4),
     * reserved; nothing allocates it yet. Must stay before TABLE_WEAKK:
     * `type >= BENDER_MEMORY_TABLE_WEAKK` means "weak" in several places
     * (gc_alloc_fast.h, gc_barrier.c, gc_nursery.h, gc_sweep.c,
     * gc_nursery_census.c). Its value is public as BENDER_RECORD_MEMTYPE. */
    BENDER_MEMORY_RECORD,
    BENDER_MEMORY_TABLE_WEAKK,
    BENDER_MEMORY_TABLE_WEAKV,
    BENDER_MEMORY_TABLE_WEAKKV,
    BENDER_MEMORY_ARRAY_WEAK
};

_Static_assert(BENDER_MEMORY_RECORD == BENDER_RECORD_MEMTYPE,
               "BENDER_RECORD_MEMTYPE (bender.h) must equal BENDER_MEMORY_RECORD");
_Static_assert(BENDER_MEMORY_RECORD < BENDER_MEMORY_TABLE_WEAKK,
               "records are not weak containers");

/* To allocate collectable memory, one must call bender_alloc, initialize the memory,
 * and then call when bender_enablegc when it is initialized and reachable by the gc (on the BENDER stack) */
void *bender_gcalloc(enum BenderMemoryType type, size_t size);

/* Minor (nursery) collection: mark from the full root set with old-clean
 * tables/arrays pruned via the gate, then sweep young dead blocks only.
 * Triggered by nursery pressure (see maybe_collect); explicit collects
 * stay major. */
void bender_collect_minor(void);

/* Step 1.3 per-fiber minor (see implementation for the soundness rule).
 * Falls back to a full minor for unowned fibers and stuck sets. */
void bender_collect_fiber_minor(BenderFiber *f);

/* P3.4 per-proc major (see implementation): frees only the target
 * strict proc's young unmarked (foreign young floats). Falls back to
 * a full minor for non-strict/dead/running fibers. */
struct BenderProcess;
void bender_collect_process(struct BenderProcess *proc);

/* Weak-ref dropping at majors (sweep helper, defined with the slab
 * code so it can walk per-fiber weak lists). */
void bender_sweep_weak_drop(void);

/* Generational write barrier (Phase 2b-iii policy): record an old
 * container that newly references a heap value, so minor collections
 * (which skip clean old tables/arrays) still find the edge. Immediates
 * and young containers need nothing; large/stack objects are always
 * traversed. Call after every store of a Bender value into a heap table,
 * array, or equivalent long-lived container. */
void bender_gc_barrier(void *obj, Bender value);

/* AI-authored (Step 1): typed barrier entries. The container is known to be a
 * GC object of that type, so a store of a young value of the same owner into
 * a young container returns before any page lookup (gc_young_pages.c). The
 * generic entry above is unchanged. */
void bender_gc_barrier_array(BenderArray *array, Bender value);
void bender_gc_barrier_table(BenderTable *table, Bender value);
void bender_gc_barrier_record(void *header, Bender value);
/* AI-authored (G1 Step 5): the typed entry for any other GC header. */
void bender_gc_barrier_object(BenderGCObject *object, Bender value);

/* Release a GC object back to its backing store (Phase 2b-iii): either a
 * slab slot (returned to the class free list) or plain malloc (freed).
 * All whole-object frees must go through here; subsidiary buffers still
 * use bender_free directly. */
void bender_gc_release(BenderGCObject *mem);


/* P3.4 bookkeeping puts (marshal memo, threaded registry): mark an old
 * container dirty without barrier duties (no xfb record, no export
 * panic). Dirty is always safe (over-traversal); the skipped duties
 * would false-panic on transient identity maps holding strict refs. */
void bender_gc_touch(void *obj);

/* Step 1 introspection (process heaps): per-owner slab page counts as
 * @{ :pages total :unowned n :owned @{id count} }. */
BenderTable *bender_slab_owner_stats(void);

/* Step 1.3 live-fiber census for per-fiber minors (append at birth in
 * fiber_alloc/unmarshal, swap-remove at sweep-free). */
void bender_census_add(BenderFiber *f);

/* Debug (BENDER_TRACE_STRICT): dump a copied entry's funcenvs and the
 * slab-page ownership of table upvalues. */
void bender_strict_debug_envs(BenderFunction *copy);

/* Erlang-parity messaging fix: protect a QUEUED (not-yet-resumed) task
 * fiber's own GC block from a narrow, unrelated scoped collection's
 * sweep, WITHOUT deep-walking its stack. A scoped fiber/process minor
 * only sweeps its OWN heap; a foreign queued fiber's stack contents are
 * that fiber's own collection's responsibility, not this one's. Deep-
 * marking it (the full bender_mark_fiber recursion) was confirmed via
 * live lldb backtraces to make every actor's own per-actor minor walk
 * the ENTIRE stack of whatever fiber the event loop has queued (e.g. a
 * driver script parked on ev/sleep mid spawn-burst, with a large live
 * handle array on its stack) -- O(N) per minor x N actors = O(N^2). See
 * docs/internals/proc-lanes.md. Only sets the reachable bit; does not
 * recurse into the fiber's frames/stack/env. */
void bender_gc_mark_fiber_shallow(BenderFiber *fiber);

/* Mark a funcdef pinned only by C state (the P-lanes code cache tables,
 * proc.c). Call only from inside a collection's mark phase. */
void bender_gc_mark_funcdef_root(BenderFuncDef *def);
/* Pin an immutable funcdef graph against every owner-filtered (scoped) sweep
 * by marking its slab pages shared. See gc.c. */
void bender_gc_pin_funcdef_shared(BenderFuncDef *def);
/* Introspection (debug/page-info): 1 and the page's owner/mixed/old bits when
 * obj lives on a slab page, 0 otherwise (malloc-large or foreign). */
int bender_gc_page_info(void *obj, uint32_t *owner, int *mixed, int *old);
/* G1a introspection (debug/arena-stats): this VM's arena and page sources. */
typedef struct {
    int compiled, on, asan_default_off;
    size_t reserve, hw, committed, refused, commit_fail;
    size_t listed_pages, fallback_pages, pool_pages, stack_slots;
    size_t budget_used, budget_cap, os_resident;
    /* G1b: handed-back pages, units returned to the OS (now / cumulative),
     * trimmed units brought back, unit bytes, macOS method. */
    size_t free_pages, trimmed_units, trims, untrims, trim_unit;
    int trim_method;
    /* Parked value stacks copied down at majors, and bytes released. */
    size_t stack_shrinks, stack_shrink_bytes;
    /* 1 MiB value-stack windows: live, ever handed out, in-place growths,
     * bytes given back to the OS. */
    size_t stack_windows, stack_window_allocs, stack_window_grows, stack_window_trimmed;
} BenderGcArenaStats;
void bender_gc_arena_stats(BenderGcArenaStats *out);
/* G1c byte size classes for fiber value stacks. Allocation never collects.
 * The opaque handle is mandatory: no interior-pointer/header guessing. */
Bender *bender_fiber_stack_alloc(int32_t capacity, void **handle);
void bender_fiber_stack_free(Bender *data, void *handle);
void bender_fiber_stack_resize(BenderFiber *fiber, int32_t capacity);

/* Test hook (debug/pin-page): mark obj's slab page shared, exactly as
 * code-cache pinning does for a cached funcdef graph. */
void bender_gc_pin_obj_shared_for_test(void *obj);

/* P2 mailbox: 1 when no scoped (owner-filtered) collection can free the slab
 * object holding ptr -- its page is shared or old. */
int bender_gc_scoped_immune(void *ptr);

/* P0 per-lane GC probe (gmp-scheduler-design.md §16.1). One slot per lane id
 * (0 = main VM, 1..64 workers); each slot is written only by its own lane's
 * thread and read, as an approximate snapshot, by proc/lanes-stats. Zeroed
 * at lanes-start. */
#define BENDER_LANE_PROBE_SLOTS 65
typedef struct BenderLaneProbe {
    /* Completion minors (one per fiber death in bender_loop1), by outcome:
     * nothing = proc fiber with no reclaimable young blocks (list walks
     * only); work = a scoped mark + owner-filtered sweep; global = degraded
     * to a global minor (unowned fiber or stuck remembered set). */
    double cm_nothing, cm_work, cm_global;
    double cm_ns_nothing, cm_ns_work, cm_ns_global;
    /* P3a: deaths of unattached procs, which run no completion minor. */
    double cm_skipped;
    /* Global collections on this lane's VM (fallbacks included). */
    double gminor, gminor_ns, major, major_ns;
    /* Scheduler occupancy (ev.c, proc.c). */
    double procs_spawned;   /* procs created on this VM (cfun_proc_spawn_impl) */
    double procs_done;      /* proc fibers that completed in bender_loop1 */
    double tasks_run;       /* fibers resumed by bender_loop1 */
    double runq_now;        /* spawn-queue depth left after the last pop */
    double runq_max;        /* largest such depth since lanes-start */
    double polls;           /* event polls issued by the scheduler */
    double wakes;           /* fibers made runnable (bender_schedule*) */
    double fair_ticks;      /* fairness polls with tasks still queued */
    /* Allocation-driven scoped collections (vm.c maybe_collect), which the
     * completion-minor and global counters above do not see: fiber minors
     * of proc fibers, fiber minors of non-proc fibers (the lane dispatcher,
     * the root fiber, ev tasks), and strict per-process collects. A scoped
     * minor that degrades to a global minor is counted here AND in gminor.
     * *_max_ns is the longest single collection of that kind. */
    double sm_proc, sm_proc_ns, sm_other, sm_other_ns, sm_max_ns;
    double pc, pc_ns;
    double gminor_max_ns, major_max_ns;
    /* P1: live procs in this VM's lane registry (proc.c). */
    double registered;
    /* P2 mailbox (proc.c): same-VM proc/send deliveries that took a channel
     * lock, that marshal-copied the message, and that shared it uncopied. */
    double mb_locked, mb_marshal, mb_shared;
    /* P2 recv (proc.c): recvs that found a message queued but still yielded
     * to the event loop, and recvs that returned it without yielding. */
    double recv_ready_yields, recv_fast;
    /* P2 runnext (ev.c): wakes put in the run-next slot, previous run-next
     * tasks demoted to the tail, and resumes that inherited a quantum. */
    double handoffs, handoff_demotes, handoff_inherits, handoff_capped;
    /* C inbox :stop window (proc.c bender_inbox_stop*): when the wake began and
     * finished, how many chunks it took, the run-queue depth summed and
     * maxed over those chunks, and when the lane thread exited. */
    double stop_begin_ns, stop_end_ns, stop_steps, stop_runq_sum, stop_runq_max, exit_ns;
    /* GC root-array size after this lane's latest C inbox drain. */
    double gc_roots;
    /* AI-authored: quantum expiries applied in place by the uncontested
     * refill (quantum_refill.c) instead of a park/re-queue/resume. */
    double quantum_refills;
    /* AI-authored automatic quantum (quantum_auto.c): task resumes that
     * started dormant, dormant -> armed transitions, and quantum budget
     * expiries that reached the expiry path (refilled or parked). */
    double quantum_dormant, quantum_arms, quantum_expiries;
} BenderLaneProbe;
extern BenderLaneProbe bender_lane_probes[BENDER_LANE_PROBE_SLOTS];
/* Last bender_collect_fiber_minor outcome on this thread: 0 = global
 * fallback, 1 = nothing to reclaim, 2 = scoped work. */
extern BENDER_THREAD_LOCAL int bender_fiber_minor_last_kind;
uint64_t bender_probe_now_ns(void);
BenderLaneProbe *bender_lane_probe_self(void);
/* maybe_collect's scoped collections, counted and timed in the lane probe. */
void bender_collect_fiber_minor_probed(BenderFiber *f);
/* vm.c: drop the profiler fast-path cache line of a def being freed. */
void bender_profile_def_freed(BenderFuncDef *def);
void bender_collect_process_probed(struct BenderProcess *proc);

/* Scoped-collection marking mode (gc.c bender_gc_scoped_mode), read once:
 * FULL (default) marks a global minor's full root set before the owner-
 * filtered sweep and skips completion minors; GLOBAL
 * (BENDER_GC_SCOPED_MODE=global) runs a global minor instead;
 * NARROW (BENDER_GC_SCOPED_FULLROOTS=0) is the old own-world marking. */
#define BENDER_GC_SCOPED_NARROW 0
#define BENDER_GC_SCOPED_FULL 1
#define BENDER_GC_SCOPED_GLOBAL 2
int bender_gc_scoped_mode(void);
/* A completed fiber that skips its completion minor: count its nursery as
 * global young and, past the attach threshold, move its heap lists to the
 * global lists so global collections reclaim them (O(its lists)). */
void bender_fiber_gc_retire_lists(BenderFiber *f);

/* P3a/P3b lazy per-proc GC attachment (gmp-scheduler-design.md §16).
 * BENDER_GC_LAZY_ATTACH, read once: "0" attaches every proc at birth
 * (behavior before P3), "minor-only" enables only P3a (skip the completion
 * minor of an unattached proc), anything else or unset enables everything.
 * BENDER_GC_ATTACH_BYTES (read once, default one slab page, 4096) is the
 * allocation total at which a proc attaches. */
#define BENDER_GC_LAZY_OFF 0
#define BENDER_GC_LAZY_MINOR_ONLY 1
#define BENDER_GC_LAZY_FULL 2
int bender_gc_lazy_attach_mode(void);
size_t bender_gc_attach_bytes(void);
/* True for a proc fiber that has not attached: lazy attachment is on, the
 * proc is not strict (strict procs attach at birth) and it has allocated
 * less than the attach threshold in total. */
int bender_gc_fiber_unattached(BenderFiber *f);

/* AI-authored (G1 Step 5.4): the head of this VM's old object list (tenured
 * objects other than strings and symbols), for heap scans outside the GC. */
void *bender_gc_old_objects(void);

#endif
