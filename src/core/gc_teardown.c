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


/* AI-authored module split: roots and teardown. The root array and its
 * identity comparison, the scoped shadow roots, unrooting, the census splice
 * that flattens the per-fiber heap lists before a full walk, the
 * process-exit finalizer paths, bender_clear_memory and its implementation,
 * and the GC suspend primitives. Moved verbatim from src/core/gc.c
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
#endif

/* Add a root value to the GC. This prevents the GC from removing a value
 * and all of its children. If gcroot is called on a value n times, unroot
 * must also be called n times to remove it as a gc root. */
void bender_gcroot(Bender root) {
#ifdef BENDER_ASAN_UAF_TRACE
    if (bender_checktype(root, BENDER_FIBER)) {
        BenderFiber *rf = bender_unwrap_fiber(root);
        extern int __asan_address_is_poisoned(void const volatile *addr);
        extern int backtrace(void **, int);
        extern void backtrace_symbols_fd(void *const *, int, int);
        int poisoned = __asan_address_is_poisoned(rf);
        int quarantined = 0;
        if (poisoned || quarantined) {
            char bbuf[128];
            int bl = snprintf(bbuf, sizeof bbuf,
                    "[gcroot-dead] fiber=%p poisoned=%d quarantined=%d "
                    "status=%d\n", (void *) rf, poisoned, quarantined,
                    (int) bender_fiber_status(rf));
            write(2, bbuf, (size_t) bl);
            void *bt[16];
            int bn = backtrace(bt, 16);
            backtrace_symbols_fd(bt, bn, 2);
        }
    }
#endif
    size_t newcount = bender_vm.root_count + 1;
    if (newcount > bender_vm.root_capacity) {
        size_t newcap = 2 * newcount;
        bender_vm.roots = bender_realloc(bender_vm.roots, sizeof(Bender) * newcap);
        if (NULL == bender_vm.roots) {
            BENDER_OUT_OF_MEMORY;
        }
        bender_vm.root_capacity = newcap;
    }
    bender_vm.roots[bender_vm.root_count] = root;
    bender_vm.root_count = newcount;
}

/* Identity equality for GC purposes */
BENDERGC_PRIVATE int bender_gc_idequals(Bender lhs, Bender rhs) {
    if (bender_type(lhs) != bender_type(rhs))
        return 0;
    switch (bender_type(lhs)) {
        case BENDER_BOOLEAN:
        case BENDER_NIL:
        case BENDER_NUMBER:
            /* These values don't really matter to the gc so returning 1 all the time is fine. */
            return 1;
        default:
            return bender_unwrap_pointer(lhs) == bender_unwrap_pointer(rhs);
    }
}

/* Scoped shadow roots for generated/C code (Phase 2b-i). Strictly LIFO:
 * snapshot with mark, discard with pop_to. Growth uses raw realloc so a
 * push itself can never trigger the collection it protects against. */
void bender_gcshadow_push(Bender x) {
    size_t newcount = bender_vm.shadow_count + 1;
    if (newcount > bender_vm.shadow_capacity) {
        size_t newcap = 2 * newcount;
        if (newcap < 8) newcap = 8;
        bender_vm.shadow_roots = bender_realloc(bender_vm.shadow_roots, sizeof(Bender) * newcap);
        if (NULL == bender_vm.shadow_roots) {
            BENDER_OUT_OF_MEMORY;
        }
        bender_vm.shadow_capacity = newcap;
    }
    bender_vm.shadow_roots[bender_vm.shadow_count] = x;
    bender_vm.shadow_count = newcount;
}

size_t bender_gcshadow_mark(void) {
    return bender_vm.shadow_count;
}

void bender_gcshadow_pop_to(size_t mark) {
    if (mark > bender_vm.shadow_count) {
        bender_panicf("gcshadow mark %d beyond stack top %d", (int) mark, (int) bender_vm.shadow_count);
    }
    bender_vm.shadow_count = mark;
}

/* Remove a root value from the GC. This allows the gc to potentially reclaim
 * a value and all its children. */
int bender_gcunroot(Bender root) {
    /* Search from top to bottom as access is most likely LIFO */
    for (Bender *v = bender_vm.roots + bender_vm.root_count; v > bender_vm.roots;) {
        v--;
        if (bender_gc_idequals(root, *v)) {
            *v = bender_vm.roots[--bender_vm.root_count];
            return 1;
        }
    }
    return 0;
}

/* Remove a root value from the GC. This sets the effective reference count to 0. */
int bender_gcunrootall(Bender root) {
    int ret = 0;
    /* Search from top to bottom as access is most likely LIFO */
    for (Bender *v = bender_vm.roots + bender_vm.root_count; v > bender_vm.roots;) {
        v--;
        if (bender_gc_idequals(root, *v)) {
            *v = bender_vm.roots[--bender_vm.root_count];
            ret = 1;
        }
    }
    return ret;
}

