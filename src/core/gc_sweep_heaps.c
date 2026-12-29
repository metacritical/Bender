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


/* AI-authored module split: the heap walks. The weak-drop list walker, the
 * stale-reachable-bit clear, the per-kind sweep driver, the dev-only heap and
 * page-table verifiers with their accounting checks, the parked-fiber drain,
 * the global sweep over all three heaps, and the per-fiber and per-proc owned
 * sweeps. Moved verbatim from src/core/gc.c (behavior-preserving refactor);
 * see docs/internals/gc-module-map.md. */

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
#include "gc_gen_barrier.h"
#endif

void bender_sweep_weak_drop(void) {
    /* Weak-ref dropping runs at majors only. In minors the mark is
     * partial (old heap unscanned), so liveness verdicts would be wrong;
     * weak tables are instead traversed conservatively via the normal
     * mark exemption for weak types, and clearing waits for a major. */
    if (bender_vm.gc_minor_phase) return;
    bender_sweep_weak_drop_list(bender_vm.weak_blocks);
    /* P3.5b Slice A: weak tables now also live in per-fiber lists. */
    {
        BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
        if (NULL != ss) {
            size_t wi;
            for (wi = 0; wi < ss->fibers_count; wi++) {
                BenderFiber *f = ss->fibers[wi];
                bender_sweep_weak_drop_list((BenderGCObject *) f->heap_lists[2]);
            }
        }
    }
}

BENDERGC_PRIVATE void bender_sweep_weak_drop_list(BenderGCObject *current) {
    BenderGCObject *next;
    while (NULL != current) {
        next = current->data.next;
        if ((current->flags & BENDER_MEM_DISABLED) || bender_gc_reachable(current)) {
            /* Check for dead references. The epoch compare replaces the
             * old sticky REACHABLE gate — under the epoch mark no
             * sticky bit is ever set, and the old gate made the entire
             * weak-drop dead code (suite-ev2 count = 100). */
            enum BenderMemoryType type = bender_gc_type(current);
            if (type == BENDER_MEMORY_ARRAY_WEAK) {
                BenderArray *array = (BenderArray *) current;
                for (uint32_t i = 0; i < (uint32_t) array->count; i++) {
                    if (!bender_check_liveref(array->data[i])) {
                        array->data[i] = bender_wrap_nil();
                    }
                }
            } else {
                BenderTable *table = (BenderTable *) current;
                int check_values = (type == BENDER_MEMORY_TABLE_WEAKV) || (type == BENDER_MEMORY_TABLE_WEAKKV);
                int check_keys = (type == BENDER_MEMORY_TABLE_WEAKK) || (type == BENDER_MEMORY_TABLE_WEAKKV);
                BenderKV *end = table->data + table->capacity;
                BenderKV *kvs = table->data;
                while (kvs < end) {
                    int drop = 0;
                    if (check_keys && !bender_check_liveref(kvs->key)) drop = 1;
                    if (check_values && !bender_check_liveref(kvs->value)) drop = 1;
                    if (drop) {
                        /* Inlined from bender_table_remove without search */
                        table->count--;
                        table->deleted++;
                        kvs->key = bender_wrap_nil();
                        kvs->value = bender_wrap_false();
                    }
                    kvs++;
                }
            }
        }
        current = next;
    }
}

/* Sweep all three heaps' blocks (minor-aware). In a minor collection
 * only young dead blocks are freed; old blocks wait for a major.
 * Weak-ref dropping is separate (majors only); the ev threaded section
 * below also runs at majors only.
 * P3.5b Slice A: one heap kind across globals + every census fiber's
 * list (the filing rule guarantees fiber lists hold no fibers, so
 * freeing here never mutates the census mid-walk). Fiber lists sweep
 * before globals; fibers dying in the globals sweep park leftovers
 * for the post-sweep drain (marked survivors float one cycle —
 * sound, never dangling). Same free-set as the globals-only shape. */
