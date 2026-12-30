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

/* Per-VM reserved arena: the lane page provider (G1, docs/internals/
 * g1-arena-implementation-plan.md).
 *
 * One reservation of address space per VM that allocates, committed in
 * chunks as the high-water mark advances and released in one call at VM
 * teardown. Pages never move. The slab allocator (gc.c) carves its 4 KiB
 * pages from it and finds a pointer's page by a range check; later, P3 pools
 * refill from the same provider (G1c). Only the owning VM thread touches an
 * arena (lane isolation); the process-wide address-space budget is the only
 * shared state. */

#ifndef BENDER_ARENA_H_defined
#define BENDER_ARENA_H_defined

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

#include <stddef.h>
#include <stdint.h>

/* Compiled out on 32-bit targets and iOS: no room for a big reservation. */
#if !defined(BENDER_NO_GC_ARENA)
#  if UINTPTR_MAX <= 0xFFFFFFFFu
#    define BENDER_NO_GC_ARENA 1
#  elif defined(__APPLE__)
#    include <TargetConditionals.h>
#    if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#      define BENDER_NO_GC_ARENA 1
#    endif
#  endif
#endif

/* AddressSanitizer (GCC: __SANITIZE_ADDRESS__; clang: __has_feature). */
#if defined(__SANITIZE_ADDRESS__)
#  define BENDER_ARENA_ASAN 1
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define BENDER_ARENA_ASAN 1
#  endif
#endif

#define BENDER_ARENA_PAGE 4096u
#define BENDER_ARENA_CHUNK ((size_t) 1 << 20)
#define BENDER_ARENA_MIN_RESERVE ((size_t) 64 << 20)
#if SIZE_MAX > UINT32_MAX
#define BENDER_ARENA_LANE_RESERVE ((size_t) 64 << 30)
#define BENDER_ARENA_DEFAULT_BUDGET ((size_t) 8 << 40)
#else
/* No reservation on 32-bit targets, including in the statistics API. */
#define BENDER_ARENA_LANE_RESERVE ((size_t) 0)
#define BENDER_ARENA_DEFAULT_BUDGET ((size_t) 0)
#endif
#define BENDER_ARENA_THREAD_RESERVE ((size_t) 1 << 30)

typedef struct BenderLaneArena {
    char *base;          /* reservation start (OS-page aligned), NULL when absent */
    size_t reserve;      /* bytes reserved */
    size_t hw;           /* bytes handed out as pages (pages are base..base+hw) */
    size_t committed;    /* bytes committed, chunk-rounded, >= hw */
    size_t chunk;        /* commit step: min(1 MiB, reserve) */
    size_t refused;      /* reservation attempts the OS refused (halvings) */
    size_t commit_fail;  /* commits the OS refused (pages fell back) */
    /* G1b: pages handed back by the slab (bender_arena_page_put) and units
     * returned to the OS (bender_arena_trim). Reuse takes the lowest free
     * page first so the live heap stays compact and high units empty out. */
    uint64_t *free_bits; /* one bit per page below hw: handed back */
    uint64_t *pool_bits; /* G1c raw pool ownership; check before slab header */
    size_t pool_words;
    uint64_t *trim_bits; /* one bit per unit: returned to the OS */
    size_t free_words;   /* words allocated in free_bits */
    size_t trim_words;   /* words allocated in trim_bits */
    size_t unit;         /* trim unit: max(OS page, 4 KiB) */
    size_t free_pages;   /* pages with their free bit set */
    size_t trimmed_units;/* units currently returned to the OS */
    size_t free_hint;    /* no free page below this page index */
    size_t trims;        /* units trimmed, cumulative */
    size_t untrims;      /* trimmed units brought back for reuse, cumulative */
    int method;          /* BENDER_ARENA_TRIM_FIXED / _REUSABLE (macOS) */
} BenderLaneArena;

