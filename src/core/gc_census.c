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


/* AI-authored module split: the live-fiber census and the per-collection
 * owner queries. The per-owner page-count introspection table, census
 * insertion and swap removal, the scoped-immunity query, the dirty-page touch
 * and the minor reachability gate. Moved verbatim from src/core/gc.c
 * (behavior-preserving refactor); see docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include <unistd.h>
#include "symcache.h"
#include "gc.h"
#include "gc_internal.h"
#include "proc.h"
#include "util.h"
#include "fiber.h"
#include "ev.h"
#include "vector.h"
#include "compile.h"
#include "arena.h"
#include "gc_gen_barrier.h"
#endif

/* Step 1 introspection: per-owner slab page counts. Returns
 * @{ :pages total :unowned n :owned @{id count} } (pure numbers: fiber
 * death can never dangle them). Caller holds the result on the Bender
 * stack (rooted across the table builds below). */
BenderTable *bender_slab_owner_stats(void) {
    BenderSlabState *ss = bender_slab_state();
    /* P3.1: the observer must not perturb — table building below
     * stores interned keys (foreign-owned pages) and would record
     * cross-fiber edges for the introspection itself. The set is
     * append-only and order-free, so truncate to the entry count on
     * the way out (stuck flag untouched: cap pressure is real). */
    size_t xfb_entry = ss->xfb_count;
    BenderTable *out = bender_table(0);
    Bender out_j = bender_wrap_table(out);
    bender_gcroot(out_j);
    BenderTable *owned = bender_table(0);
    Bender owned_j = bender_wrap_table(owned);
    bender_gcroot(owned_j);
    int32_t total = 0;
    int32_t unowned = 0;
    int cls;
    for (cls = 0; cls < BENDER_SLAB_NCLASSES; cls++) {
        BenderSlabPage *p;
        for (p = ss->pages[cls]; NULL != p; p = p->next) {
            total++;
            if (0 == p->owner) {
                unowned++;
            } else {
                Bender k = bender_wrap_integer((int64_t) p->owner);
                Bender cur = bender_table_get(owned, k);
                int32_t n = bender_checktype(cur, BENDER_NIL) ? 0 : bender_unwrap_integer(cur);
                bender_table_put(owned, k, bender_wrap_integer(n + 1));
            }
        }
    }
    bender_table_put(out, bender_ckeywordv("pages"), bender_wrap_integer(total));
    bender_table_put(out, bender_ckeywordv("unowned"), bender_wrap_integer(unowned));
    bender_table_put(out, bender_ckeywordv("owned"), owned_j);
    /* Step 1.2: cross-fiber remembered edges pending (pruned in 1.3). */
    bender_table_put(out, bender_ckeywordv("remembered"),
                    bender_wrap_integer((int64_t) xfb_entry));
    bender_table_put(out, bender_ckeywordv("remember-stuck"),
                    bender_wrap_boolean(ss->xfb_stuck));
    /* P3.1 observer hygiene (see entry): drop this call's self-edges. */
    if (ss->xfb_count > xfb_entry) ss->xfb_count = xfb_entry;
    bender_gcunroot(owned_j);
    bender_gcunroot(out_j);
    return out;
}

/* Step 1.3 census helpers: add is cross-TU (fiber birth sites),
 * remove runs at sweep-free in this TU. */
void bender_census_add(BenderFiber *f) {
    BenderSlabState *ss = bender_slab_state();
    if (ss->fibers_count == ss->fibers_cap) {
        size_t ncap = ss->fibers_cap ? ss->fibers_cap * 2 : 16;
        BenderFiber **nf = bender_malloc(ncap * sizeof(BenderFiber *));
        if (NULL == nf) BENDER_OUT_OF_MEMORY;
        if (NULL != ss->fibers) {
            memcpy(nf, ss->fibers, ss->fibers_count * sizeof(BenderFiber *));
            bender_free(ss->fibers);
        }
        ss->fibers = nf;
        ss->fibers_cap = ncap;
    }
    /* Erlang-parity exit cost: record the fiber's own slot so removal
     * is O(1) (see census_idx in bender.h). */
    f->census_idx = ss->fibers_count;
    ss->fibers[ss->fibers_count++] = f;
}

