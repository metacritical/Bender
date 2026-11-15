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

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include <unistd.h>
#include <execinfo.h>
#include "symcache.h"
#include "gc.h"
#include "proc.h"
#include "util.h"
#include "fiber.h"
#include "ev.h"
#include "vector.h"
#include "compile.h"
#include "arena.h"
/* AI-authored module split: the private interface shared with the modules
 * split from this file. It carries the slab types and the shared
 * declarations (see docs/internals/gc-module-map.md). Under the
 * amalgamation the build emits it among the local headers, so it is only
 * included here when the core is compiled file by file. */
#include "gc_internal.h"
#endif


/* Debug switches on per-collection paths, read once (bender_env_flag_once). */
BENDERGC_PRIVATE volatile int bender_root_trace_slot = -1;
BENDERGC_PRIVATE volatile int bender_proc_verify_slot = -1;
BENDERGC_PRIVATE volatile int bender_gc_verify_slot = -1;
#define BENDER_ROOT_TRACE_ON() bender_env_flag_once(&bender_root_trace_slot, "BENDER_ROOT_TRACE")
#define BENDER_PROC_VERIFY_ON() bender_env_flag_once(&bender_proc_verify_slot, "BENDER_PROC_VERIFY")
#define BENDER_GC_VERIFY_ON() bender_env_flag_once(&bender_gc_verify_slot, "BENDER_GC_VERIFY")
/* BENDER_GC_VERIFY_OLD_HOLDERS=1: the minor verifier checks every old
 * holder, marked or not (its behavior before the pruned-array count). */
BENDERGC_PRIVATE volatile int bender_gc_verify_old_slot = -1;
#define BENDER_GC_VERIFY_OLD_HOLDERS_ON() bender_env_flag_once(&bender_gc_verify_old_slot, "BENDER_GC_VERIFY_OLD_HOLDERS")
/* P3a/P3b switches (gc.h), each read once. */
static volatile int bender_gc_lazy_mode_slot = -1;
static volatile long long bender_gc_attach_bytes_slot = -1;
int bender_gc_lazy_attach_mode(void) {
    int v = bender_gc_lazy_mode_slot;
    if (v < 0) {
        const char *e = getenv("BENDER_GC_LAZY_ATTACH");
        if (NULL != e && 0 == strcmp(e, "0")) v = BENDER_GC_LAZY_OFF;
        else if (NULL != e && 0 == strcmp(e, "minor-only")) v = BENDER_GC_LAZY_MINOR_ONLY;
        else v = BENDER_GC_LAZY_FULL;
        bender_gc_lazy_mode_slot = v;
    }
    return v;
}
size_t bender_gc_attach_bytes(void) {
    long long v = bender_gc_attach_bytes_slot;
    if (v < 0) {
        const char *e = getenv("BENDER_GC_ATTACH_BYTES");
        v = 4096;
        if (NULL != e) {
            char *end = NULL;
            long long n = strtoll(e, &end, 10);
            if (end != e && n >= 0) v = n;
        }
        bender_gc_attach_bytes_slot = v;
    }
    return (size_t) v;
}
int bender_gc_fiber_unattached(BenderFiber *f) {
    if (NULL == f || NULL == f->proc || f->heap_strict) return 0;
    if (BENDER_GC_LAZY_OFF == bender_gc_lazy_attach_mode()) return 0;
    return f->gc_total_bytes < bender_gc_attach_bytes();
}

/* Containers the minor gate pruned (reached, left unmarked) during the
 * current global minor's mark; read by the minor verifier. */
BENDERGC_PRIVATE BENDER_THREAD_LOCAL size_t bender_gc_minor_pruned = 0;


/* Local state that is only temporary for gc */
BENDERGC_PRIVATE BENDER_THREAD_LOCAL uint32_t depth = BENDER_RECURSION_GUARD;
#ifdef BENDER_GC_COUNT
BENDERGC_PRIVATE long g_n_minor = 0, g_n_major = 0, g_n_owned = 0, g_n_proc = 0;
#endif

/* The generational gate, owner query, slab reset and the sweep entry
 * points the markers below call are declared in gc_internal.h; their
 * definitions live in the modules split from this file. */
/* Hint to the GC that we may need to collect */
void bender_gcpressure(size_t s) {
    bender_vm.next_collection += s;
}


/* Phase 1.1 epoch mark: gc.c-local 4-bit epoch in flags 11-14. Stale
 * bits self-invalidate PROVIDED no listed block carries a stamp out of
 * a sweep: the sweep zeroes every survivor AND every unmarked floater
 * (old/foreign/fiber blocks a minor or scoped sweep keeps), zeroes
 * blocks on entry to quarantine, and full collects pre-clear every
 * listed stamp before marking (bender_clear_all_reachable_bits) to
 * erase stamps left by scoped collections on lists they do not sweep.
 * With those, "nonzero stamp == marked this collection" holds for
 * every listed block at every sweep entry point, so the 15-value wrap
 * cannot resurrect a dead block as a false reachable verdict. */
