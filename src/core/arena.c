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

/* Per-VM reserved arena (see arena.h). Reservation is PROT_NONE plus
 * MAP_NORESERVE on POSIX and MEM_RESERVE on Windows; commits advance in
 * chunks with mprotect / MEM_COMMIT, so the committed prefix is one region
 * and the VMA count stays constant. The reservation starts at the requested
 * size, halves on refusal down to a floor and is capped by a process-wide
 * budget so many VMs cannot starve malloc and thread stacks of address
 * space. Same structure as Goose's data stacks (tmp/goose
 * src/runtime/runtime_impl.h gs_os_reserve / gs_reserve_region), except that
 * Bender commits explicitly instead of relying on overcommit. */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "arena.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef BENDER_WINDOWS
#include <windows.h>
#include <psapi.h>
#else
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach/mach.h>
#endif

#ifndef MAP_ANONYMOUS
#  ifdef MAP_ANON
#    define MAP_ANONYMOUS MAP_ANON
#  endif
#endif
#ifndef MAP_NORESERVE
#  define MAP_NORESERVE 0
#endif

int bender_arena_compiled(void) {
#ifdef BENDER_NO_GC_ARENA
    return 0;
#else
    return 1;
#endif
}

/* ---- process-wide budget (the only shared state) ----------------------- */

static size_t bender_arena_used = 0;
static size_t bender_arena_cap = 0;

static size_t bender_arena_atomic_add(size_t *p, size_t v) {
#ifdef _MSC_VER
    return (size_t) InterlockedExchangeAdd64((volatile LONG64 *) p, (LONG64) v) + v;
#else
    return __atomic_add_fetch(p, v, __ATOMIC_SEQ_CST);
#endif
}

static void bender_arena_atomic_sub(size_t *p, size_t v) {
#ifdef _MSC_VER
    InterlockedExchangeAdd64((volatile LONG64 *) p, -(LONG64) v);
#else
    __atomic_sub_fetch(p, v, __ATOMIC_SEQ_CST);
#endif
}

static size_t bender_arena_atomic_load(size_t *p) {
#ifdef _MSC_VER
    return (size_t) InterlockedCompareExchange64((volatile LONG64 *) p, 0, 0);
#else
    return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#endif
}

static int bender_arena_atomic_xchg_int(int *p, int v) {
#ifdef _MSC_VER
    return (int) InterlockedExchange((volatile LONG *) p, (LONG) v);
#else
    return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST);
#endif
}

/* 1 when *slot was NULL and now holds v. */
static int bender_arena_cas_ptr(char *volatile *slot, char *v) {
#ifdef _MSC_VER
    return NULL == InterlockedCompareExchangePointer((PVOID volatile *) slot, v, NULL);
#else
    char *expect = NULL;
    return __atomic_compare_exchange_n(slot, &expect, v, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
#endif
}

static size_t bender_arena_env_size(const char *name, size_t dflt) {
    const char *e = getenv(name);
    if (NULL == e || '\0' == e[0]) return dflt;
    char *end = NULL;
    unsigned long long v = strtoull(e, &end, 10);
    if (end == e) return dflt;
    return (size_t) v;
}

static size_t bender_arena_os_page(void) {
#ifdef BENDER_WINDOWS
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return (size_t) si.dwPageSize;
#else
    long p = sysconf(_SC_PAGESIZE);
    return (p > 0) ? (size_t) p : 4096;
#endif
}

#if defined(__linux__)
/* Highest user address the kernel gives this process: the top of [stack].
 * A 39-bit arm64 kernel has 512 GiB of user VA; budget a 16th of it. */
static size_t bender_arena_linux_va(void) {
    FILE *f = fopen("/proc/self/maps", "r");
    size_t top = 0;
    if (NULL == f) return 0;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        if (NULL != strstr(line, "[stack]")) {
            unsigned long long lo = 0, hi = 0;
            if (2 == sscanf(line, "%llx-%llx", &lo, &hi)) top = (size_t) hi;
        }
    }
    fclose(f);
    if (0 == top) return 0;
    size_t va = 1;
    while (va && va < top) va <<= 1;
    return va;
}
#endif