/* Clear stale REACHABLE bits across every heap list. Upstream's
 * single-heap sweep guarantees "bits start clear at each cycle"
 * because every sweep clears every survivor. This fork's per-fiber
 * heap lists broke that: a scoped collect (collect_process) marks
 * objects living on OTHER fibers' lists (e.g. a proc abstract born
 * under the parent's attribution) and then sweeps only its own
 * lists, leaving those foreign bits set. Any later mark then
 * early-returns on the stale bit and skips the type's gcmark — so
 * dependents (the proc's mailbox) are never re-marked and the next
 * full sweep frees them while live code still holds the proc. Full
 * collects therefore pre-clear every bit before marking, restoring
 * the invariant explicitly. Cost: one O(heap) pass, same order as
 * the full collect itself. */
BENDERGC_PRIVATE void bender_clear_all_reachable_bits(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderGCObject *cur;
    size_t fi;
    int kind;
    if (NULL != ss) {
        for (fi = 0; fi < ss->fibers_count; fi++) {
            BenderFiber *f = ss->fibers[fi];
            for (kind = 0; kind < 3; kind++) {
                for (cur = f->heap_lists[kind]; NULL != cur; cur = cur->data.next)
                    cur->flags &= ~BENDER_MEM_EPOCH_MASK;
            }
        }
    }
    /* AI-authored (nursery Step 1): unlisted young objects carry stamps too. */
    bender_young_clear_stamps();
    BenderGCObject *globals[3];
    globals[0] = bender_vm.blocks;
    globals[1] = (BenderGCObject *) bender_vm.string_blocks;
    globals[2] = bender_vm.weak_blocks;
    for (kind = 0; kind < 3; kind++) {
        for (cur = globals[kind]; NULL != cur; cur = cur->data.next)
            cur->flags &= ~BENDER_MEM_EPOCH_MASK;
    }
    bender_gen_old_clear_stamps(); /* AI-authored (G1 Step 5.4) */
}

BENDERGC_PRIVATE void bender_sweep_kind(int kind, int is_minor, uint32_t only_owner,
                             int walk_fibers) {
    BenderGCObject **ghead;
    BenderSlabState *ss;
    size_t fi;
    if (kind == 1) {
        ghead = (BenderGCObject **) &bender_vm.string_blocks;
    } else if (kind == 0) {
        ghead = (BenderGCObject **) &bender_vm.blocks;
    } else {
        ghead = (BenderGCObject **) &bender_vm.weak_blocks;
    }
    /* Phase 1 density: the GLOBAL MINOR no longer walks every
     * registered fiber's lists. With 1M procs that loop is the
     * quadratic engine (measured: the second 100k spawns cost 3.2x
     * the first). Each fiber's own minor handles its own pressure;
     * fibers get one final minor at completion (ev.c), so a global
     * minor now sweeps only the globals. Parked-forever fibers keep
     * their young (bounded by their real working set). The FULL
     * collect (bender_sweep) still walks every fiber. */
    ss = (BenderSlabState *) bender_vm.slab_state;
    /* AI-authored (G1 Step 5.4): objects on a live proc or strict fiber's
     * lists are not tenured (design 3.4); the global lists and plain
     * fibers' are. A dead proc's leftovers reach the global lists and may be
     * tenured there unless ISOLATED, which is benign (review item 5). */
    int tenure = bender_gen_sweep_tenure;
    if (NULL != ss && walk_fibers) {
        for (fi = 0; fi < ss->fibers_count; fi++) {
            BenderFiber *f = ss->fibers[fi];
            bender_gen_sweep_tenure = tenure && NULL == f->proc && !f->heap_strict;
            bender_sweep_list((BenderGCObject **) &f->heap_lists[kind],
                             kind, is_minor, only_owner);
        }
    }
    bender_gen_sweep_tenure = tenure;
    bender_sweep_list(ghead, kind, is_minor, only_owner);
}

