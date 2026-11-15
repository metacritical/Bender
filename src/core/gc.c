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
