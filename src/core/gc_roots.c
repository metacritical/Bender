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


/* AI-authored module split: scratch teardown and the root walk. The scratch
 * allocator's per-block finalizer helper, the whole-scratch free and the
 * allocation-to-scratch lookup, the deferred-value drain that closes a root
 * walk, and bender_mark_roots over the explicit roots, shadow roots, fibers,
 * the proc table and the cross-fiber remembered set. Moved verbatim from
 * src/core/gc.c (behavior-preserving refactor); see
 * docs/internals/gc-module-map.md. */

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
#endif

BENDERGC_PRIVATE void free_one_scratch(BenderScratch *s) {
    if (NULL != s->finalize) {
        s->finalize((char *) s->mem);
    }
    bender_free(s);
}

/* Free all allocated scratch memory */
BENDERGC_PRIVATE void bender_free_all_scratch(void) {
    for (size_t i = 0; i < bender_vm.scratch_len; i++) {
        free_one_scratch(bender_vm.scratch_mem[i]);
    }
    bender_vm.scratch_len = 0;
}

BENDERGC_PRIVATE BenderScratch *bender_mem2scratch(void *mem) {
    BenderScratch *s = (BenderScratch *)mem;
    return s - 1;
}

/* AI-authored: bender_mark defers a value it reaches at depth 0 by pushing
 * it onto the root array (bender_gcroot). Pop and mark everything above
 * `base` (the root count when this collection's marking began). Marking a
 * deferred value can defer more, so loop until the array is back at base.
 * Every collection must call this after its LAST marking step and before
 * its sweep: a deferred value left in the array is unmarked, so the sweep
 * frees it, and the array then holds a dangling root that every later
 * collection marks (test/suite-gc-deep-compile-overflow.ben). */
BENDERGC_PRIVATE void bender_mark_drain_deferred(size_t base) {
    while (base < bender_vm.root_count) {
        Bender x = bender_vm.roots[--bender_vm.root_count];
        bender_mark(x);
    }
}

/* Mark the full root set (Phase 2a explicit roots + 2b-i shadow roots).
 * Shared by major and minor collections; in minors the table/array gate
 * (bender_gc_minor_skip) prunes old-clean subtrees during traversal. */
BENDERGC_PRIVATE void bender_mark_roots(void) {
    uint32_t i;
    size_t orig_rootcount = bender_vm.root_count;
#ifdef BENDER_EV
    bender_ev_mark();
#endif
    if (bender_vm.top_dyns) {
        bender_mark(bender_wrap_table(bender_vm.top_dyns));
    }
    if (bender_vm.profile_table) {
        bender_mark(bender_wrap_table(bender_vm.profile_table));
    }
    /* B7.1 named proc registry: same class as the two above -- a C
     * container mutated without the bender write barrier. Marking it
     * keeps a REGISTERED proc alive (correct: a live registration must
     * keep its process reachable); a completed proc is dropped from
     * the table by the next proc/whereis or proc/register that touches
     * the name, which releases the reference naturally. No gcroot and
     * no extra marking code: an ordinary BenderTable's own marking
     * walks the values (bender_procat_mark covers the proc's children). */
    if (bender_vm.proc_registry) {
        bender_mark(bender_wrap_table(bender_vm.proc_registry));
    }
    if (bender_vm.root_fiber != NULL) { /* Can be NULL if bender_collect called outside of interpreter loop */
        bender_mark_fiber(bender_vm.root_fiber);
    }
#ifdef BENDER_EV
    /* Per-lane code cache tables (proc.c). Global collections only: scoped
     * sweeps cannot free the graphs (pinned shared, see
     * bender_gc_pin_funcdef_shared). */
    bender_proc_code_cache_mark();
#endif
    /* Mark values held in C structs by live compilations (Phase 2a). */
    for (BenderCompiler *comp = bender_vm.compiler_stack; comp; comp = comp->compiler_next) {
        bender_mark_compiler(comp);
    }
    for (i = 0; i < orig_rootcount; i++)
        bender_mark(bender_vm.roots[i]);
#ifdef BENDER_EV
    /* P2 park list: procs parked in recv (in place of their gcroots). */
    bender_proc_parked_mark();
#endif
    /* Scoped shadow roots (Phase 2b-i): everything pushed is live. */
    for (i = 0; i < bender_vm.shadow_count; i++)
        bender_mark(bender_vm.shadow_roots[i]);
    /* Step 1.2 cross-fiber remembered set: recorded containers stay
     * live (pruned in 1.3). Minors only. A major traces every edge
     * from the real roots and resets the set afterwards (gc_trim.c), so
     * marking it here would only resurrect containers that died since
     * their store was recorded. AI-authored fix: a terminal fiber's
     * resume input stayed alive through `gccollect` via a dead table
     * recorded here (table -> array -> input), so a weak-keyed entry
     * for it survived the major (test/suite-native-fiber.ben test 17). */
    if (bender_vm.gc_minor_phase) {
        BenderSlabState *xss = (BenderSlabState *) bender_vm.slab_state;
        if (NULL != xss) {
            size_t xi;
            for (xi = 0; xi < xss->xfb_count; xi++)
                bender_mark(xss->xfb[xi]);
        }
    }
    /* AI-authored (G1 Step 5.4): the remembered log and the old C-root
     * containers (gc_gen_old.c); partial collections only. */
    bender_gen_minor_mark();
    bender_mark_drain_deferred(orig_rootcount); BN_ROOT_DRAIN(); BN_MARK_END();
}