/* O(1) swap-remove via the fiber's recorded index, with a fail-safe
 * linear-scan fallback. The scan this replaces was O(live fibers) per
 * fiber death, making mass exit of N processes O(N^2) on its own.
 *
 * The index is a HINT, never trusted as truth: it is validated against
 * the array before use, and ANY mismatch (stale index, fiber tracked in
 * a different slab state than the one being swept, never-added fiber)
 * falls back to the original exhaustive scan. Getting this wrong in the
 * unsafe direction would silently drop a LIVE fiber out of the GC root
 * set -- a use-after-free -- so the fallback is mandatory, not
 * defensive clutter. */
BENDERGC_PRIVATE void bender_census_remove(BenderFiber *f) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t i;
    if (NULL == ss) return;
    /* Fast path: the recorded slot must be in range AND actually hold
     * this fiber. Both checks are required -- a fiber censused on
     * another slab state can carry an index that is in-range here but
     * points at a different fiber. */
    if (f->census_idx < ss->fibers_count && ss->fibers[f->census_idx] == f) {
        size_t slot = f->census_idx;
        BenderFiber *moved = ss->fibers[--ss->fibers_count];
        ss->fibers[slot] = moved;
        /* The relocated fiber's own index must follow it, or its later
         * removal takes the slow path (correct, just slower). Skip when
         * f WAS the last element: moved == f, and f is leaving. */
        if (moved != f) moved->census_idx = slot;
        f->census_idx = BENDER_CENSUS_UNTRACKED;
        return;
    }
    for (i = 0; i < ss->fibers_count; i++) {
        if (ss->fibers[i] == f) {
            BenderFiber *moved = ss->fibers[--ss->fibers_count];
            ss->fibers[i] = moved;
            if (moved != f) moved->census_idx = i;
            f->census_idx = BENDER_CENSUS_UNTRACKED;
            return;
        }
    }
}

/* P2 mailbox (proc.c): 1 when no scoped collection (fiber minor, per-proc
 * collect) can free the slab object holding `ptr`: its page is shared
 * (owner 0, which includes mixed and hybrid-shy pages) or old (scoped
 * collections sweep young blocks only). Global collections still free it
 * once it is unreachable, so the holder must keep marking it. Malloc-large
 * objects (no page) answer 0. */
int bender_gc_scoped_immune(void *ptr) {
    BenderSlabPage *page = bender_slab_page_for(ptr);
    if (NULL == page) return 0;
    return page->mixed || 0 == page->owner || page->age >= BENDER_SLAB_OLD_AGE;
}

/* P3.4 bookkeeping touch (see gc.h): old containers go dirty, and
 * nothing else happens. Used by raw table puts for marshal identity
 * maps (never the value graph). */
void bender_gc_touch(void *obj) {
    /* G1 Step 5: an old table that took a raw put is logged once. The
     * header read is safe for the stack-embedded marshal memo (its flags are
     * BENDER_TABLE_FLAG_STACK, never OLD). */
#ifndef BENDER_GEN_TEST_DROP_TOUCH
    bender_gc_gen_barrier_container((BenderGCObject *) obj);
#endif
    BenderSlabPage *page = bender_slab_page_for(obj);
    if (NULL == page) return;
    if (page->age >= BENDER_SLAB_OLD_AGE) page->dirty = 1;
}

/* Minor-mode reachability gate (Phase 2b-iii policy): during a minor
 * collection, skip old, clean, precisely-tracked containers (their young
 * references are covered by the barrier). Everything else is traversed
 * exactly like a major: young objects, large malloc-backed objects
 * (always traversed, few), disabled objects, fibers, abstracts, weak
 * tables (cleared only at majors), and all non-table/array types.
 * Traversing is always safe. Skipping is NOT safe on its own: a young
 * value stored into an old object reachable only through a pruned array
 * is barriered (its page is dirty) but never visited, because this
 * collector has no minor-start scan of dirty pages as roots
 * (docs/internals/gc-generational-minor-skip-design.md section 2.2, the
 * missing scan S). See the gc_old_clean guard below. */