/* P3.5b Slice A heap verifier (BENDER_HEAP_VERIFY=1, dev only): every
 * listed object counted exactly once across globals + all fiber
 * lists, total == block_count; no cycles (bounded walk); fiber
 * objects only in globals (filing invariant). O(world); runs after
 * sweeps when enabled. */
/* Debug aid for the page table. A table bug is FAIL-SAFE, not corrupting:
 * an absent entry makes the page's objects look old, so they are retained
 * rather than freed-while-live. Correctness tests therefore cannot catch a
 * lost entry -- but the leak is real (live slots are never recycled) and
 * shows up as RSS ratcheting across churn. This audit is the direct check:
 * every page on every class list must be findable through the table, and
 * every occupied slot must resolve back to its own page. Only runs under
 * BENDER_HEAP_VERIFY, so it costs nothing in normal builds. */
BENDERGC_PRIVATE void bender_slab_dir_verify(const char *where) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t listed = 0, c;
    int cls;
    if (NULL == ss) return;
    for (cls = 0; cls < BENDER_SLAB_NCLASSES; cls++) {
        BenderSlabPage *page;
        for (page = ss->pages[cls]; NULL != page; page = page->next) {
            if (BENDER_SLAB_IN_ARENA(ss, page)) {
                /* G1a: an arena page is page-aligned, carries the magic,
                 * resolves to itself by address and is NOT in the
                 * directory (fallback and arena sets are disjoint). */
                if (((uintptr_t) page & ~BENDER_SLAB_PAGE_MASK) != 0 ||
                        page->magic != BENDER_SLAB_MAGIC ||
                        (page->bump > 0 &&
                         bender_slab_page_for(BENDER_SLAB_SLOTS(page)) != page) ||
                        (0 != ss->dir_cap &&
                         bender_slab_dir_lookup(ss, (uintptr_t) page) == page)) {
                    fprintf(stderr, "slab-dir(%s): arena page %p class %d inconsistent\n",
                            where, (void *) page, cls);
                    abort();
                }
                continue;
            }
            listed++;
            if (bender_slab_page_for(BENDER_SLAB_SLOTS(page)) != page && page->bump > 0) {
                fprintf(stderr, "slab-dir(%s): fallback page %p class %d lookup mismatch\n",
                        where, (void *) page, cls);
                abort();
            }
            if (bender_slab_dir_lookup(ss, (uintptr_t) page) != page) {
                fprintf(stderr,
                        "slab-dir(%s): page %p class %d NOT findable\n",
                        where, (void *) page, cls);
                abort();
            }
        }
    }
    listed += ss->young_fallback_pages; /* young and reserve pages are in the table too */
    if (listed != ss->dir_count) {
        fprintf(stderr, "slab-dir(%s): %zu pages listed, %zu table entries\n",
                where, listed, ss->dir_count);
        abort();
    }
    for (c = 0; c < ss->dir_cap; c++) {
        BenderSlabPage *page = ss->dir[c];
        if (NULL == page) continue;
        if (bender_slab_dir_lookup(ss, (uintptr_t) page) != page) {
            fprintf(stderr, "slab-dir(%s): unreachable entry %p\n",
                    where, (void *) page);
            abort();
        }
    }
}

BENDERGC_PRIVATE int bender_heap_verify_on(void) {
    static int verify = -1;
    if (-1 == verify) verify = (NULL != getenv("BENDER_HEAP_VERIFY")) ? 1 : 0;
    return verify;
}

BENDERGC_PRIVATE void bender_slab_count_list(BenderGCObject *cur) {
    for (; NULL != cur; cur = cur->data.next) {
        BenderSlabPage *p = bender_slab_page_for(cur);
        if (NULL != p) p->recount++;
    }
}

