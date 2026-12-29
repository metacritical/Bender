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

/* AI-authored: 1 MiB value-stack windows (see gc_stack_window.h).
 *
 * OS layer, per platform:
 * - POSIX: a chunk is one PROT_READ|PROT_WRITE, MAP_NORESERVE anonymous
 *   mapping; pages become resident on first touch. Trim is
 *   madvise(MADV_DONTNEED) on Linux and MADV_FREE_REUSABLE on macOS (paired
 *   with MADV_FREE_REUSE before the range is used again), the same methods
 *   as the slab arena (arena.c).
 * - Windows: a chunk is MEM_RESERVE; a window commits as its usable size
 *   grows and MEM_DECOMMITs on trim, so a trimmed page is never touched.
 * Only the owning VM thread touches its windows. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "gc_stack_window.h"
#endif

#ifndef BENDER_NO_STACK_WINDOWS

#include <stdlib.h>
#include <string.h>

#ifdef BENDER_WINDOWS
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

#ifndef MAP_ANONYMOUS
#  ifdef MAP_ANON
#    define MAP_ANONYMOUS MAP_ANON
#  endif
#endif
#ifndef MAP_NORESERVE
#  define MAP_NORESERVE 0
#endif

#if defined(__SANITIZE_ADDRESS__)
#  define BENDER_SW_ASAN 1
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define BENDER_SW_ASAN 1
#  endif
#endif
#ifdef BENDER_SW_ASAN
#include <sanitizer/asan_interface.h>
#define BENDER_SW_POISON(p, n) ASAN_POISON_MEMORY_REGION((p), (n))
#define BENDER_SW_UNPOISON(p, n) ASAN_UNPOISON_MEMORY_REGION((p), (n))
#else
#define BENDER_SW_POISON(p, n) ((void) 0)
#define BENDER_SW_UNPOISON(p, n) ((void) 0)
#endif

#define BENDER_SW_CHUNK_BYTES (BENDER_STACK_WINDOW_BYTES * BENDER_STACK_WINDOWS_PER_CHUNK)

static size_t bender_sw_os_page(void) {
#ifdef BENDER_WINDOWS
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return (size_t) si.dwPageSize;
#else
    long p = sysconf(_SC_PAGESIZE);
    return (p > 0) ? (size_t) p : 4096;
#endif
}

static char *bender_sw_os_reserve(size_t n) {
#ifdef BENDER_WINDOWS
    return (char *) VirtualAlloc(NULL, n, MEM_RESERVE, PAGE_NOACCESS);
#else
    void *p = mmap(NULL, n, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return (MAP_FAILED == p) ? NULL : (char *) p;
#endif
}

static void bender_sw_os_unreserve(char *p, size_t n) {
#ifdef BENDER_WINDOWS
    (void) n;
    VirtualFree(p, 0, MEM_RELEASE);
#else
    munmap(p, n);
#endif
}

/* Make [p, p+n) usable after it was untouched or trimmed. */
static int bender_sw_os_use(BenderStackWindow *w, char *p, size_t n) {
#ifdef BENDER_WINDOWS
    (void) w;
    return NULL != VirtualAlloc(p, n, MEM_COMMIT, PAGE_READWRITE);
#elif defined(__APPLE__) && defined(MADV_FREE_REUSE)
    /* Only pages trimmed earlier need REUSE: [dirty, reusable). */
    size_t off = (size_t) (p - w->base);
    if (off < w->reusable) {
        size_t end = off + n < w->reusable ? off + n : w->reusable;
        madvise(p, end - off, MADV_FREE_REUSE);
        if (end == w->reusable) w->reusable = 0;
    }
    return 1;
#else
    (void) w; (void) p; (void) n;
    return 1;
#endif
}

/* Give [p, p+n) back to the OS; the range stays reserved. */
static void bender_sw_os_trim(BenderStackWindow *w, char *p, size_t n) {
#if defined(BENDER_WINDOWS)
    (void) w;
    VirtualFree(p, n, MEM_DECOMMIT);
#elif defined(__APPLE__) && defined(MADV_FREE_REUSABLE)
    if (0 == madvise(p, n, MADV_FREE_REUSABLE)) {
        size_t end = (size_t) (p - w->base) + n;
        if (end > w->reusable) w->reusable = end;
    }
#elif defined(MADV_DONTNEED)
    (void) w;
    madvise(p, n, MADV_DONTNEED);
#else
    (void) w; (void) p; (void) n;
#endif
}

static size_t bender_sw_round(size_t n, size_t q) {
    return (n + q - 1) / q * q;
}

size_t bender_stack_window_min(BenderStackWindows *ws) {
    if (0 == ws->min_bytes) {
        if (0 == ws->os_page) ws->os_page = bender_sw_os_page();
        size_t two = 2 * ws->os_page;
        ws->min_bytes = two > BENDER_STACK_WINDOW_MIN_BYTES ? two : BENDER_STACK_WINDOW_MIN_BYTES;
    }
    return ws->min_bytes;
}

static int bender_sw_add_chunk(BenderStackWindows *ws, void *owner) {
    if (ws->refused || ws->nchunks >= BENDER_STACK_WINDOW_MAX_CHUNKS) return 0;
    BenderStackWindowChunk *c = malloc(sizeof(BenderStackWindowChunk));
    if (NULL == c) return 0;
    c->base = bender_sw_os_reserve(BENDER_SW_CHUNK_BYTES);
    if (NULL == c->base) {
        free(c);
        ws->refused = 1;
        return 0;
    }
    if (0 == ws->os_page) ws->os_page = bender_sw_os_page();
    BENDER_SW_POISON(c->base, BENDER_SW_CHUNK_BYTES);
    /* Push in reverse so the lowest window is handed out first. */
    for (int i = BENDER_STACK_WINDOWS_PER_CHUNK - 1; i >= 0; i--) {
        BenderStackWindow *w = &c->w[i];
        memset(w, 0, sizeof(*w));
        w->magic = BENDER_STACK_WINDOW_MAGIC;
        w->owner = owner;
        w->base = c->base + (size_t) i * BENDER_STACK_WINDOW_BYTES;
        w->next_free = ws->free;
        ws->free = w;
    }
    c->next = ws->chunks;
    ws->chunks = c;
    ws->nchunks++;
    return 1;
}