/* AI-authored: 1 only once the minor-start dirty-page root scan (design
 * doc section 2.2, S) exists; until then bender_gc_minor_skip never prunes. */
#ifndef BENDER_GC_DIRTY_PAGE_ROOT_SCAN
#define BENDER_GC_DIRTY_PAGE_ROOT_SCAN 0
#endif
BENDERGC_PRIVATE int bender_gc_minor_skip(BenderGCObject *mem) {
    if (!bender_vm.gc_minor_phase) return 0;
    /* AI-authored: a page turns old with its promotion dirty bit set, the
     * barrier only ever sets it, and only the major reset (which makes every
     * page young) clears it. So an old clean page exists only after a path
     * that ages a page without dirtying it (the nursery-pages cursor drop,
     * which sets gc_old_clean); otherwise nothing can be skipped, and the
     * page lookup below would be spent on every array a minor marks. */
    if (!bender_vm.gc_old_clean) return 0;
#if !BENDER_GC_DIRTY_PAGE_ROOT_SCAN
    /* AI-authored soundness guard. Pruning below is sound only together with
     * the dirty-page root scan S (design doc section 2.2), which does not
     * exist (BENDER_GC_DIRTY_PAGE_ROOT_SCAN is 0). Since minors free dead
     * blocks at once (gc_minor_reclaim.c), a prune that hides a young
     * object is a use-after-free, not a delayed collection. Today
     * gc_old_clean is set only by the BENDER_NURSERY_PAGES cursor drop
     * (gc_alloc.c; nursery pages are off by default), inside a major and
     * before bender_slab_major_reset clears it, so no minor reaches this
     * line. Any new path that sets gc_old_clean where a minor can see it
     * trips this check under BENDER_HEAP_VERIFY / BENDER_GC_VERIFY, and
     * every build declines the prune (traversing is always safe). Implement
     * S, then set BENDER_GC_DIRTY_PAGE_ROOT_SCAN to 1, to enable pruning. */
    if (bender_heap_verify_on() || NULL != getenv("BENDER_GC_VERIFY")) {
        BENDER_EXIT("gc: bender_gc_minor_skip reached with gc_old_clean set, "
                    "but pruning needs the dirty-page root scan (S), which "
                    "does not exist; see gc-generational-minor-skip-design.md 2.2");
    }
    return 0;
#endif
#if BENDER_NURSERY_COUNT
    /* The independent oracle checks FULL tracing, including old containers.
     * This diagnostic-only choice is not a production GC policy change. */
    if (BN_FULL_TRACING_ACTIVE()) return 0;
#endif
    /* While any compilation is active, traverse everything: compilation
     * interleaves symbol/env table traffic (macroexpansion resolves and
     * installs bindings, lint tables churn) with macro-fiber collections
     * in ways that defeat the clean/generation accounting the gate
     * relies on. Compiles are infrequent next to runtime stores, and
     * minors still skip all old sweeping, so this costs little. */
    if (bender_vm.compiler_stack) return 0;
    int32_t flags = mem->flags;
    if (flags & BENDER_MEM_DISABLED) return 0;
    int32_t type = flags & BENDER_MEM_TYPEBITS;
#if 0 /* TEMPORARY 2b-iii bisect: tables always traverse */
    if (type != BENDER_MEMORY_TABLE && type != BENDER_MEMORY_ARRAY) return 0;
#else
    if (type != BENDER_MEMORY_ARRAY) return 0;
#endif
    BenderSlabPage *page = bender_slab_page_for(mem);
    if (NULL == page) return 0;
    if (page->age < BENDER_SLAB_OLD_AGE) return 0;
    if (page->dirty) return 0;
    bender_gc_minor_pruned++;
    return 1;
}