BENDERGC_PRIVATE BENDER_THREAD_LOCAL int32_t bender_gc_epoch = 0;

/* Stamp log. A collection that sweeps only some lists (a fiber-scoped
 * minor, a strict per-proc collection, a global minor, which skips the
 * fibers' lists) used to leave its stamps on the marked blocks of the
 * lists it did not sweep. 14 epoch-taking collections later, a stale stamp
 * equals the current epoch: bender_mark early-returns on the block, its
 * children go untraversed, and a sweep frees a young child that is still
 * reachable (test/c/test-gc-scoped-stale-stamp.c; on one VM the shape is
 * an owner-0 container recorded in an owner's xfb bucket, and, under lazy
 * GC attachment, any object a proc allocated before it attached).
 *
 * Such a collection now logs every header it stamps and zeroes those
 * stamps after its sweep. Every logged block was marked, and a sweep never
 * frees a marked block, so each entry is live when it is zeroed. That
 * restores "no listed block carries a stamp out of a collection" for every
 * kind; majors keep pre-clearing and sweep every list. Cost: one pointer per
 * marked block and a second pass over them. If the log cannot grow, the
 * collection falls back to clearing every listed stamp. Nested collections
 * (re-entered from inside marking) zero only their own segment.
 * BENDER_GC_STAMP_LOG=0 (read once) disables it. */
static BENDER_THREAD_LOCAL BenderGCObject **bender_stamp_log = NULL;
static BENDER_THREAD_LOCAL size_t bender_stamp_log_n = 0;
static BENDER_THREAD_LOCAL size_t bender_stamp_log_cap = 0;
BENDERGC_PRIVATE BENDER_THREAD_LOCAL int bender_stamp_log_depth = 0;
static BENDER_THREAD_LOCAL int bender_stamp_log_overflow = 0;
static volatile int bender_stamp_log_slot = -1;
static int bender_stamp_log_enabled(void) {
    int v = bender_stamp_log_slot;
    if (v < 0) {
        const char *e = getenv("BENDER_GC_STAMP_LOG");
        v = !(NULL != e && 0 == strcmp(e, "0"));
        bender_stamp_log_slot = v;
    }
    return v;
}
BENDERGC_PRIVATE void bender_stamp_log_push(BenderGCObject *h) {
    if (bender_stamp_log_n == bender_stamp_log_cap) {
        size_t ncap = bender_stamp_log_cap ? bender_stamp_log_cap * 2 : 4096;
        BenderGCObject **nl = realloc(bender_stamp_log, ncap * sizeof(*nl));
        if (NULL == nl) {
            bender_stamp_log_overflow = 1;
            return;
        }
        bender_stamp_log = nl;
        bender_stamp_log_cap = ncap;
    }
    bender_stamp_log[bender_stamp_log_n++] = h;
}
/* Start logging for a partial-sweep collection; returns its segment start,
 * or (size_t) -1 when disabled. */
BENDERGC_PRIVATE size_t bender_stamp_log_begin(void) {
    if (!bender_stamp_log_enabled()) return (size_t) -1;
    /* A top-level collection (not re-entered from marking) drops whatever a
     * collection that longjmp'd out of marking left behind; those blocks may
     * be gone, so they are not touched. */
    if (!bender_vm.gc_mark_phase) {
        bender_stamp_log_n = 0;
        bender_stamp_log_depth = 0;
    }
    bender_stamp_log_depth++;
    return bender_stamp_log_n;
}
/* After the collection's sweep: zero the stamps it logged. */
BENDERGC_PRIVATE void bender_stamp_log_end(size_t start) {
    if ((size_t) -1 == start) return;
    for (size_t i = start; i < bender_stamp_log_n; i++)
        bender_stamp_log[i]->flags &= ~BENDER_MEM_EPOCH_MASK;
    bender_stamp_log_n = start;
    bender_stamp_log_depth--;
    if (0 == bender_stamp_log_depth) {
        if (bender_stamp_log_overflow) {
            bender_stamp_log_overflow = 0;
            bender_clear_all_reachable_bits();
        }
        /* Keep a modest buffer between collections. */
        if (bender_stamp_log_cap > (1u << 20)) {
            free(bender_stamp_log);
            bender_stamp_log = NULL;
            bender_stamp_log_cap = 0;
        }
    }
}