BENDERGC_PRIVATE int bender_slab_cursor_ref(BenderSlabPage *p, const char *where, const char *who) {
    if (NULL == p) return 0;
    if (p->magic != BENDER_SLAB_MAGIC || !p->cursor) {
        fprintf(stderr, "slab-live(%s): %s cursor %p magic %x cursor-flag %d\n",
                where, who, (void *) p, (unsigned) p->magic, (int) p->cursor);
        abort();
    }
    return 1;
}

/* G1b (BENDER_HEAP_VERIFY): every page's `live` equals the number of
 * listed objects on it, counted over every list a block can be on at a
 * major's end: the globals, every census fiber's heap_lists (dead but
 * unswept fibers keep theirs, 7d9adcd9), the death-migration chains and the
 * quarantine. Every cursor pointer reaches a flagged page and every flagged
 * page is some cursor. Runs in bender_slab_major_reset, where `dirty` was
 * just cleared on every page; it is borrowed as the recount and left 0. */
BENDERGC_PRIVATE void bender_slab_live_verify(const char *where) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t flagged = 0, refs = 0;
    int k;
    if (NULL == ss) return;
    for (k = 0; k < BENDER_SLAB_NCLASSES; k++)
        for (BenderSlabPage *p = ss->pages[k]; NULL != p; p = p->next) p->recount = 0;
    bender_slab_count_list((BenderGCObject *) bender_vm.blocks);
    bender_slab_count_list((BenderGCObject *) bender_vm.string_blocks);
    bender_slab_count_list((BenderGCObject *) bender_vm.weak_blocks);
    for (k = 0; k < 3; k++) {
        bender_slab_count_list((BenderGCObject *) bender_vm.sweep_pending[k]);
        bender_slab_count_list(bender_vm.gc_quarantine[k]);
    }
    bender_slab_count_list(ss->old_lists[0]); /* AI-authored (G1 Step 5.4) */
    bender_slab_count_list(ss->old_lists[1]);
    for (size_t fi = 0; fi < ss->fibers_count; fi++) {
        BenderFiber *f = ss->fibers[fi];
        for (k = 0; k < 3; k++) bender_slab_count_list((BenderGCObject *) f->heap_lists[k]);
        for (k = 0; k < BENDER_SLAB_NCLASSES; k++)
            {
                BenderSlabPage *cp = bender_young_top_page(f->young_top[k]);
                if (NULL != cp) bender_young_verify_cursor(cp, where);
                refs += bender_slab_cursor_ref(f->nursery_cur_listed[k], where, "fiber-listed");
            }
    }
#if BENDER_NURSERY_PAGES
    /* AI-authored: current[] aliases fiber roots; alternates are additional
     * real roots. Count a current only if its fiber is not in the census.
     * This owner x class x fiber scan is diagnostics-only, never allocation. */ bender_np_unlisted_count_pages(ss);
    for (size_t bi = 0; bi < ss->nursery_pages.owner_capacity; bi++) {
        for (BenderNurseryOwner *r = ss->nursery_pages.owners[bi]; r; r = r->hash_next) {
            for (k = 0; k < BENDER_SLAB_NCLASSES; k++) {
                refs += bender_slab_cursor_ref(r->alternate[k], where, "alternate");
                int rooted = 0;
                for (size_t fi = 0; fi < ss->fibers_count; fi++)
                    if (ss->fibers[fi]->nursery_cur_listed[k] == r->current[k]) rooted = 1;
                if (!rooted) refs += bender_slab_cursor_ref(r->current[k], where, "nursery");
            }
        }
    }