/* macOS trim methods (BENDER_GC_ARENA_TRIM_METHOD=reusable|fixed):
 * madvise(MADV_FREE_REUSABLE) plus MADV_FREE_REUSE before reuse (the
 * default, chosen by the G1b-4 bench), or replace the range with a fresh
 * MAP_FIXED anonymous mapping. Linux
 * always uses MADV_DONTNEED and Windows MEM_DECOMMIT. */
#define BENDER_ARENA_TRIM_FIXED 0
#define BENDER_ARENA_TRIM_REUSABLE 1

/* 1 when the arena is compiled into this build. */
int bender_arena_compiled(void);

/* Reservation size for this VM: lane VMs and the first VM in the process get
 * the lane size (64 GiB, BENDER_GC_ARENA_RESERVE), every other VM the thread
 * size (1 GiB, BENDER_GC_ARENA_THREAD_RESERVE). */
size_t bender_arena_want(int is_lane_vm);

/* Reserve address space for `a`, halving on refusal down to the floor
 * (64 MiB, or `want` itself when smaller) and capped by the process budget.
 * Returns 1 on success, 0 when the caller must use fallback pages. */
int bender_arena_init(BenderLaneArena *a, size_t want);

/* Hand out a 4 KiB page: the lowest handed-back page first (bringing its
 * unit back from the OS when it was trimmed), else the next page above hw,
 * committing a chunk when needed. NULL when the reservation is exhausted or
 * the OS refuses the commit. A reused page's contents are undefined. */
void *bender_arena_page(BenderLaneArena *a);
void *bender_arena_pages(BenderLaneArena *a, size_t npages);
int bender_arena_pool_claim(BenderLaneArena *a, void *p, size_t npages);
int bender_arena_page_is_pool(const BenderLaneArena *a, const void *page);
void bender_arena_pool_put(BenderLaneArena *a, void *p, size_t npages);

/* Owning VM thread only. Raw pages contain no GC objects or slab magic.
 * get returns NULL on allocation failure; put requires the exact live run. */
#define BENDER_LPG_ZERO 1
#define BENDER_POOL_MAGIC 0x504F4F4Cu
typedef struct {
    size_t pages, arena_pages, fallback_pages, gets, puts;
} BenderLanePageStats;
void *bender_lane_page_get(size_t npages, int flags);
void bender_lane_page_put(void *p, size_t npages);
size_t bender_lane_page_stats(BenderLanePageStats *out);


/* G1b: take back a page the caller no longer uses. 1 on success; 0 when the
 * free bitmap cannot grow, in which case the page simply stays out of use. */
int bender_arena_page_put(BenderLaneArena *a, void *page);

/* G1b: return whole units of handed-back pages to the OS, highest address
 * first, keeping at least `hot_pages` free pages committed. Returns the
 * number of units the OS accepted. Rejected runs do not change arena
 * metadata, which is not a guarantee about partial OS syscall effects. */
size_t bender_arena_trim(BenderLaneArena *a, size_t hot_pages);

/* G1b: 1 when `page` (inside the arena, below hw) is handed back, or lies in
 * a trimmed unit. */
int bender_arena_page_is_free(const BenderLaneArena *a, const void *page);
int bender_arena_page_is_trimmed(const BenderLaneArena *a, const void *page);

/* Give the whole reservation back (one munmap / VirtualFree) and return it
 * to the budget. With BENDER_GC_ARENA_TEARDOWN=protect the range is made
 * inaccessible but kept reserved, so any access after teardown faults
 * deterministically (and is named by the fault handler). */
void bender_arena_destroy(BenderLaneArena *a);

/* Fault-handler hook (async-signal-safe): 1 when addr lies in a registered
 * arena's uncommitted tail or in a torn-down (protected) arena. */
int bender_arena_fault_is_ours(const void *addr);

/* Bytes the process currently has resident (phys footprint on macOS). */
size_t bender_arena_os_resident(void);

/* Process-wide bytes currently reserved by all arenas, and the cap. */
size_t bender_arena_budget_used(void);
size_t bender_arena_budget_cap(void);

#endif
