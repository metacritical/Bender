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


/* AI-authored module split: the fiber stack pool. The stack size class, the
 * available-page lists, stack allocation, freeing and resizing over the lane
 * pages, and the pool accounting check. Moved verbatim from src/core/gc.c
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
#include "gc_stack_window.h"
#endif

static int bender_stack_class(size_t bytes) {
    for (int c = 0; c < BENDER_STACK_POOL_CLASSES; c++)
        if (bytes <= ((size_t) 256 << c)) return c;
    return -1;
}

static void bender_stack_avail_remove(BenderSlabState *ss, BenderStackPoolPage *p) {
    if (p->avail_prev) p->avail_prev->avail_next = p->avail_next;
    else ss->stack_avail[p->cls] = p->avail_next;
    if (p->avail_next) p->avail_next->avail_prev = p->avail_prev;
    p->avail_next = p->avail_prev = NULL;
}

static void bender_stack_avail_add(BenderSlabState *ss, BenderStackPoolPage *p) {
    p->avail_prev = NULL;
    p->avail_next = ss->stack_avail[p->cls];
    if (p->avail_next) p->avail_next->avail_prev = p;
    ss->stack_avail[p->cls] = p;
}

/* AI-authored large tier: a stack of at least the window minimum (32 KiB)
 * takes a 1 MiB window when one can be had (gc_stack_window.h); everything
 * else above the pooled classes uses malloc as before. */
static Bender *bender_stack_large_alloc(BenderSlabState *ss, size_t bytes, void **handle) {
#ifndef BENDER_NO_STACK_WINDOWS
    if (ss->lane_pages_on && bender_stack_window_fits(&ss->stack_windows, bytes)) {
        BenderStackWindow *w = bender_stack_window_alloc(&ss->stack_windows, ss, bytes);
        if (NULL != w) {
            *handle = w;
            return (Bender *) w->base;
        }
    }
#else
    (void) ss;
#endif
    *handle = NULL;
    return bender_malloc(bytes);
}

Bender *bender_fiber_stack_alloc(int32_t capacity, void **handle) {
    BenderSlabState *ss = bender_slab_state();
    size_t bytes = (size_t) capacity * sizeof(Bender);
    int cls = ss->lane_pages_on ? bender_stack_class(bytes) : -1;
    *handle = NULL;
    if (cls < 0) return ss->lane_pages_on ? bender_stack_large_alloc(ss, bytes, handle) : bender_malloc(bytes);
    BenderStackPoolPage *p = ss->stack_avail[cls];
    if (!p) {
        p = bender_lane_page_get(BENDER_STACK_POOL_PAGES, 0);
        if (!p) return bender_malloc(bytes); /* backend refusal is fail-safe */
        memset(p, 0, sizeof(*p));
        p->magic = BENDER_POOL_MAGIC;
        p->cls = cls;
        p->slots = (BENDER_STACK_POOL_PAGES * BENDER_ARENA_PAGE - BENDER_STACK_POOL_OFFSET) / (256 << cls);
        p->owner = ss;
        p->next = ss->stack_pages;
        if (p->next) p->next->prev = p;
        ss->stack_pages = p;
        bender_stack_avail_add(ss, p);
        BENDER_SLAB_POISON((char *) p + BENDER_STACK_POOL_OFFSET,
                BENDER_STACK_POOL_PAGES * BENDER_ARENA_PAGE - BENDER_STACK_POOL_OFFSET);
    }
    int slot = 0;
    while (p->used & ((uint64_t) 1 << slot)) slot++;
    if (slot >= p->slots) abort();
    p->used |= (uint64_t) 1 << slot;
    p->count++; ss->stack_slots++;
    if (p->count == p->slots) bender_stack_avail_remove(ss, p);
    Bender *data = (Bender *) ((char *) p + BENDER_STACK_POOL_OFFSET + ((size_t) slot * (256 << cls)));
    BENDER_SLAB_UNPOISON(data, (size_t) 256 << cls);
    *handle = p;
    return data;
}