#endif
    for (k = 0; k < BENDER_SLAB_NCLASSES; k++) {
        refs += bender_slab_cursor_ref(ss->cur[k], where, "shared");
        refs += bender_slab_cursor_ref(ss->shy_cur[k], where, "hybrid");
    }
    for (k = 0; k < BENDER_SLAB_NCLASSES; k++) {
        for (BenderSlabPage *p = ss->pages[k]; NULL != p; p = p->next) {
            if ((int32_t) p->recount != p->live) {
                fprintf(stderr, "slab-live(%s): page %p class %d live %d, listed %d\n",
                        where, (void *) p, k, (int) p->live, (int) p->recount);
                abort();
            }
            p->recount = 0;
            if (p->cursor) flagged++;
        }
    }
    if (flagged != refs) {
        fprintf(stderr, "slab-live(%s): %zu pages flagged cursor, %zu cursor pointers\n",
                where, flagged, refs);
        abort();
    }
}

BENDERGC_PRIVATE void bender_heap_verify(const char *where) {
    size_t total = 0;
    size_t kindtot[3] = {0, 0, 0};
    int kind;
    if (!bender_heap_verify_on()) return;
#if BENDER_NURSERY_PAGES
    /* AI-authored: inspect the table itself, including retired listed pages. */
    BenderSlabState *np_ss = bender_vm.slab_state;
    if (np_ss) { BENDER_NP_EXTENT_VERIFY(np_ss, NULL, where); bender_np_unlisted_verify(np_ss, where); }
    if (np_ss) for (size_t i = 0; i < np_ss->nursery_pages.capacity; i++) {
        BenderNurseryPageEntry *e = np_ss->nursery_pages.slots + i;
        BenderSlabPage *p = e->page;
        if (p && (e->owner != p->owner || !p->owner || p->mixed)) {
            fprintf(stderr, "heap-verify(%s): nursery page ownership mismatch page=%p\n",
                    where, (void *)p);
            abort();
        }
    }
#endif
    bender_slab_dir_verify(where);
    bender_stack_pool_verify((BenderSlabState *) bender_vm.slab_state, where);
    for (kind = 0; kind < 3; kind++) {
        BenderGCObject *ghead;
        BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
        size_t fi;
        if (kind == 1) ghead = (BenderGCObject *) bender_vm.string_blocks;
        else if (kind == 0) ghead = (BenderGCObject *) bender_vm.blocks;
        else ghead = (BenderGCObject *) bender_vm.weak_blocks;
        {
            size_t n = 0;
            BenderGCObject *cur;
            for (cur = ghead; NULL != cur; cur = cur->data.next) {
                if (++n > bender_vm.block_count + 1) {
                    fprintf(stderr, "heap-verify(%s): cycle in globals kind %d\n", where, kind);
                    abort();
                }
                if (cur->flags & BENDER_MEM_YOUNG) {
                    fprintf(stderr, "heap-verify(%s): young object on a global list\n", where);
                    abort();
                }
            }
            total += n;
            kindtot[kind] += n;
        }
        if (NULL != ss) {
            for (fi = 0; fi < ss->fibers_count; fi++) {
                BenderFiber *f = ss->fibers[fi];
                BenderGCObject *cur;
                size_t n = 0;
                for (cur = (BenderGCObject *) f->heap_lists[kind]; NULL != cur; cur = cur->data.next) {
                    if (++n > bender_vm.block_count + 1) {
                        fprintf(stderr, "heap-verify(%s): cycle in fiber %p kind %d\n",
                                where, (void *) f, kind);
                        abort();
                    }
                    if (cur->flags & BENDER_MEM_YOUNG) {
                        fprintf(stderr, "heap-verify(%s): young object on a fiber list\n", where);
                        abort();
                    }
                    if (bender_gc_type(cur) == BENDER_MEMORY_FIBER) {
                        fprintf(stderr, "heap-verify(%s): fiber object in per-fiber list\n", where);
                        abort();
                    }
                }
                total += n;
                kindtot[kind] += n;
            }
        }
    }
    /* AI-authored (G1 Step 5.4): old objects count in block_count. */
    {
        BenderSlabState *oss = (BenderSlabState *) bender_vm.slab_state;
        for (kind = 0; NULL != oss && kind < 2; kind++) {
            size_t n = 0;
            for (BenderGCObject *cur = oss->old_lists[kind]; NULL != cur; cur = cur->data.next) {
                if (++n > bender_vm.block_count + 1) {
                    fprintf(stderr, "heap-verify(%s): cycle in old list %d\n", where, kind);
                    abort();
                }
            }
            total += n;
        }
    }
    /* AI-authored (nursery Step 1): young objects count in block_count and
     * are counted here from their page extents. */
    size_t young_total = bender_young_total();
    if (total + young_total + BENDER_NP_UNLISTED_TOTAL() != bender_vm.block_count) {
        fprintf(stderr, "heap-verify(%s): listed %d + young %d != block_count %d (kinds %d %d %d)\n",
                where, (int) total, (int) young_total, (int) bender_vm.block_count,
                (int) kindtot[0], (int) kindtot[1], (int) kindtot[2]);
        abort();
    }
    bender_young_verify(where);
    bender_gen_heap_verify(where); /* AI-authored (G1 Step 5) */
}