size_t bender_arena_budget_cap(void) {
    size_t cap = bender_arena_atomic_load(&bender_arena_cap);
    if (0 != cap) return cap;
    cap = bender_arena_env_size("BENDER_GC_ARENA_BUDGET", BENDER_ARENA_DEFAULT_BUDGET);
#if defined(__linux__)
    {
        size_t va = bender_arena_linux_va();
        if (va && va / 16 < cap) cap = va / 16;
    }
#endif
#ifndef BENDER_WINDOWS
    {
        struct rlimit rl;
        if (0 == getrlimit(RLIMIT_AS, &rl) && RLIM_INFINITY != rl.rlim_cur) {
            size_t q = (size_t) rl.rlim_cur / 4;
            if (q < cap) cap = q;
        }
    }
#endif
    if (0 == cap) cap = 1;
    /* Racing first callers compute the same value; last store wins. */
    bender_arena_cap = cap;
    return cap;
}

size_t bender_arena_budget_used(void) {
    return bender_arena_atomic_load(&bender_arena_used);
}

static int bender_arena_first_vm_taken = 0;

size_t bender_arena_want(int is_lane_vm) {
    int first = 0 == bender_arena_atomic_xchg_int(&bender_arena_first_vm_taken, 1);
    if (is_lane_vm || first)
        return bender_arena_env_size("BENDER_GC_ARENA_RESERVE", BENDER_ARENA_LANE_RESERVE);
    return bender_arena_env_size("BENDER_GC_ARENA_THREAD_RESERVE", BENDER_ARENA_THREAD_RESERVE);
}

/* ---- fault-handler registry (async-signal-safe reads only) ------------- */

#define BENDER_ARENA_REG_SLOTS 512
typedef struct {
    char *volatile base;
    volatile size_t reserve;
    volatile size_t committed;
    volatile int dead;
} BenderArenaReg;
static BenderArenaReg bender_arena_reg[BENDER_ARENA_REG_SLOTS];

static void bender_arena_reg_add(BenderLaneArena *a) {
    for (int i = 0; i < BENDER_ARENA_REG_SLOTS; i++) {
        if (bender_arena_cas_ptr(&bender_arena_reg[i].base, a->base)) {
            bender_arena_reg[i].reserve = a->reserve;
            bender_arena_reg[i].committed = a->committed;
            bender_arena_reg[i].dead = 0;
            return;
        }
    }
}

static BenderArenaReg *bender_arena_reg_find(const char *base) {
    for (int i = 0; i < BENDER_ARENA_REG_SLOTS; i++)
        if (bender_arena_reg[i].base == base) return &bender_arena_reg[i];
    return NULL;
}

int bender_arena_fault_is_ours(const void *addr) {
    const char *p = (const char *) addr;
    for (int i = 0; i < BENDER_ARENA_REG_SLOTS; i++) {
        const char *b = bender_arena_reg[i].base;
        if (NULL == b) continue;
        size_t r = bender_arena_reg[i].reserve;
        if (p < b || p >= b + r) continue;
        if (bender_arena_reg[i].dead) return 1;
        if (p >= b + bender_arena_reg[i].committed) return 1;
    }
    return 0;
}

/* ---- OS primitives ----------------------------------------------------- */

