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


/* AI-authored module split: sweeping. Abstract finalizers and the deinit of a
 * block, the liveref check, the per-list sweep with its generational filter,
 * the weak-drop declaration, the quarantine drain and its cap, and
 * bender_sweep. Moved verbatim from src/core/gc.c (behavior-preserving
 * refactor); see docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "native_registry_v2.h"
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

#ifdef BENDER_GC_SWEEP_PAGE_COUNT
/* e1 count build: page queries by the sweep filter, the string heap's free
 * and the drain, and how many of them reached bender_slab_page_for. */
BENDERGC_TLS_DEF(uint64_t, bender_gc_sweep_page_queries, 0);
BENDERGC_TLS_DEF(uint64_t, bender_gc_sweep_page_lookups, 0);

/* With BENDER_GC_SWEEP_PAGE_COUNT=1 in the environment, one line on stderr
 * per VM teardown (before the teardown's own drain). */
BENDERGC_PRIVATE void bender_gc_sweep_page_report(void) {
    if (NULL == getenv("BENDER_GC_SWEEP_PAGE_COUNT")) return;
    fprintf(stderr, "gc-sweep-page cache=%d queries=%llu lookups=%llu\n",
            (int) BENDER_GC_SWEEP_PAGE_CACHE,
            (unsigned long long) bender_gc_sweep_page_queries,
            (unsigned long long) bender_gc_sweep_page_lookups);
}
#endif

/* Run an abstract block's finalizers. Shared by the full deinit below and
 * the process-exit teardown (bender_clear_memory_for_exit), so both paths
 * apply identical single-shot/tombstone semantics. */