/* P3.5b deferred drain: after all lists are walked, splice parked
 * death-migration chains into the globals (each chain walked once
 * for its tail). Parked chains hold marked survivors + old-unmarked
 * floated from dead fibers; both belong in the globals now. */
BENDERGC_PRIVATE void bender_sweep_drain_pending(void) {
    int k;
    for (k = 0; k < 3; k++) {
        BenderGCObject *fl = (BenderGCObject *) bender_vm.sweep_pending[k];
        if (NULL == fl) continue;
        bender_vm.sweep_pending[k] = NULL;
        {
            BenderGCObject *tail = fl;
            while (NULL != tail->data.next)
                tail = tail->data.next;
            if (k == 0) {
                tail->data.next = (BenderGCObject *) bender_vm.blocks;
                bender_vm.blocks = (void *) fl;
            } else if (k == 1) {
                tail->data.next = (BenderGCObject *) bender_vm.string_blocks;
                bender_vm.string_blocks = (void *) fl;
            } else {
                tail->data.next = (BenderGCObject *) bender_vm.weak_blocks;
                bender_vm.weak_blocks = (void *) fl;
            }
        }
    }
}

BENDERGC_PRIVATE void bender_sweep_heaps(int walk_fibers) {
bender_sweep_kind(2, bender_vm.gc_minor_phase, 0, walk_fibers);
    bender_sweep_kind(0, bender_vm.gc_minor_phase, 0, walk_fibers);
    bender_sweep_kind(1, bender_vm.gc_minor_phase, 0, walk_fibers);
    bender_sweep_drain_pending();
    /* AI-authored (G1 Step 5.4): a major sweeps the old lists after every
     * tenure decision and rebuilds the log (gc_gen_old.c). */
    if (walk_fibers) bender_gen_major_sweep();
    bender_heap_verify("global");
}

/* Step 1.3: per-fiber sweep freeing only unmarked young blocks
 * owned by the target (P3.5b Slice B: the target's own three lists
 * only — O(own); globals + foreign lists untouched). Foreign young
 * unmarked blocks float until a global collection; foreign marked
 * blocks were already spared by the mark. All callers pass live
 * fibers (never freed mid-sweep here). */