/* Give back the whole pages above `keep` bytes (rounded up to a page). */
static void bender_sw_release_above(BenderStackWindows *ws, BenderStackWindow *w, size_t keep) {
    keep = bender_sw_round(keep, ws->os_page);
    if (w->dirty > keep) {
        bender_sw_os_trim(w, w->base + keep, w->dirty - keep);
        ws->trims++;
        ws->trimmed_bytes += w->dirty - keep;
        w->dirty = keep;
    }
}

/* Lower the usable size to `bytes`, giving back whole pages above it. */
static void bender_sw_trim_to(BenderStackWindows *ws, BenderStackWindow *w, size_t bytes) {
    bender_sw_release_above(ws, w, bytes);
    if (bytes < w->usable) BENDER_SW_POISON(w->base + bytes, w->usable - bytes);
    w->usable = bytes;
}

int bender_stack_window_resize(BenderStackWindows *ws, BenderStackWindow *w, size_t bytes) {
    if (bytes > BENDER_STACK_WINDOW_BYTES) return 0;
    if (bytes <= w->usable) {
        bender_sw_trim_to(ws, w, bytes);
        return 1;
    }
    size_t need = bender_sw_round(bytes, ws->os_page);
    if (need > w->dirty) {
        if (!bender_sw_os_use(w, w->base + w->dirty, need - w->dirty)) return 0;
        w->dirty = need;
    }
    BENDER_SW_UNPOISON(w->base + w->usable, bytes - w->usable);
    w->usable = bytes;
    return 1;
}

BenderStackWindow *bender_stack_window_alloc(BenderStackWindows *ws, void *owner, size_t bytes) {
    if (bytes > BENDER_STACK_WINDOW_BYTES) return NULL;
    /* Hot first: its pages are still resident (no REUSE, no faults). */
    BenderStackWindow **list = NULL != ws->hot ? &ws->hot : &ws->free;
    if (NULL == *list) {
        if (!bender_sw_add_chunk(ws, owner)) return NULL;
        list = &ws->free;
    }
    BenderStackWindow *w = *list;
    if (w->owner != owner || w->live || w->usable) abort();
    size_t was_dirty = w->dirty;
    if (!bender_stack_window_resize(ws, w, bytes)) return NULL;
    if (list == &ws->hot) {
        ws->hot_free--;
        ws->hot_bytes -= was_dirty;
    }
    *list = w->next_free;
    w->next_free = NULL;
    w->live = 1;
    ws->live++;
    ws->allocs++;
    return w;
}

void bender_stack_window_free(BenderStackWindows *ws, BenderStackWindow *w) {
    if (w->magic != BENDER_STACK_WINDOW_MAGIC || !w->live) abort();
    /* Within the hot budget, keep every resident page for a quick reuse
     * (malloc's caches do the same for the stacks below the window minimum);
     * the pages go once the window has sat free through a whole major
     * (bender_stack_windows_trim_free). Past the budget, give everything
     * back now. On Windows a hot window stays committed, so reuse never
     * touches a decommitted page: dirty is exactly the committed prefix. */
    int hot = ws->hot_free < BENDER_STACK_WINDOW_HOT_MAX &&
              ws->hot_bytes + w->dirty <= BENDER_STACK_WINDOW_HOT_BUDGET;
    if (!hot) bender_sw_release_above(ws, w, 0);
    if (0 == w->dirty) hot = 0;
    w->freed_epoch = ws->epoch;
    BENDER_SW_POISON(w->base, w->usable);
    w->usable = 0;
    w->live = 0;
    if (hot) {
        w->next_free = ws->hot;
        ws->hot = w;
        ws->hot_free++;
        ws->hot_bytes += w->dirty;
    } else {
        w->next_free = ws->free;
        ws->free = w;
    }
    ws->live--;
}

void bender_stack_windows_trim_free(BenderStackWindows *ws) {
    ws->epoch++;
    /* Only the hot list (at most BENDER_STACK_WINDOW_HOT_MAX entries) is
     * walked. A window released before the previous major has been idle for
     * a whole cycle: trim it and move it to the cold list. */
    BenderStackWindow **link = &ws->hot;
    while (NULL != *link) {
        BenderStackWindow *w = *link;
        if (w->freed_epoch + 1 < ws->epoch) {
            *link = w->next_free;
            ws->hot_free--;
            ws->hot_bytes -= w->dirty;
            bender_sw_release_above(ws, w, 0);
            w->next_free = ws->free;
            ws->free = w;
        } else {
            link = &w->next_free;
        }
    }
}

void bender_stack_windows_destroy(BenderStackWindows *ws) {
    if (ws->live) abort();
    while (ws->chunks) {
        BenderStackWindowChunk *c = ws->chunks;
        ws->chunks = c->next;
        BENDER_SW_UNPOISON(c->base, BENDER_SW_CHUNK_BYTES);
        bender_sw_os_unreserve(c->base, BENDER_SW_CHUNK_BYTES);
        free(c);
    }
    ws->free = NULL;
    ws->hot = NULL;
    ws->hot_free = ws->hot_bytes = 0;
    ws->nchunks = 0;
}

#endif /* BENDER_NO_STACK_WINDOWS */
