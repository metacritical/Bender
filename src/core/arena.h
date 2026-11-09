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
#include "features.h"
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
#define BENDER_ARENA_LANE_RESERVE ((size_t) 64 << 30)
#define BENDER_ARENA_THREAD_RESERVE ((size_t) 1 << 30)
#define BENDER_ARENA_DEFAULT_BUDGET ((size_t) 8 << 40)

typedef struct BenderLaneArena {
    char *base;          /* reservation start (OS-page aligned), NULL when absent */
    size_t reserve;      /* bytes reserved */
    size_t hw;           /* bytes handed out as pages (pages are base..base+hw) */
    size_t committed;    /* bytes committed, chunk-rounded, >= hw */
    size_t chunk;        /* commit step: min(1 MiB, reserve) */
    size_t refused;      /* reservation attempts the OS refused (halvings) */
    size_t commit_fail;  /* commits the OS refused (pages fell back) */
} BenderLaneArena;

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

/* Hand out the next 4 KiB page, committing a chunk when needed. NULL when
 * the reservation is exhausted or the OS refuses the commit. */
void *bender_arena_page(BenderLaneArena *a);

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
