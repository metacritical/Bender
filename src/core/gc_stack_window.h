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

/* AI-authored: the large tier of fiber value stacks (G2 item 2 of
 * docs/internals/goose-derived-design.md; see
 * docs/internals/fiber-stack-shrink.md).
 *
 * A value stack that reaches BENDER_STACK_WINDOW_MIN_BYTES (32 KiB, or two
 * OS pages if that is larger) moves once into a fixed 1 MiB window of
 * reserved address space. Smaller stacks above the pooled classes stay on
 * malloc/realloc, where a page-granular window would cost more memory (a
 * 3 KiB stack would hold a whole 16 KiB or 64 KiB OS page) and more
 * syscalls than it saves; at the minimum, page rounding costs at most half
 * a stack's size. Growth inside the
 * window only raises the usable size: no copy, the stack address is stable.
 * Shrinking a parked stack in its window gives the pages above the new size
 * back to the OS; releasing a window returns it to a per-VM free list with
 * its pages given back. Windows are carved from 64 MiB chunks reserved on
 * demand, so there is never one mapping per fiber. A stack beyond 1 MiB, or
 * a VM whose window reservation failed, uses malloc as before. Released
 * windows go on a hot list, keeping their resident pages within a bounded
 * budget, until they have sat free through a whole major collection; a
 * window reused soon after release costs no syscall and no page faults.
 * Allocation prefers hot windows; trimmed ones wait on a cold list.
 *
 * Compiled out (plain malloc for large stacks) on 32-bit targets and iOS, and
 * with -DBENDER_NO_STACK_WINDOWS. BENDER_LANE_PAGES=0 also disables it. */

#ifndef BENDER_GC_STACK_WINDOW_H
#define BENDER_GC_STACK_WINDOW_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "arena.h"
#endif

#include <stddef.h>
#include <stdint.h>

#if !defined(BENDER_NO_STACK_WINDOWS) && defined(BENDER_NO_GC_ARENA)
#define BENDER_NO_STACK_WINDOWS 1
#endif

#define BENDER_STACK_WINDOW_BYTES ((size_t) 1 << 20)
#define BENDER_STACK_WINDOW_MIN_BYTES ((size_t) 32 << 10)
#define BENDER_STACK_WINDOWS_PER_CHUNK 64
#define BENDER_STACK_WINDOW_MAX_CHUNKS 256 /* 16 GiB of address space per VM */
/* Shares offset 0 with BenderStackPoolPage.magic (BENDER_POOL_MAGIC), so an
 * allocation handle names its tier by its first word. */
#define BENDER_STACK_WINDOW_MAGIC 0x53574E44u
/* Released windows keep their resident pages on the hot list while the
 * list stays within both bounds; a release past them is trimmed to nothing
 * and goes on the cold list. The budget is per VM. */
#define BENDER_STACK_WINDOW_HOT_BUDGET ((size_t) 16 << 20)
#define BENDER_STACK_WINDOW_HOT_MAX 256

typedef struct BenderStackWindow {
    uint32_t magic;
    int live;
    void *owner;                    /* the BenderSlabState that owns it */
    char *base;
    size_t usable;                  /* bytes the stack may use (>= capacity) */
    size_t dirty;                   /* bytes from base that may be resident */
    size_t reusable;                /* macOS: [dirty, reusable) is MADV_FREE_REUSABLE */
    size_t freed_epoch;             /* major count when it was last released */
    struct BenderStackWindow *next_free;
} BenderStackWindow;

typedef struct BenderStackWindowChunk {
    struct BenderStackWindowChunk *next;
    char *base;
    BenderStackWindow w[BENDER_STACK_WINDOWS_PER_CHUNK];
} BenderStackWindowChunk;

typedef struct BenderStackWindows {
    BenderStackWindowChunk *chunks;
    BenderStackWindow *free;        /* cold: released, nothing resident */
    BenderStackWindow *hot;         /* released, pages resident, newest first */
    size_t nchunks, live, os_page, min_bytes;
    size_t epoch;                   /* majors seen (bender_stack_windows_trim_free) */
    int refused;                    /* a reservation failed: stop trying */
    /* Cumulative counters (debug/arena-stats). */
    size_t allocs, grows_in_place, trims, trimmed_bytes;
    size_t hot_free, hot_bytes;     /* hot list length and resident bytes */
} BenderStackWindows;

#ifndef BENDER_NO_STACK_WINDOWS
/* 1 when `handle` (a fiber's value_stack_page) is a window. */
static inline int bender_stack_window_is(const void *handle) {
    return NULL != handle && BENDER_STACK_WINDOW_MAGIC == *(const uint32_t *) handle;
}

/* A window holding at least `bytes` (<= BENDER_STACK_WINDOW_BYTES), or NULL
 * when none can be had (the caller uses malloc). Never collects. */
BenderStackWindow *bender_stack_window_alloc(BenderStackWindows *ws, void *owner, size_t bytes);
/* Resize in place. Growth commits on demand; shrinking gives the pages above
 * `bytes` back. Returns 0 (nothing changed) when `bytes` exceeds the window
 * or the OS refuses a commit. */
int bender_stack_window_resize(BenderStackWindows *ws, BenderStackWindow *w, size_t bytes);
void bender_stack_window_free(BenderStackWindows *ws, BenderStackWindow *w);
/* At each major: give back the resident pages of windows that have been
 * free since before the previous major. */
void bender_stack_windows_trim_free(BenderStackWindows *ws);
/* Unmap every chunk. Aborts if a window is still live. */
void bender_stack_windows_destroy(BenderStackWindows *ws);
/* 1 when large stacks of `bytes` can use a window in this build. */
/* Smallest stack a window takes: max(32 KiB, 2 OS pages). */
size_t bender_stack_window_min(BenderStackWindows *ws);
static inline int bender_stack_window_fits(BenderStackWindows *ws, size_t bytes) {
    return bytes <= BENDER_STACK_WINDOW_BYTES && bytes >= bender_stack_window_min(ws) &&
        (NULL != ws->hot || NULL != ws->free ||
            (!ws->refused && ws->nchunks < BENDER_STACK_WINDOW_MAX_CHUNKS));
}
#endif /* BENDER_NO_STACK_WINDOWS */

#endif