BENDERGC_PRIVATE void bender_gc_epoch_next(void) {
    bender_gc_epoch = (bender_gc_epoch % 15) + 1;
    /* Re-base the proc-chain depth for a fresh, non-nested collection.
     * bender_procat_mark balances its own ++/--, but a longjmp out of the
     * mark phase (bender_env_maybe_detach allocates, and an allocation
     * failure panics) would leave the counter high forever, after which
     * every later scoped minor would shallow-mark proc fibers immediately
     * and could free a still-live object. gc_mark_phase is still 0 here for
     * a top-level collection and already 1 for one re-entered from inside
     * marking, so a nested collection correctly leaves the outer walk's
     * depth alone. */
    if (!bender_vm.gc_mark_phase) bender_proc_mark_depth = 0;
    /* Threaded-abstract visit cycle (Erlang-parity residual O(n) fix):
     * this function runs exactly once at the start of EVERY collection
     * (fiber minor, proc minor, global minor, full major), so bumping
     * the visit cycle here guarantees each collection sees a fresh
     * cycle stamp. "Visited this collection" for a threaded abstract
     * registry entry is then value == gc_visit_cycle, which makes the
     * old post-minor whole-registry reset pass unnecessary. */
    bender_vm.gc_visit_cycle++;
}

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
static int bender_gc_idequals(Bender lhs, Bender rhs) {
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
static void bender_splice_fiber_lists(void) {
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
static void bender_finalize_list_for_exit(BenderGCObject *current) {
    while (NULL != current) {
        BenderGCObject *next = current->data.next;
        if ((current->flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_ABSTRACT)
            bender_deinit_abstract((BenderAbstractHead *) current);
        current = next;
    }
}

/* Same finalizers, same order, as the quarantine drain. */
static void bender_quarantine_finalize_for_exit(void) {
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
static void bender_heap_finalize_for_exit(void) {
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

static void bender_clear_memory_impl(int for_exit) {
    /* Threaded teardowns run inline from here on: the loop is gone,
     * so routed posts would block forever on the dead self-pipe. */
    bender_vm.gc_teardown_inline = 1;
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
    if (for_exit) bender_quarantine_finalize_for_exit();
    else bender_quarantine_drain();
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
        return;
    }
    /* P3.5b Slice A: drain per-fiber lists into the globals first
     * (fibers freed below then find empty lists, so the death
     * migration no-ops; no double-visit). */
    bender_splice_fiber_lists();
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
    /* With no live objects left, drop the slab pages themselves (frees
     * directory + freelists with them; fresh pages on next use). */
    bender_slab_free_pages();
    bender_vm.gc_major_live_blocks = 0;
    bender_free_all_scratch();
    bender_free(bender_vm.scratch_mem);
}

/* Primitives for suspending GC. */
int bender_gclock(void) {
    return bender_vm.gc_suspend++;
}
void bender_gcunlock(int handle) {
    bender_vm.gc_suspend = handle;
}

/* Scratch memory API
 * Scratch memory allocations do not need to be free (but optionally can be), and will be automatically cleaned
 * up in the next call to bender_collect. */

void *bender_smalloc(size_t size) {
    BenderScratch *s = bender_malloc(sizeof(BenderScratch) + size);
    if (NULL == s) {
        BENDER_OUT_OF_MEMORY;
    }
    s->finalize = NULL;
    if (bender_vm.scratch_len == bender_vm.scratch_cap) {
        size_t newcap = 2 * bender_vm.scratch_cap + 2;
        BenderScratch **newmem = (BenderScratch **) bender_realloc(bender_vm.scratch_mem, newcap * sizeof(BenderScratch));
        if (NULL == newmem) {
            BENDER_OUT_OF_MEMORY;
        }
        bender_vm.scratch_cap = newcap;
        bender_vm.scratch_mem = newmem;
    }
    bender_vm.scratch_mem[bender_vm.scratch_len++] = s;
    return (char *)(s->mem);
}

void *bender_scalloc(size_t nmemb, size_t size) {
    if (nmemb && size > SIZE_MAX / nmemb) {
        BENDER_OUT_OF_MEMORY;
    }
    size_t n = nmemb * size;
    void *p = bender_smalloc(n);
    memset(p, 0, n);
    return p;
}

void *bender_srealloc(void *mem, size_t size) {
    if (NULL == mem) return bender_smalloc(size);
    BenderScratch *s = bender_mem2scratch(mem);
    if (bender_vm.scratch_len) {
        for (size_t i = bender_vm.scratch_len - 1; ; i--) {
            if (bender_vm.scratch_mem[i] == s) {
                BenderScratch *news = bender_realloc(s, size + sizeof(BenderScratch));
                if (NULL == news) {
                    BENDER_OUT_OF_MEMORY;
                }
                bender_vm.scratch_mem[i] = news;
                return (char *)(news->mem);
            }
            if (i == 0) break;
        }
    }
    BENDER_EXIT("invalid bender_srealloc");
}

void bender_sfinalizer(void *mem, BenderScratchFinalizer finalizer) {
    BenderScratch *s = bender_mem2scratch(mem);
    s->finalize = finalizer;
}

void bender_sfree(void *mem) {
    if (NULL == mem) return;
    BenderScratch *s = bender_mem2scratch(mem);
    if (bender_vm.scratch_len) {
        for (size_t i = bender_vm.scratch_len - 1; ; i--) {
            if (bender_vm.scratch_mem[i] == s) {
                bender_vm.scratch_mem[i] = bender_vm.scratch_mem[--bender_vm.scratch_len];
                free_one_scratch(s);
                return;
            }
            if (i == 0) break;
        }
    }
    BENDER_EXIT("invalid bender_sfree");
}
