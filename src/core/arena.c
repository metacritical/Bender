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
#include "bender-features.h"
#include <bender.h>
#include "arena.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef BENDER_WINDOWS
#include <windows.h>
#if defined(__MINGW32__) && !defined(PSAPI_VERSION)
#define PSAPI_VERSION 1
#endif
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

/* G1b: give a committed range's memory back to the OS, keeping the address
 * range reserved by this arena. */
static int bender_arena_os_trim(BenderLaneArena *a, char *p, size_t n) {
#if defined(BENDER_WINDOWS)
    (void) a;
    return 0 != VirtualFree(p, n, MEM_DECOMMIT);
#elif defined(__APPLE__)
    if (BENDER_ARENA_TRIM_REUSABLE == a->method)
        return 0 == madvise(p, n, MADV_FREE_REUSABLE);
    /* "On macOS MADV_DONTNEED reclaims nothing reliably; MAP_FIXED replaces
     * the range atomically" (Goose runtime_impl.h). */
    return MAP_FAILED != mmap(p, n, PROT_READ | PROT_WRITE,
                              MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
#elif defined(MADV_DONTNEED)
    (void) a;
    return 0 == madvise(p, n, MADV_DONTNEED);
#else
    (void) a; (void) p; (void) n;
    return 0;
#endif
}

/* G1b: make a trimmed unit usable again before its first page is reused. */
static int bender_arena_os_untrim(BenderLaneArena *a, char *p, size_t n) {
#if defined(BENDER_WINDOWS)
    (void) a;
    return NULL != VirtualAlloc(p, n, MEM_COMMIT, PAGE_READWRITE);
#elif defined(__APPLE__)
    if (BENDER_ARENA_TRIM_REUSABLE == a->method)
        madvise(p, n, MADV_FREE_REUSE);
    return 1;
#else
    (void) a; (void) p; (void) n;
    return 1;
#endif
}

static int bender_arena_ctz64(uint64_t x) {
#ifdef _MSC_VER
    unsigned long i;
    _BitScanForward64(&i, x);
    return (int) i;
#else
    return __builtin_ctzll(x);
#endif
}

/* ---- arena ------------------------------------------------------------- */

static size_t bender_arena_round_up(size_t n, size_t q) {
    return (n + q - 1) / q * q;
}

#define BENDER_ARENA_PAGE_INDEX(a, p) ((size_t) ((const char *) (p) - (a)->base) / BENDER_ARENA_PAGE)
#define BENDER_ARENA_BIT(bits, i) (((bits)[(i) / 64] >> ((i) % 64)) & 1u)

/* Grow a bitmap to at least `need` words (doubling), zero-filling. */
static int bender_arena_bits_grow(uint64_t **bits, size_t *words, size_t need) {
    if (need <= *words) return 1;
    size_t n = (*words < 64) ? 64 : *words;
    while (n < need) n *= 2;
    uint64_t *nb = (uint64_t *) realloc(*bits, n * sizeof(uint64_t));
    if (NULL == nb) return 0;
    memset(nb + *words, 0, (n - *words) * sizeof(uint64_t));
    *bits = nb;
    *words = n;
    return 1;
}

static int bender_arena_unit_trimmed(const BenderLaneArena *a, size_t u) {
    return u / 64 < a->trim_words && BENDER_ARENA_BIT(a->trim_bits, u);
}

int bender_arena_page_is_free(const BenderLaneArena *a, const void *page) {
    if (NULL == a->base) return 0;
    size_t i = BENDER_ARENA_PAGE_INDEX(a, page);
    return i / 64 < a->free_words && BENDER_ARENA_BIT(a->free_bits, i);
}

int bender_arena_page_is_trimmed(const BenderLaneArena *a, const void *page) {
    if (NULL == a->base || 0 == a->unit) return 0;
    return bender_arena_unit_trimmed(a, (size_t) ((const char *) page - a->base) / a->unit);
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
    a->unit = osp;
    {
        /* macOS default: MADV_FREE_REUSABLE. The G1b-4 bench
         * (bench/results/g1b-trim/README.md) found both methods drop
         * phys_footprint at once, but MAP_FIXED leaves one VM map entry per
         * trimmed run (2056 after 100 fragmented cycles, against 8) and
         * cycles 2.6x slower; it stays selectable for comparison. */
        const char *m = getenv("BENDER_GC_ARENA_TRIM_METHOD");
        a->method = (NULL != m && 0 == strcmp(m, "fixed"))
                    ? BENDER_ARENA_TRIM_FIXED : BENDER_ARENA_TRIM_REUSABLE;
    }
    bender_arena_reg_add(a);
    return 1;
#endif
}

/* G1b: the lowest handed-back page, or NULL. A page in a trimmed unit brings
 * the whole unit back (its other pages stay free, now committed). */
static void *bender_arena_page_reuse(BenderLaneArena *a) {
    for (size_t w = a->free_hint / 64; w < a->free_words; w++) {
        uint64_t x = a->free_bits[w];
        if (0 == x) continue;
        size_t i = w * 64 + (size_t) bender_arena_ctz64(x);
        char *page = a->base + i * BENDER_ARENA_PAGE;
        size_t u = (size_t) (page - a->base) / a->unit;
        if (bender_arena_unit_trimmed(a, u)) {
            if (!bender_arena_os_untrim(a, a->base + u * a->unit, a->unit)) {
                a->commit_fail++;
                return NULL;
            }
            a->trim_bits[u / 64] &= ~((uint64_t) 1 << (u % 64));
            a->trimmed_units--;
            a->untrims++;
        }
        a->free_bits[w] &= ~((uint64_t) 1 << (i % 64));
        a->free_pages--;
        a->free_hint = i + 1;
        return page;
    }
    a->free_hint = a->free_words * 64;
    return NULL;
}

int bender_arena_page_put(BenderLaneArena *a, void *page) {
    size_t i = BENDER_ARENA_PAGE_INDEX(a, page);
    if (!bender_arena_bits_grow(&a->free_bits, &a->free_words, i / 64 + 1)) return 0;
    if (BENDER_ARENA_BIT(a->free_bits, i)) {
        fprintf(stderr, "bender arena: page %p handed back twice\n", page);
        abort();
    }
    a->free_bits[i / 64] |= (uint64_t) 1 << (i % 64);
    a->free_pages++;
    if (i < a->free_hint) a->free_hint = i;
    return 1;
}

/* 1 when every page of unit u is handed back. */
static int bender_arena_unit_free(const BenderLaneArena *a, size_t u, size_t ppu) {
    size_t first = u * ppu;
    if ((first + ppu - 1) / 64 >= a->free_words) return 0;
    if (ppu <= 64 && 64 % ppu == 0) {
        uint64_t mask = (64 == ppu) ? ~(uint64_t) 0 : (((uint64_t) 1 << ppu) - 1) << (first % 64);
        return (a->free_bits[first / 64] & mask) == mask;
    }
    for (size_t i = first; i < first + ppu; i++)
        if (!BENDER_ARENA_BIT(a->free_bits, i)) return 0;
    return 1;
}

/* AI-authored: only account for a run after the OS accepts it. The
 * callback also lets the standalone test inject a refusal without using
 * a global fault flag or altering the OS mappings of live memory. */
static size_t bender_arena_trim_run(BenderLaneArena *a, size_t lo, size_t hi,
                                  int (*os_trim)(BenderLaneArena *, char *, size_t)) {
    size_t units = hi - lo;
    if (!units || !os_trim(a, a->base + lo * a->unit, units * a->unit)) return 0;
    for (size_t u = lo; u < hi; ++u)
        a->trim_bits[u / 64] |= (uint64_t) 1 << (u % 64);
    a->trimmed_units += units;
    a->trims += units;
    return units;
}

static size_t bender_arena_trim_with(BenderLaneArena *a, size_t hot_pages,
                                    int (*os_trim)(BenderLaneArena *, char *, size_t)) {
    if (NULL == a->base || 0 == a->free_pages || 0 == a->unit) return 0;
    size_t ppu = a->unit / BENDER_ARENA_PAGE;
    size_t hot = a->free_pages - a->trimmed_units * ppu;
    if (hot <= hot_pages) return 0;
    size_t budget = (hot - hot_pages) / ppu;
    if (0 == budget) return 0;
    /* Only units wholly below hw: the page above hw in a partial unit is
     * handed out by bumping, without the untrim step. */
    size_t nunits = a->hw / a->unit;
    if (!bender_arena_bits_grow(&a->trim_bits, &a->trim_words, nunits / 64 + 1)) return 0;
    size_t done = 0, run_lo = 0, run_hi = 0;
    for (size_t u = nunits; u-- > 0 && done < budget;) {
        /* Skip a run of units whose pages share an all-busy bitmap word. */
        size_t w = (u * ppu) / 64;
        int take = (w < a->free_words && 0 != a->free_bits[w] &&
                    !bender_arena_unit_trimmed(a, u) && bender_arena_unit_free(a, u, ppu));
        if (take) {
            if (run_hi == run_lo) run_hi = u + 1;
            run_lo = u;
        }
        if (!take || run_hi - run_lo == budget - done) {
            done += bender_arena_trim_run(a, run_lo, run_hi, os_trim);
            run_hi = run_lo = 0;
        }
        if (!take && ppu < 64 && (w >= a->free_words || 0 == a->free_bits[w])) {
            size_t first_u = (w * 64) / ppu;   /* first unit in this word */
            if (first_u < u) u = first_u;      /* loop decrements past it */
        }
    }
    return done + bender_arena_trim_run(a, run_lo, run_hi, os_trim);
}

size_t bender_arena_trim(BenderLaneArena *a, size_t hot_pages) {
    return bender_arena_trim_with(a, hot_pages, bender_arena_os_trim);
}

void *bender_arena_page(BenderLaneArena *a) {
    if (NULL == a->base) return NULL;
    if (a->free_pages > 0) {
        void *p = bender_arena_page_reuse(a);
        if (NULL != p) return p;
    }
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


/* G1c contiguous first-fit runs. Untrim BEFORE exposing a reused page.
 * Every free bit is cleared before pool ownership can be installed. */
void *bender_arena_pages(BenderLaneArena *a, size_t n) {
    if (!n || !a->base || n > a->reserve / BENDER_ARENA_PAGE) return NULL;
    if (n == 1) return bender_arena_page(a);
    size_t run = 0, first = 0, pages = a->hw / BENDER_ARENA_PAGE;
    /* Most density refills have no free run at all. Do not rescan the
     * entire live prefix for each bump: that makes construction quadratic. */
    for (size_t i = a->free_hint; a->free_pages >= n && i < pages; i++) {
        if (i / 64 < a->free_words && BENDER_ARENA_BIT(a->free_bits, i)) {
            if (!run) first = i;
            if (++run == n) {
                for (size_t j = first; j < first + n; j++) {
                    size_t u = j * BENDER_ARENA_PAGE / a->unit;
                    if (bender_arena_unit_trimmed(a, u)) {
                        if (!bender_arena_os_untrim(a, a->base + u * a->unit, a->unit)) {
                            a->commit_fail++;
                            return NULL;
                        }
                        a->trim_bits[u / 64] &= ~((uint64_t) 1 << (u % 64));
                        a->trimmed_units--; a->untrims++;
                    }
                }
                for (size_t j = first; j < first + n; j++)
                    a->free_bits[j / 64] &= ~((uint64_t) 1 << (j % 64));
                a->free_pages -= n;
                /* Earlier smaller holes still matter to single-page get. */
                return a->base + first * BENDER_ARENA_PAGE;
            }
        } else run = 0;
    }
    size_t bytes = n * BENDER_ARENA_PAGE;
    if (bytes > a->reserve - a->hw) return NULL;
    if (a->hw + bytes > a->committed) {
        size_t target = bender_arena_round_up(a->hw + bytes, a->chunk);
        if (target > a->reserve) target = a->reserve;
        if (!bender_arena_os_commit(a->base + a->committed, target - a->committed)) {
            a->commit_fail++; return NULL;
        }
        a->committed = target;
        BenderArenaReg *r = bender_arena_reg_find(a->base);
        if (r) r->committed = target;
    }
    void *p = a->base + a->hw;
    a->hw += bytes;
    return p;
}

int bender_arena_page_is_pool(const BenderLaneArena *a, const void *p) {
    size_t i = BENDER_ARENA_PAGE_INDEX(a, p);
    return a->base && i / 64 < a->pool_words && BENDER_ARENA_BIT(a->pool_bits, i);
}

int bender_arena_pool_claim(BenderLaneArena *a, void *p, size_t n) {
    size_t first = BENDER_ARENA_PAGE_INDEX(a, p);
    if (!bender_arena_bits_grow(&a->pool_bits, &a->pool_words, (first + n - 1) / 64 + 1)) return 0;
    for (size_t i = first; i < first + n; i++) {
        if (BENDER_ARENA_BIT(a->pool_bits, i) || bender_arena_page_is_free(a, a->base + i * BENDER_ARENA_PAGE)) abort();
        a->pool_bits[i / 64] |= (uint64_t) 1 << (i % 64);
    }
    return 1;
}

void bender_arena_pool_put(BenderLaneArena *a, void *p, size_t n) {
    size_t first = BENDER_ARENA_PAGE_INDEX(a, p);
    for (size_t i = first; i < first + n; i++) {
        if (i / 64 >= a->pool_words || !BENDER_ARENA_BIT(a->pool_bits, i)) abort();
        a->pool_bits[i / 64] &= ~((uint64_t) 1 << (i % 64));
        /* Bitmap OOM is fail-safe: never reused/trimmed, no live pointer. */
        (void) bender_arena_page_put(a, a->base + i * BENDER_ARENA_PAGE);
    }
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
    free(a->pool_bits);
    free(a->free_bits);
    free(a->trim_bits);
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
#ifdef __MINGW32__
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
#else
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
#endif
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