BENDERGC_PRIVATE void bender_sweep_fiber_owned(BenderFiber *f) {
    /* Erlang-parity messaging fix, fourth mechanism (docs/internals/
     * proc-lanes.md): this wide path (walking the global fiber
     * census on every call -- see bender_sweep_kind's walk_fibers=1)
     * is now UNREACHABLE by design. The P3.5b-era "full narrowing
     * crashes boot image generation deterministically" warning was
     * re-tested directly against the exact historical scenario
     * (build/bender_boot's actual bootstrap image generation, not a
     * proxy) under full narrowing for every fiber, 3/3 runs, and
     * produced a byte-identical bender.c to the wide path every time.
     * All 60 test/suite-*.ben files, dual-target AOT across the
     * messaging-relevant ones, and suite-lanes' 640k-density join
     * (8.02s, matching the historical baseline exactly) also showed
     * zero behavioral difference. The real target workload
     * (bench/agents.ben at N=100000, which the wide path could not
     * even complete) finished cleanly under narrowing. Whatever
     * caused the historical crash was evidently fixed by other work
     * in the time since (this session's own marking-scope and
     * threaded-abstract fixes are plausible candidates, though not
     * confirmed which specific change). Kept as dead code (not
     * deleted) so a future regression can bisect to it quickly if
     * the historical failure mode ever resurfaces; see
     * bender_sweep_proc_owned below for the now-universal narrow
     * path every fiber actually takes. */
    uint32_t owner = f->gc_owner;
    (void) owner;
    bender_sweep_proc_owned(f);
    return;
#if 0
bender_sweep_kind(2, 1, owner, 1);
    bender_sweep_kind(0, 1, owner, 1);
    bender_sweep_kind(1, 1, owner, 1);
    bender_sweep_drain_pending();
    bender_heap_verify("owned");
#endif
}

/* P3.5b Slice B (strict only): O(own) — walk only the target's three
 * lists with the owner filter. Sound exactly where collect_process's
 * narrowed marking is sound (strict isolation: spawn-copy entry +
 * export panics + copy sends; foreign stacks hold no P-young, audited
 * by BENDER_PROC_VERIFY). Marking there is complete (P-roots + shared
 * C roots + remembered set), so unmarked-own is garbage; foreign
 * young in other lists floats until a global collection. Fresh pure
 * pages (spawn/churn steady state) free here; mixed/large slots read
 * owner 0 and float the same way. No fiber objects live here (filing
 * invariant), so the census never mutates mid-walk. */
BENDERGC_PRIVATE void bender_sweep_proc_owned(BenderFiber *f) {
    uint32_t owner = f->gc_owner;
    bender_sweep_list((BenderGCObject **) &f->heap_lists[2], 2, 1, owner);
    bender_sweep_list((BenderGCObject **) &f->heap_lists[0], 0, 1, owner);
    bender_sweep_list((BenderGCObject **) &f->heap_lists[1], 1, 1, owner);
    bender_sweep_drain_pending();
    bender_heap_verify("proc-owned");
}

BENDERGC_PRIVATE void bender_sweep_heaps_owned(BenderFiber *f) {
    bender_sweep_fiber_owned(f);
}
#if BENDER_NURSERY_PAGES
/* AI-authored transient identity index. Keys are never dereferenced until the
 * physical registry has independently established membership exactly once. */
typedef struct {
    BenderNurseryPageEntry *entry;
    size_t physical, count;
    unsigned char *seen;
} BenderNPExtentCheck;

static BenderNPExtentCheck *bender_np_extent_check_find(
        BenderNPExtentCheck *index, size_t capacity, const void *page) {
    uintptr_t key = (uintptr_t) page;
    key ^= key >> 17;
    key *= (uintptr_t) 0xed5ad4bbU;
    key ^= key >> 11;
    size_t i = (size_t) key & (capacity - 1);
    while (index[i].entry && index[i].entry->page != page)
        i = (i + 1) & (capacity - 1);
    return index + i;
}