static void *bender_arena_os_reserve(size_t n) {
#ifdef BENDER_WINDOWS
    return VirtualAlloc(NULL, n, MEM_RESERVE, PAGE_NOACCESS);
#else
    void *p = mmap(NULL, n, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return (MAP_FAILED == p) ? NULL : p;
#endif
}

static int bender_arena_os_commit(char *p, size_t n) {
#ifdef BENDER_WINDOWS
    return NULL != VirtualAlloc(p, n, MEM_COMMIT, PAGE_READWRITE);
#else
    return 0 == mprotect(p, n, PROT_READ | PROT_WRITE);
#endif
}

static void bender_arena_os_unreserve(char *p, size_t n) {
#ifdef BENDER_WINDOWS
    (void) n;
    VirtualFree(p, 0, MEM_RELEASE);
#else
    munmap(p, n);
#endif
}

static void bender_arena_os_protect(char *p, size_t n) {
#ifdef BENDER_WINDOWS
    VirtualFree(p, n, MEM_DECOMMIT);
#else
    /* Drop the contents, then make the range inaccessible. */
    mmap(p, n, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
#endif
}

/* ---- arena ------------------------------------------------------------- */

static size_t bender_arena_round_up(size_t n, size_t q) {
    return (n + q - 1) / q * q;
}

int bender_arena_init(BenderLaneArena *a, size_t want) {
    memset(a, 0, sizeof(*a));
#ifdef BENDER_NO_GC_ARENA
    (void) want;
    return 0;
#else
    size_t osp = bender_arena_os_page();
    if (osp < BENDER_ARENA_PAGE) osp = BENDER_ARENA_PAGE;
    if (0 == want) return 0;
    want = bender_arena_round_up(want, osp);
    size_t floor = (want < BENDER_ARENA_MIN_RESERVE) ? want : BENDER_ARENA_MIN_RESERVE;
    size_t cap = bender_arena_budget_cap();
    char *p = NULL;
    for (;;) {
        size_t used = bender_arena_atomic_add(&bender_arena_used, want);
        if (used <= cap) {
            p = (char *) bender_arena_os_reserve(want);
            if (NULL != p) break;
        }
        bender_arena_atomic_sub(&bender_arena_used, want);
        a->refused++;
        if (want <= floor) return 0;
        want = (want / 2) / osp * osp;
        if (want < floor) want = floor;
    }
    a->base = p;
    a->reserve = want;
    a->chunk = bender_arena_round_up(
                   (want < BENDER_ARENA_CHUNK) ? want : BENDER_ARENA_CHUNK, osp);
    if (a->chunk > want) a->chunk = want;
    bender_arena_reg_add(a);
    return 1;
#endif
}

void *bender_arena_page(BenderLaneArena *a) {
    if (NULL == a->base) return NULL;
    if (a->hw + BENDER_ARENA_PAGE > a->reserve) return NULL;
    if (a->hw + BENDER_ARENA_PAGE > a->committed) {
        size_t n = a->chunk;
        if (a->committed + n > a->reserve) n = a->reserve - a->committed;
        if (!bender_arena_os_commit(a->base + a->committed, n)) {
            a->commit_fail++;
            return NULL;
        }
        a->committed += n;
        BenderArenaReg *r = bender_arena_reg_find(a->base);
        if (NULL != r) r->committed = a->committed;
    }
    void *page = a->base + a->hw;
    a->hw += BENDER_ARENA_PAGE;
    return page;
}

static volatile int bender_arena_protect_mode = -1;

void bender_arena_destroy(BenderLaneArena *a) {
    if (NULL == a->base) return;
    int protect = bender_arena_protect_mode;
    if (protect < 0) {
        const char *e = getenv("BENDER_GC_ARENA_TEARDOWN");
        protect = (NULL != e && 0 == strcmp(e, "protect")) ? 1 : 0;
        bender_arena_protect_mode = protect;
    }
    BenderArenaReg *r = bender_arena_reg_find(a->base);
    if (protect) {
        /* Keep the address space (and its budget share) so a stale access
         * faults instead of landing in a later mapping. */
        bender_arena_os_protect(a->base, a->reserve);
        if (NULL != r) r->dead = 1;
    } else {
        if (NULL != r) {
            r->reserve = 0;
            r->base = NULL;
        }
        bender_arena_os_unreserve(a->base, a->reserve);
        bender_arena_atomic_sub(&bender_arena_used, a->reserve);
    }
    memset(a, 0, sizeof(*a));
}

size_t bender_arena_os_resident(void) {
#if defined(__APPLE__)
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (KERN_SUCCESS == task_info(mach_task_self(), TASK_VM_INFO,
                                  (task_info_t) &info, &count))
        return (size_t) info.phys_footprint;
    return 0;
#elif defined(BENDER_WINDOWS)
    PROCESS_MEMORY_COUNTERS pmc;
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return (size_t) pmc.WorkingSetSize;
    return 0;
#elif defined(__linux__)
    FILE *f = fopen("/proc/self/statm", "r");
    unsigned long long size = 0, res = 0;
    if (NULL == f) return 0;
    if (2 != fscanf(f, "%llu %llu", &size, &res)) res = 0;
    fclose(f);
    return (size_t) res * bender_arena_os_page();
#else
    return 0;
#endif
}