void bender_fiber_stack_free(Bender *data, void *handle) {
    if (!handle) { bender_free(data); return; }
    BenderSlabState *ss = bender_slab_state();
#ifndef BENDER_NO_STACK_WINDOWS
    if (bender_stack_window_is(handle)) {
        BenderStackWindow *w = handle;
        if (w->owner != ss || (char *) data != w->base) abort();
        bender_stack_window_free(&ss->stack_windows, w);
        return;
    }
#endif
    BenderStackPoolPage *p = handle;
    if (p->magic != BENDER_POOL_MAGIC || p->owner != ss) abort();
    size_t bytes = (size_t) 256 << p->cls;
    size_t off = (size_t) ((char *) data - (char *) p - BENDER_STACK_POOL_OFFSET);
    size_t slot = off / bytes;
    if (off % bytes || slot >= (size_t) p->slots || !(p->used & ((uint64_t) 1 << slot))) abort();
    if (p->count == p->slots) bender_stack_avail_add(ss, p);
    p->used &= ~((uint64_t) 1 << slot);
    p->count--; ss->stack_slots--;
    BENDER_SLAB_POISON(data, bytes);
    if (!p->count) {
        /* No slot pointer or freelist link may survive backend put. */
        bender_stack_avail_remove(ss, p);
        if (p->prev) p->prev->next = p->next;
        else ss->stack_pages = p->next;
        if (p->next) p->next->prev = p->prev;
        BENDER_SLAB_UNPOISON(p, BENDER_STACK_POOL_PAGES * BENDER_ARENA_PAGE);
        p->magic = 0;
        bender_lane_page_put(p, BENDER_STACK_POOL_PAGES);
    }
}