void bender_np_extent_verify(void *state, BenderNurseryPageEntry *unused, const char *where) {
    BenderSlabState *ss = state;
    (void) unused;
    size_t capacity = 8, tracked = 0;
    for (size_t i = 0; i < ss->nursery_pages.capacity; i++)
        if (ss->nursery_pages.slots[i].page) tracked++;
    if (!tracked) return;
    while (capacity / 2 < tracked) {
        if (capacity > SIZE_MAX / 2) abort();
        capacity *= 2;
    }
    BenderNPExtentCheck *index = bender_calloc(capacity, sizeof(*index));
    for (size_t i = 0; i < ss->nursery_pages.capacity; i++) {
        BenderNurseryPageEntry *e = ss->nursery_pages.slots + i;
        if (!e->page) continue;
        BenderNPExtentCheck *c = bender_np_extent_check_find(index, capacity, e->page);
        if (c->entry) abort();
        c->entry = e;
    }
    for (int k = 0; k < BENDER_SLAB_NCLASSES; k++)
        for (BenderSlabPage *p = ss->pages[k]; p; p = p->next) {
            BenderNPExtentCheck *c = bender_np_extent_check_find(index, capacity, p);
            if (c->entry) c->physical++;
        }
    for (size_t i = 0; i < capacity; i++) {
        BenderNPExtentCheck *c = index + i;
        if (!c->entry) continue;
        if (c->physical != 1) abort();
        BenderNurseryPageEntry *e = c->entry;
        BenderSlabPage *p = e->page;
        size_t slot = bender_slab_classes[p->class_index];
        if (e->extent_start || e->extent_end != (size_t)p->bump || e->extent_end % slot ||
                (e->extent_end && e->extent_slot != slot)) abort();
    }
    for (size_t pass = 0; pass < ss->fibers_count + 3; pass++) {
        for (int kind = 0; kind < 3; kind++) {
            BenderGCObject *m = pass == ss->fibers_count + 2 ? bender_vm.sweep_pending[kind] :
                pass == ss->fibers_count + 1 ? bender_vm.gc_quarantine[kind] :
                pass == ss->fibers_count ? (kind == 0 ? bender_vm.blocks :
                    kind == 1 ? bender_vm.string_blocks : bender_vm.weak_blocks) :
                ss->fibers[pass]->heap_lists[kind];
            for (; m; m = m->data.next) {
                BenderSlabPage *p = bender_slab_page_for(m);
                BenderNPExtentCheck *c = bender_np_extent_check_find(index, capacity, p);
                if (!c->entry) continue;
                BenderNurseryPageEntry *e = c->entry;
#ifndef BENDER_NP_TEST_VERIFY_IGNORE_UNLISTED
                /* B5b: an unlisted page's objects are on no list at all. */
                if (e->lifecycle_unlisted) {
                    fprintf(stderr, "heap-verify(%s): listed object %p on unlisted nursery page %p\n",
                            where, (void *) m, (void *) p);
                    abort();
                }
#endif
                size_t slot = bender_slab_classes[p->class_index];
                size_t off = (size_t)((char *)m - (char *)BENDER_SLAB_SLOTS(p));
                if (off >= e->extent_end || off % slot) abort();
                size_t bit = off / slot;
                if (!c->seen) c->seen = bender_calloc((e->extent_end / slot + 7) / 8, 1);
                if (c->seen[bit / 8] & (1u << (bit % 8))) abort();
                c->seen[bit / 8] |= (unsigned char)(1u << (bit % 8));
                c->count++;
            }
        }
    }
    for (size_t i = 0; i < capacity; i++) {
        BenderNPExtentCheck *c = index + i;
        if (!c->entry) continue;
        BenderSlabPage *p = c->entry->page;
        /* B5b: unlisted occupancy is the extent (bender_np_unlisted_verify). */
        if (c->entry->lifecycle_unlisted) {
#ifndef BENDER_NP_TEST_VERIFY_IGNORE_UNLISTED
            if (c->count || c->entry->extent_count != (size_t)p->live) {
                fprintf(stderr, "heap-verify(%s): unlisted nursery page count mismatch\n", where); abort();
            }
#endif
            bender_free(c->seen);
            continue;
        }
        if (c->count != c->entry->extent_count || c->count != (size_t)p->live) {
            fprintf(stderr, "heap-verify(%s): nursery extent count mismatch\n", where); abort();
        }
        bender_free(c->seen);
    }
    bender_free(index);
}
#endif