/* P3.5b Slice A: move every census fiber's heap lists onto the global
 * lists (in census order, each prepended), so one walk per kind visits
 * every block exactly once. */
BENDERGC_PRIVATE void bender_splice_fiber_lists(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL != ss) {
        size_t fi;
        for (fi = 0; fi < ss->fibers_count; fi++) {
            BenderFiber *f = ss->fibers[fi];
            int k;
            for (k = 0; k < 3; k++) {
                BenderGCObject *fl = (BenderGCObject *) f->heap_lists[k];
                if (NULL != fl) {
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
                    f->heap_lists[k] = NULL;
                }
            }
        }
    }
}

/* AI-authored process-exit teardown: run the abstract finalizers of one
 * block list in list order, freeing nothing. Only abstracts have
 * finalizers; every other block's deinit is pure memory release, which
 * the exiting process hands back to the kernel wholesale. */
BENDERGC_PRIVATE void bender_finalize_list_for_exit(BenderGCObject *current) {
    while (NULL != current) {
        BenderGCObject *next = current->data.next;
        if ((current->flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_ABSTRACT)
            bender_deinit_abstract((BenderAbstractHead *) current);
        current = next;
    }
}

/* Same finalizers, same order, as the quarantine drain. */
BENDERGC_PRIVATE void bender_quarantine_finalize_for_exit(void) {
    int kind;
    for (kind = 0; kind < 3; kind++) {
        BenderGCObject *cur = bender_vm.gc_quarantine[kind];
        bender_vm.gc_quarantine[kind] = NULL;
        bender_finalize_list_for_exit(cur);
    }
    bender_vm.gc_quarantine_count = 0;
}

/* Main-heap finalizers in exactly the full teardown's order: that path
 * prepends census fibers' lists in census order (so the walk sees the
 * last fiber's list first) ahead of the global list. Every head is
 * captured before any finalizer runs, as there, so a block a finalizer
 * allocates is not visited on either path. The string heap holds only
 * strings and symbols (no finalizers) and is left alone, as are the
 * slab pages: nothing is unmapped. Lists are detached so no later walk
 * can finalize twice. */
BENDERGC_PRIVATE void bender_heap_finalize_for_exit(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t n = (NULL != ss) ? ss->fibers_count : 0;
    size_t i;
    BenderGCObject *global;
    BenderGCObject **heads = NULL;
    if (n > 0) {
        heads = (BenderGCObject **) bender_malloc(sizeof(BenderGCObject *) * n);
        if (NULL == heads) {
            /* No snapshot space: splice instead (same order). */
            bender_splice_fiber_lists();
            n = 0;
        }
    }
    for (i = 0; i < n; i++) {
        BenderFiber *f = ss->fibers[n - 1 - i];
        heads[i] = (BenderGCObject *) f->heap_lists[0];
        f->heap_lists[0] = NULL;
    }
    global = (BenderGCObject *) bender_vm.blocks;
    bender_vm.blocks = NULL;
    for (i = 0; i < n; i++)
        bender_finalize_list_for_exit(heads[i]);
    bender_finalize_list_for_exit(global);
    bender_free(heads);
}

static void bender_clear_memory_impl(int for_exit);

/* Free all allocated memory */
void bender_clear_memory(void) {
    bender_clear_memory_impl(0);
}

/* AI-authored: the process is about to terminate. Run everything with an
 * observable effect that bender_clear_memory runs (all abstract
 * finalizers, scratch finalizers, the threaded-abstract registry
 * teardown), in the same order, but release no GC memory. Only
 * bender_deinit_for_exit calls this. */
void bender_clear_memory_for_exit(void) {
    bender_clear_memory_impl(1);
}

BENDERGC_PRIVATE void bender_clear_memory_impl(int for_exit) {
    /* Threaded teardowns run inline from here on: the loop is gone,
     * so routed posts would block forever on the dead self-pipe. */
    bender_vm.gc_teardown_inline = 1;
#ifdef BENDER_GC_SWEEP_PAGE_COUNT
    bender_gc_sweep_page_report();
#endif
    /* Drain the lane-homed quarantine (BUG 2 density pinning): run
     * finalizers, poison, and free. These blocks are malloc'd and
     * unlinked from the GC heaps, so plain release is safe. */
    {
        BenderAbstractHead *hq = bender_vm.home_quarantine;
        bender_vm.home_quarantine = NULL;
        while (NULL != hq) {
            BenderAbstractHead *next = (BenderAbstractHead *) hq->gc.data.next;
            if (NULL != hq->type && NULL != hq->type->gc) {
                bender_assert(!hq->type->gc(hq->data, hq->size),
                        "finalizer failed");
            }
            hq->type = NULL;
            bender_free(hq);
            hq = next;
        }
    }
    /* Quarantined blocks are intact but dead: destroy them before the
     * registry teardown walk (their deinit tombstones purge their
     * entries, and freed threaded heads read poisoned under the
     * guards). */
    BENDER_NP_LIST_TEARDOWN(); if (for_exit) bender_quarantine_finalize_for_exit();
    else bender_quarantine_drain();
    /* AI-authored: a fiber freed by a quarantine drain (a major's, or the one
     * just above) parks its heap lists in sweep_pending, which only the next
     * sweep splices into the globals. With no later collection those
     * objects were never finalized or freed here (test-fast-exit: 16 MB of
     * live arrays leaked once fewer minors ran). Splice them now. */
    bender_sweep_drain_pending();
#ifdef BENDER_EV
    BenderKV *items = bender_vm.threaded_abstracts.data;
    for (int32_t i = 0; i < bender_vm.threaded_abstracts.capacity; i++) {
        if (bender_checktype(items[i].key, BENDER_ABSTRACT)) {
            void *abst = bender_unwrap_abstract(items[i].key);
            BenderAbstractHead *head = bender_abstract_head(abst);
            /* Stale entry over a freed (poisoned) abstract: the header
             * is gone (quarantine drain above, an earlier refcount
             * free, or a routed teardown callback). Nil the slot in
             * place so later table probes in this same teardown
             * (bender_deinit_block's tombstone put for another
             * abstract) never bender_equals against the dead key. */
            if (NULL == head->type) {
                items[i].key = bender_wrap_nil();
                items[i].value = bender_wrap_false();
                bender_vm.threaded_abstracts.deleted++;
                bender_vm.threaded_abstracts.count--;
                continue;
            }
            if (head->type->gcperthread) {
                bender_assert(!head->type->gcperthread(head->data, head->size), "per-thread finalizer failed");
            }
            bender_abstract_decref_maybe_free(abst);
            /* Tombstone in place (mirrors bender_sweep): the decref may
             * have freed the header (large-path heads hit real free()),
             * and a lingering key would be compared by any later
             * bender_table_put/remove in the blocks walk below --
             * use-after-free in bender_equals (value.c). Skip if the
             * decref path already tombstoned, so count bookkeeping is
             * not applied twice. */
            if (!bender_checktype(items[i].key, BENDER_NIL)) {
                items[i].key = bender_wrap_nil();
                items[i].value = bender_wrap_false();
                bender_vm.threaded_abstracts.deleted++;
                bender_vm.threaded_abstracts.count--;
            }
        }
    }
#endif
    if (for_exit) {
        bender_heap_finalize_for_exit();
        bender_free_all_scratch();
        bender_free(bender_vm.scratch_mem);
        bender_gc_weak_registry_free();
        return;
    }
    /* P3.5b Slice A: drain per-fiber lists into the globals first
     * (fibers freed below then find empty lists, so the death
     * migration no-ops; no double-visit). */
    bender_splice_fiber_lists();
    bender_gen_splice_for_teardown(); /* AI-authored (G1 Step 5.4): old lists last */
    BenderGCObject *current = bender_vm.blocks;
    while (NULL != current) {
        bender_deinit_block(current);
        BenderGCObject *next = current->data.next;
        bender_gc_release(current);
        current = next;
    }
    bender_vm.blocks = NULL;
    current = bender_vm.string_blocks;
    while (NULL != current) {
        bender_deinit_block(current);
        BenderGCObject *next = current->data.next;
        bender_gc_release(current);
        current = next;
    }
    bender_vm.string_blocks = NULL;
    /* AI-authored: the splice also gathered weak arrays and tables. Their
     * headers may be slab-backed, but their backing storage still needs
     * deinit before the pages go away. Keep this after the main-list walk
     * so abstract finalizers run before weak storage is freed. No weak
     * referent filtering is needed when the entire VM is being destroyed. */
    current = bender_vm.weak_blocks;
    while (NULL != current) {
        bender_deinit_block(current);
        BenderGCObject *next = current->data.next;
        bender_gc_release(current);
        current = next;
    }
    bender_vm.weak_blocks = NULL;
    /* AI-authored (nursery Step 1): free the separate storage of young arrays
     * (the only resource a young object owns); dead young objects are never
     * walked otherwise. Fibers freed above handed their chains to the orphans. */
    bender_young_teardown();
    /* With no live objects left, drop the slab pages themselves (frees
     * directory + freelists with them; fresh pages on next use). */
    bender_slab_free_pages();
    bender_vm.gc_major_live_blocks = 0;
    bender_free_all_scratch();
    bender_free(bender_vm.scratch_mem);
    bender_gc_weak_registry_free();
}

/* Primitives for suspending GC. */
int bender_gclock(void) {
    return bender_vm.gc_suspend++;
}
void bender_gcunlock(int handle) {
    bender_vm.gc_suspend = handle;
}