BENDERGC_PRIVATE void bender_deinit_abstract(BenderAbstractHead *head) {
    /* Poisoned (type == NULL) means the abstract was already
     * finalized and released by the refcount path: skip both the
     * tombstone and the finalizers, storage drops below. */
    if (NULL == head->type) return;
#ifdef BENDER_EV
    if ((head->gc.flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_THREADED_ABSTRACT) {
        /* D3: tombstone at death. Scoped sweeps free channels
         * between full collects, leaving registry entries whose
         * header is freed memory; the registry's raw-array walks
         * (bender_sweep's unvisited pass, clear_memory's teardown)
         * then read freed headers. bender_table_remove only nils
         * slots in place (no rehash), so iteration stays valid. */
        bender_table_put(&bender_vm.threaded_abstracts,
                        bender_wrap_abstract((void *) head->data),
                        bender_wrap_nil());
    }
    if ((head->gc.flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_THREADED_ABSTRACT) {
        /* Single-shot teardown: the home-routed callback may
         * have torn it down (or been posted and about to);
         * only one path runs the hooks (BUG 2 double-deinit). */
        if (1 != bender_atomic_inc(&head->teardown_started)) return;
    }
#endif
    if (head->type->gcperthread) {
        bender_assert(!head->type->gcperthread(head->data, head->size), "per-thread finalizer failed");
    }
    if (head->type->gc) {
        bender_assert(!head->type->gc(head->data, head->size), "finalizer failed");
    }
}

/* Deinitialize a block of memory */
BENDERGC_PRIVATE void bender_deinit_block(BenderGCObject *mem) {
    /* AI-authored: leave the weak container registry (gc_minor_reclaim.c). */
    if ((mem->flags & BENDER_MEM_TYPEBITS) >= BENDER_MEMORY_TABLE_WEAKK)
        bender_gc_weak_dead(mem);
    switch (mem->flags & BENDER_MEM_TYPEBITS) {
        default:
        case BENDER_MEMORY_FUNCTION:
        case BENDER_MEMORY_RECORD: /* AI-authored: no finalizer, no storage */
            break; /* Do nothing for non gc types */
        case BENDER_MEMORY_SYMBOL:
            bender_symbol_deinit(((BenderStringHead *) mem)->data);
            break;
        case BENDER_MEMORY_ARRAY:
        case BENDER_MEMORY_ARRAY_WEAK:
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
            if (mem->flags & BENDER_ARRAY_FLAG_INLINE8) break;
#endif
            /* AI-authored: inline small-array elements live in the object. */
            if (mem->flags & BENDER_ARRAY_FLAG_INLINE) break;
            bender_array_cells_free(((BenderArray *) mem)->data);
            break;
        case BENDER_MEMORY_TABLE:
        case BENDER_MEMORY_TABLE_WEAKK:
        case BENDER_MEMORY_TABLE_WEAKV:
        case BENDER_MEMORY_TABLE_WEAKKV:
            bender_free(((BenderTable *) mem)->data);
            break;
        case BENDER_MEMORY_FIBER: {
            BenderFiber *f = (BenderFiber *)mem;
#ifdef BENDER_EV
            if (f->ev_state && !(f->flags & BENDER_FIBER_EV_FLAG_IN_FLIGHT)) {
                bender_ev_dec_refcount();
                bender_free(f->ev_state);
            } else if (f->gc.flags & BENDER_FIBER_EV_GCFLAG_SUSPENDED) {
                bender_ev_dec_refcount();
            }
            /* Channel-pending registrations (unlink-on-free): entries
             * still queued get flagged dead in their nodes — consumer
             * paths reclaim them lazily and never dereference this
             * fiber again — and unqueued nodes are freed now. */
            bender_ev_chanpends_deinit(f);
#endif
            /* P3.5b: park the dead fiber's heap lists for post-sweep
             * drain into the globals (see sweep_pending). Immediate
             * splicing here would race the in-progress sweep unlink
             * (orphaned chains, counted-but-unlisted). Chains prepend
             * per kind (each chain walked once at drain). Pointer
             * moves only: safe mid-sweep. */
            {
                int khi;
                BENDER_NP_FIBER_DEATH(f); for (khi = 0; khi < 3; khi++) {
                    BenderGCObject *fl = (BenderGCObject *) f->heap_lists[khi];
                    if (NULL != fl) {
                        BenderGCObject *tail = fl;
                        while (NULL != tail->data.next)
                            tail = tail->data.next;
                        tail->data.next = (BenderGCObject *) bender_vm.sweep_pending[khi];
                        bender_vm.sweep_pending[khi] = (void *) fl;
                        f->heap_lists[khi] = NULL;
                    }
                }
            }
            /* Step 1.3: leave the live-fiber census before release. */
            bender_census_remove(f);
            /* G1b: its nursery pages stop being cursors, so a later major
             * may free them once they empty. */
            bender_fiber_drop_cursors(f);
#ifdef BENDER_ASAN_UAF_TRACE
            {
                /* Is this fiber still in vm.roots while we destroy it?
                 * Yes => mark/sweep disagreement (a root entry that
                 * marking never honored). No => the root entry that
                 * later dangles was written after this free. */
                size_t ri;
                int rooted = 0;
                for (ri = 0; ri < bender_vm.root_count; ri++) {
                    Bender rv = bender_vm.roots[ri];
                    if (bender_checktype(rv, BENDER_FIBER) &&
                            bender_unwrap_fiber(rv) == f) {
                        rooted = 1;
                        break;
                    }
                }
                if (rooted) {
                    char bbuf[128];
                    int bl = snprintf(bbuf, sizeof bbuf,
                            "[free-rooted] fiber=%p data=%p rootidx=%zu\n",
                            (void *) f, (void *) f->data, ri);
                    if (bl > 0 && (size_t) bl < sizeof bbuf)
                        bender_gc_diag_write(2, bbuf, (unsigned int) bl);
#ifdef BENDER_WINDOWS
                    __sanitizer_print_stack_trace();
#else
                    void *bt[16];
                    int bn = backtrace(bt, 16);
                    backtrace_symbols_fd(bt, bn, 2);
#endif
                }
            }
#endif
            bender_free(f->string_scratch);
            bender_fiber_stack_free(f->data, f->value_stack_page);
            bender_fiber_native_stack_free(f);
        }
        break;
        case BENDER_MEMORY_BUFFER:
            bender_buffer_deinit((BenderBuffer *) mem);
            break;
        case BENDER_MEMORY_ABSTRACT:
            bender_deinit_abstract((BenderAbstractHead *) mem);
            break;
        case BENDER_MEMORY_FUNCENV: {
            BenderFuncEnv *env = (BenderFuncEnv *)mem;
            if (0 == env->offset)
                bender_free(env->as.values);
        }
        break;
        case BENDER_MEMORY_FUNCDEF: {
            BenderFuncDef *def = (BenderFuncDef *)mem;
            /* The profiler's fast-path cache must not outlive its def. */
            bender_profile_def_freed(def);
            bender_native_v2_def_freed(def);
            /* TODO - get this all with one alloc and one free */
            bender_free(def->defs);
            bender_free(def->environments);
            bender_free(def->constants);
            bender_free(def->bytecode);
            bender_free(def->sourcemap);
            bender_free(def->closure_bitset);
            bender_free(def->symbolmap);
        }
        break;
    }
}

/* Check that a value x has been visited in the mark phase */
BENDERGC_PRIVATE int bender_check_liveref(Bender x) {
    switch (bender_type(x)) {
        default:
            return 1;
        case BENDER_ARRAY:
        case BENDER_TABLE:
        case BENDER_FUNCTION:
        case BENDER_BUFFER:
        case BENDER_FIBER: {
            int r = bender_gc_reachable(bender_unwrap_pointer(x));
            if (BENDER_ROOT_TRACE_ON())
                fprintf(stderr, "[LIVEREF] fib=%p flags=%x ep=%d cur=%d live=%d\n",
                        bender_unwrap_pointer(x),
                        bender_gc_header(bender_unwrap_pointer(x))->flags,
                        (int) ((bender_gc_header(bender_unwrap_pointer(x))->flags
                                & BENDER_MEM_EPOCH_MASK) >> BENDER_MEM_EPOCH_SHIFT),
                        bender_gc_epoch, r);
            return r;
        }
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            return bender_gc_reachable(bender_string_head(bender_unwrap_string(x)));
        case BENDER_ABSTRACT:
            return bender_gc_reachable(bender_abstract_gcobject(bender_unwrap_abstract(x)));
        case BENDER_TUPLE:
            return bender_gc_reachable(bender_tuple_head(bender_unwrap_tuple(x)));
        case BENDER_STRUCT:
            return bender_gc_reachable(bender_struct_head(bender_unwrap_struct(x)));
    }
}

/* Iterate over all allocated memory, and free memory that is not
 * marked as reachable. Flip the gc color flag for next sweep. */

/* Sweep one strong-heap list (Phase 2b-ii shared; 2b-iii generational).
 * In a major collection, every unmarked block is freed. In a minor
 * collection, only young blocks are freed; old blocks are left alone
 * (marked ones get their bit cleared like usual, unmarked old blocks
 * simply wait for the next major). Young/old comes from the slab page
 * (malloc-backed large objects always count as old). When sweeping the
 * string heap, every block must be a string or symbol (keywords intern
 * to symbols); otherwise it must be neither -- misrouting is a bug.
 * Step 1.3: only_owner != 0 frees only that owner's young unmarked
 * (per-fiber minors); 0 keeps the shared behavior exactly.
 * P3.5c death reaping: a dying fiber's own lists are swept inline
 * (same filter) before its deinit parks survivors — O(own) instead
 * of floating to globals. Sound: every caller runs post-mark, so
 * unmarked-own is garbage; `clear_memory` bypasses the owned paths
 * (calls deinit directly, no fresh marks). */
BENDER_HOT BENDERGC_PRIVATE void bender_sweep_list(BenderGCObject **head, int heap_kind, int is_minor,
                             uint32_t only_owner) {
    BenderGCObject *previous = NULL;
    BenderGCObject *current = *head;
    /* e1: the previous object's page (see BenderSweepPageCache). Pages are
     * queried exactly where they were before: the free filter when
     * is_minor || only_owner (a global major asks none), and the string
     * heap's immediate free. */
    BenderSweepPageCache pc = {0, NULL};
    int page_query = is_minor || 0 != only_owner;
    /* AI-authored (G1 Step 5.4, 5.5): a major tenures this list's tenurable
     * survivors (design 4.6 step 4; bender_sweep_kind decides per list); a
     * generational minor ages them on their first survival (AGED) and
     * tenures them on their second (design 4.3, 4.5). */
    int tenure = bender_gen_sweep_tenure && !is_minor;
    int age = is_minor && bender_vm.gc_gen_minor;
    while (NULL != current) {
        BenderGCObject *next = current->data.next;
        if (heap_kind == 0) {
            enum BenderMemoryType type = bender_gc_type(current);
            bender_assert(type != BENDER_MEMORY_STRING && type != BENDER_MEMORY_SYMBOL,
                         "string block on main heap");
        } else if (heap_kind == 1) {
            enum BenderMemoryType type = bender_gc_type(current);
            bender_assert(type == BENDER_MEMORY_STRING || type == BENDER_MEMORY_SYMBOL,
                         "non-string block on string heap");
        }
        /* heap_kind 2 (weak heap) carries no assert; weak types live there. */
        if (current->flags & BENDER_MEM_DISABLED) {
            previous = current;
        } else if (bender_gc_reachable(current) BENDER_NP_SWEEP_REACHABLE(current)) {
            if ((tenure || age) && bender_gc_tenurable(current)) {
#ifndef BENDER_GEN_TEST_NO_AGING
                if (age && !(current->flags & BENDER_MEM_AGED)) {
                    current->flags = (current->flags & ~BENDER_MEM_EPOCH_MASK) | BENDER_MEM_AGED;
                    previous = current;
                    current = next;
                    continue;
                }
#endif
                /* Unlink and file on the old list. A major keeps the stamp
                 * for its old-list sweep; a minor's tenure zeroes it. */
                if (NULL != previous) {
                    previous->data.next = next;
                } else {
                    *head = next;
                }
                bender_gen_tenure(current, bender_slab_page_for(current));
                current = next;
                continue;
            }
            /* Zero the survivor's epoch: the field's only writer is the
             * stamp, so zeroed = unreachable in every future cycle —
             * the wrap never resurrects, no wipe needed. */
            current->flags &= ~BENDER_MEM_EPOCH_MASK;
            previous = current;
        } else if ((!page_query ||
                    bender_slab_page_sweepable(bender_sweep_page_for(&pc, current),
                                               is_minor, only_owner)) &&
                !(is_minor && BENDER_MEMORY_FIBER == bender_gc_type(current))) {
            bender_vm.block_count--;
            if (NULL != previous) {
                previous->data.next = next;
            } else {
                *head = next;
            }
            /* Phase 1.1 quarantine: defer deinit+release by one drain.
             * The block stays INTACT so the next weak-drop judges weak
             * entries against real (pre-free) headers — freeing
             * immediately lets a recycled slot alias a weak referent
             * and keep dead entries alive (suite-ev2 count = 100 under
             * the epoch mark). Unlinked now, so marking never reaches
             * quarantined blocks; deinit runs once, at drain.
             * EXCEPTION: the string heap frees immediately — strings
             * and symbols are interned by content, and a quarantined
             * string would be found (and later freed) by a new intern,
             * dangling the symbol (boot image generation does exactly
             * this, deterministically). */
            /* AI-authored: a minor whose weak entries were cleared before
             * the sweep (gc_minor_reclaim.c) releases its dead blocks here
             * too, except abstracts: the major's threaded-abstract pass
             * reads their quarantined headers. */
            if (heap_kind == 1 || (is_minor && bender_vm.gc_minor_release &&
                                   BENDER_MEMORY_ABSTRACT != bender_gc_type(current) &&
                                   BENDER_MEMORY_THREADED_ABSTRACT != bender_gc_type(current))) {
                bender_deinit_block(current);
                bender_gc_release_on((BenderSlabState *) bender_vm.slab_state, current,
                                     bender_sweep_page_for(&pc, current));
            } else {
                /* Zero the epoch stamp on the way into quarantine: the
                 * verdict "dead" must persist into the next weak-drop
                 * (minors quarantine without judging weak entries, so
                 * quarantined headers can outlive this cycle). A stale
                 * stamp left intact here could match the wrapped epoch
                 * 15 collections later and read as a false live verdict
                 * — keeping a weak entry whose key drains immediately
                 * after (dangling). Zeroed, the header reads not-
                 * reachable at every future epoch, which is exactly
                 * the block's settled fate. */
                current->flags &= ~BENDER_MEM_EPOCH_MASK;
                BENDER_NP_QUARANTINE_DEBT(current); current->data.next = bender_vm.gc_quarantine[heap_kind];
                bender_vm.gc_quarantine[heap_kind] = current;
                bender_vm.gc_quarantine_count++;
            }
        } else {
            /* Floater: survives this sweep UNMARKED (old block in a
             * minor, fiber in a minor, foreign-owner block in a scoped
             * sweep). Zero the stale stamp so the 15-value epoch wrap
             * can never read it back as reachable: an unmarked fiber
             * that parked through a minor keeps the stamp of the last
             * cycle that marked it, and bender_gc_epoch revisits every
             * value every 15 collections — a matching wrap then keeps
             * the dead block out of the free set (false survivor) and,
             * worse, keeps its weak-table entries alive at the next
             * major's weak-drop (suite-ev2's "no leaked roots"). With
             * the stamp zeroed here, "nonzero epoch stamp" again means
             * exactly "marked this collection" for every listed block
             * at all times, as the Phase 1.1 design assumes. */
            current->flags &= ~BENDER_MEM_EPOCH_MASK;
            previous = current;
        }
        current = next;
    }
}

BENDERGC_PRIVATE void bender_sweep_weak_drop_list(BenderGCObject *current);

/* Phase 1.1: destroy the quarantined blocks. Their headers were intact
 * through the last weak-drop; after this they are gone (deinit'd and
 * released; the decref path poisons type — 3dbb2e0b — so any late raw
 * read is guarded). */
BENDERGC_PRIVATE void bender_quarantine_drain(void) {
    int kind;
    for (kind = 0; kind < 3; kind++) {
        BenderGCObject *cur = bender_vm.gc_quarantine[kind];
        /* e1: reuse the previous block's page in the release. Every block
         * on this detached chain was allocated before the drain began and
         * stays counted in its page's live until its own release, so a
         * cached page is never trimmed under a later block on it. */
        BenderSweepPageCache pc = {0, NULL};
        bender_vm.gc_quarantine[kind] = NULL;
        while (NULL != cur) {
            BenderGCObject *next = cur->data.next;
            bender_deinit_block(cur);
            bender_gc_release_on((BenderSlabState *) bender_vm.slab_state, cur,
                                 bender_sweep_page_for(&pc, cur));
            cur = next;
        }
    }
    bender_vm.gc_quarantine_count = 0;
}

void bender_sweep(void) {
    bender_sweep_weak_drop();
    /* AI-authored (G1 Step 5.4): a major tenures every tenurable survivor of
     * the young pages and of the lists (bender_sweep_kind narrows it per
     * list); bender_sweep_heaps then sweeps the old lists. */
    BenderSlabState *gss = (BenderSlabState *) bender_vm.slab_state;
    bender_gen_sweep_tenure = NULL != gss && gss->gen_on;
    /* AI-authored (nursery Step 1): resolve every young chain after the weak
     * drop and before the globals sweep (which can free dead fibers and hand
     * their chains over); survivors enter the lists with stamps intact. */
    bender_young_sweep_major();
    bender_sweep_heaps(1);
    bender_gen_sweep_tenure = 0;

#ifdef BENDER_EV
    /* Sweep threaded abstract types for references to decrement */
    BenderKV *items = bender_vm.threaded_abstracts.data;
    for (int32_t i = 0; i < bender_vm.threaded_abstracts.capacity; i++) {
        if (bender_checktype(items[i].key, BENDER_ABSTRACT)) {
            /* Belt-and-braces for the tombstone-at-death hook: an entry
             * whose abstract died without tombstoning this VM's registry
             * (cross-thread free) reads a poisoned (type == NULL) header.
             * Purge it in place instead of dereferencing freed memory. */
            if (NULL == bender_abstract_head(bender_unwrap_abstract(items[i].key))->type) {
                items[i].key = bender_wrap_nil();
                items[i].value = bender_wrap_false();
                bender_vm.threaded_abstracts.deleted++;
                bender_vm.threaded_abstracts.count--;
                continue;
            }

            /* If item was not visited during the mark phase, then this
             * abstract type isn't present in the heap and needs its refcount
             * decremented, and shouuld be removed from table. If the refcount is
             * then 0, the item will be collected. This ensures that only one interpreter
             * will clean up the threaded abstract. */

            /* If not visited (cycle-stamp compare, see
             * bender_threaded_visited; false and stale stamps read as
             * not-visited)... */
            if (!bender_threaded_visited(items[i].value)) {
                void *abst = bender_unwrap_abstract(items[i].key);
                BenderAbstractHead *head = bender_abstract_head(abst);
                /* This unvisited entry is the home VM's completed major
                 * verdict, not a minor/scoped or foreign VM traversal.
                 * Revoke before dropping the registry claim so a queued
                 * zero-ref callback cannot rearm an unreachable object. */
                if (head->home_vm == (void *) &bender_vm) {
                    head->home_gc_authorized = 0;
                }
                if (head->type->gcperthread) {
                    bender_assert(!head->type->gcperthread(head->data, head->size), "per-thread finalizer failed");
                }
                bender_abstract_decref_maybe_free(abst);

                /* Tombstone in place — skip if the decref path already
                 * tombstoned it (abstract.c's refcount free tombstones
                 * with its own bookkeeping; counting twice underflows
                 * count and corrupts later registry operations). */
                if (!bender_checktype(items[i].key, BENDER_NIL)) {
                    items[i].key = bender_wrap_nil();
                    items[i].value = bender_wrap_false();
                    bender_vm.threaded_abstracts.deleted++;
                    bender_vm.threaded_abstracts.count--;
                }
            }

            /* Reset for next sweep */
            items[i].value = bender_wrap_false();
        }
    }
#endif
    /* Quarantine drain: the weak-drop above has judged every entry
     * against intact headers; the quarantined blocks are now truly
     * unreferenced and can be destroyed. */
    bender_quarantine_drain();
    /* A full sweep leaves every survivor old: reset all page ages and
     * merge the old freelists back so old slots become reusable young
     * slots (conservative restart for the next minor cycle). */
    bender_slab_major_reset();
}