void bender_fiber_stack_resize(BenderFiber *f, int32_t capacity) {
    BenderSlabState *ss = bender_slab_state();
    size_t bytes = (size_t) capacity * sizeof(Bender);
    int cls = bender_stack_class(bytes);
#ifndef BENDER_NO_STACK_WINDOWS
    /* Inside a window, a resize that stays window-sized moves no data:
     * growth raises the usable size, shrinking gives pages back. Going below
     * the window minimum (to a pooled class or malloc), past the window, or
     * a refused commit copies as below. */
    if (bender_stack_window_is(f->value_stack_page) &&
            bytes >= bender_stack_window_min(&ss->stack_windows) &&
            bender_stack_window_resize(&ss->stack_windows, f->value_stack_page, bytes)) {
        if (capacity > f->capacity) ss->stack_windows.grows_in_place++;
        return;
    }
    /* Malloc stacks keep realloc unless a window can take them. */
    if (!f->value_stack_page && (!ss->lane_pages_on ||
            (cls < 0 && !bender_stack_window_fits(&ss->stack_windows, bytes)))) {
#else
    if (!f->value_stack_page && (!ss->lane_pages_on || cls < 0)) {
#endif
        Bender *data = bender_realloc(f->data, bytes);
        if (!data) BENDER_OUT_OF_MEMORY;
        f->data = data;
        return;
    }
    void *page;
    Bender *data = bender_fiber_stack_alloc(capacity, &page);
    if (!data) BENDER_OUT_OF_MEMORY;
    int32_t count = capacity < f->capacity ? capacity : f->capacity;
    if (count) memcpy(data, f->data, (size_t) count * sizeof(Bender));
    bender_fiber_stack_free(f->data, f->value_stack_page);
    f->data = data;
    f->value_stack_page = page;
}

/* Audit includes dead-but-unswept census fibers. A one-to-one recount proves
 * every occupied slot has exactly one fiber; returned pages have NO list
 * node, free slot link or fiber handle. Runs at every HEAP_VERIFY boundary. */
BENDERGC_PRIVATE void bender_stack_pool_verify(BenderSlabState *ss, const char *where) {
    if (!ss) return;
    size_t live = 0, raw_pages = 0, arena_pages = 0, windows = 0;
    /* Exact live run membership, including arena-off aligned fallback. */
    for (BenderLaneRun *r = ss->pool_runs; r; r = r->next) {
        if (r->next && r->next->prev != r) abort();
        raw_pages += r->pages;
        if (BENDER_SLAB_IN_ARENA(ss, r->base)) {
            arena_pages += r->pages;
            for (size_t i = 0; i < r->pages; i++) {
                char *page = (char *) r->base + i * BENDER_ARENA_PAGE;
                if (!bender_arena_page_is_pool(&ss->arena, page) ||
                        bender_arena_page_is_free(&ss->arena, page) ||
                        bender_arena_page_is_trimmed(&ss->arena, page)) abort();
            }
        }
    }
    size_t bits = 0;
    for (size_t w = 0; w < ss->arena.pool_words; w++) {
        uint64_t x = ss->arena.pool_bits[w];
        while (x) { bits++; x &= x - 1; }
    }
    if (raw_pages != ss->pool_stats.pages || arena_pages != ss->pool_stats.arena_pages ||
            raw_pages - arena_pages != ss->pool_stats.fallback_pages || bits != arena_pages) abort();
    for (BenderStackPoolPage *p = ss->stack_pages; p; p = p->next) {
        if (p->magic != BENDER_POOL_MAGIC || p->owner != ss || p->count <= 0 || p->count > p->slots) abort();
        if (p->next && p->next->prev != p) abort();
        p->seen = 0;
        if (BENDER_SLAB_IN_ARENA(ss, p)) {
            for (size_t i = 0; i < BENDER_STACK_POOL_PAGES; i++) {
                char *raw = (char *) p + i * BENDER_ARENA_PAGE;
                if (!bender_arena_page_is_pool(&ss->arena, raw) ||
                    bender_arena_page_is_free(&ss->arena, raw) ||
                    bender_arena_page_is_trimmed(&ss->arena, raw)) abort();
            }
        }
    }
    for (size_t i = 0; i < ss->fibers_count; i++) {
        BenderFiber *f = ss->fibers[i];
        BenderStackPoolPage *p = f->value_stack_page;
        if (!p) continue;
#ifndef BENDER_NO_STACK_WINDOWS
        if (bender_stack_window_is(p)) {
            BenderStackWindow *w = (BenderStackWindow *) p;
            if (w->owner != ss || !w->live || (char *) f->data != w->base ||
                    (size_t) f->capacity * sizeof(Bender) > w->usable ||
                    w->usable > BENDER_STACK_WINDOW_BYTES) abort();
            windows++;
            continue;
        }
#endif
        if (p->magic != BENDER_POOL_MAGIC || p->owner != ss) abort();
        size_t bytes = (size_t) 256 << p->cls;
        size_t off = (size_t) ((char *) f->data - (char *) p - BENDER_STACK_POOL_OFFSET);
        size_t slot = off / bytes;
        if (off % bytes || slot >= (size_t) p->slots || (size_t) f->capacity * sizeof(Bender) > bytes) abort();
        uint64_t bit = (uint64_t) 1 << slot;
        if (!(p->used & bit) || (p->seen & bit)) abort();
        p->seen |= bit; live++;
    }
    size_t available = 0, expected = 0;
    for (BenderStackPoolPage *p = ss->stack_pages; p; p = p->next) {
        int count = 0;
        for (uint64_t x = p->used; x; x &= x - 1) count++;
        if (count != p->count) abort();
        if (p->seen != p->used) {
            fprintf(stderr, "stack-pool(%s): occupied slots disagree with fiber census\n", where);
            abort();
        }
        if (p->count < p->slots) expected++;
    }
    for (int c = 0; c < BENDER_STACK_POOL_CLASSES; c++) {
        BenderStackPoolPage *prev = NULL;
        for (BenderStackPoolPage *p = ss->stack_avail[c]; p; p = p->avail_next) {
            if (p->avail_prev != prev || p->cls != c || p->count >= p->slots || !p->count) abort();
            prev = p;
            if (++available > expected) abort();
        }
    }
    if (available != expected || live != ss->stack_slots) abort();
#ifndef BENDER_NO_STACK_WINDOWS
    /* Every live window belongs to exactly one census fiber (a window holds
     * one stack, data == base), and free windows are not live. */
    if (windows != ss->stack_windows.live) {
        fprintf(stderr, "stack-pool(%s): live windows disagree with fiber census\n", where);
        abort();
    }
    /* Cold windows hold nothing resident; the hot list's length and resident
     * bytes match its counters and stay within the hot bounds. */
    for (BenderStackWindow *w = ss->stack_windows.free; w; w = w->next_free)
        if (w->magic != BENDER_STACK_WINDOW_MAGIC || w->live || w->usable ||
                w->owner != ss || w->dirty) abort();
    size_t hot_n = 0, hot_bytes = 0;
    for (BenderStackWindow *w = ss->stack_windows.hot; w; w = w->next_free) {
        if (w->magic != BENDER_STACK_WINDOW_MAGIC || w->live || w->usable ||
                w->owner != ss || !w->dirty || w->dirty > BENDER_STACK_WINDOW_BYTES) abort();
        hot_n++;
        hot_bytes += w->dirty;
    }
    if (hot_n != ss->stack_windows.hot_free || hot_bytes != ss->stack_windows.hot_bytes ||
            hot_n > BENDER_STACK_WINDOW_HOT_MAX ||
            hot_bytes > BENDER_STACK_WINDOW_HOT_BUDGET) {
        fprintf(stderr, "stack-pool(%s): hot window list disagrees with its counters\n", where);
        abort();
    }
#else
    (void) windows;
#endif
}
