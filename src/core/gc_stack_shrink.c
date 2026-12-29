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

/* AI-authored: shrink the value stacks of parked fibers (G2 item 3 of
 * docs/internals/goose-derived-design.md; see
 * docs/internals/fiber-stack-shrink.md).
 *
 * A fiber that recursed deeply once keeps the capacity it grew to for as long
 * as it lives. A parked process after a 300-frame excursion held a ~48 KiB
 * value stack, 20x the rest of its footprint. At the end of every major
 * collection, after the sweep, each census fiber that is parked with no live
 * C frames and whose capacity exceeds four times its live extent is copied
 * down to a stack twice its live extent (a pooled class when that fits), or
 * trimmed in place in its window. Stacks above 1 MiB (huge malloc blocks)
 * are not shrunk: see bender_stack_shrink_eligible.
 *
 * Why this is safe:
 * - Only [0, stacktop) is live (frames, slots and pushed arguments; GC
 *   marking and marshal read nothing beyond it). Every reference into the
 *   stack is an index (frame, stackstart, env offset), as for growth.
 * - The fiber is suspended (PENDING or USER0-9) with suspend_mode == 0: it
 *   returned to its trampoline, so no C frame (VM loop, native executor,
 *   cfunction argv) holds an interior pointer into its stack. Swap-suspended
 *   fibers (suspend_mode 1), the running fiber and its resume chain (ALIVE),
 *   NEW, DEBUG, DEAD and ERROR fibers are left alone.
 * - Collections run only at VM and native safepoints and explicit collect
 *   calls, never inside the C helpers that index another fiber's stack
 *   (debug/stack, marshal, fiber reset), so none of them can observe the
 *   move.
 * - The resize path is the existing growth path (pool, window or malloc), so
 *   allocation handles, HEAP_VERIFY's pool audit and ASan poisoning keep
 *   their invariants. Nothing here allocates GC memory or collects.
 *
 * Compile with -DBENDER_NO_STACK_SHRINK to remove the pass. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "fiber.h"
#include "gc_stack_window.h"
#endif

#ifndef BENDER_NO_STACK_SHRINK
/* Shrink when capacity > SHRINK_RATIO * max(live, BENDER_STACK_SHRINK_FLOOR).
 * The floor is the smallest pooled class (32 slots), so a fiber already in
 * the smallest class is never touched. The target keeps 2x the live extent:
 * a fiber that resumes and goes deeper than that regrows by the usual
 * doubling. */
#define BENDER_STACK_SHRINK_RATIO 4
#define BENDER_STACK_SHRINK_FLOOR 32
/* Largest stack considered: the window size (1 MiB). */
#define BENDER_STACK_SHRINK_MAX_BYTES ((size_t) 1 << 20)

/* The target capacity for a fiber whose live extent is `live` slots: twice
 * the live extent, rounded up to a power of two, at least the floor. Powers
 * of two from 32 to 256 slots are exactly the pooled classes. */
static int32_t bender_stack_shrink_target(int32_t live) {
    int64_t want = 2 * (int64_t) live;
    int64_t cap = BENDER_STACK_SHRINK_FLOOR;
    while (cap < want) cap <<= 1;
    return cap > INT32_MAX ? INT32_MAX : (int32_t) cap;
}

static int bender_stack_shrink_parked_status(BenderFiberStatus s) {
    return s == BENDER_STATUS_PENDING ||
           (s >= BENDER_STATUS_USER0 && s <= BENDER_STATUS_USER9);
}

/* 1 when `f` may have its value stack moved right now (see the header). */
static int bender_stack_shrink_eligible(const BenderFiber *f) {
    if (f == bender_vm.fiber || f == bender_vm.root_fiber) return 0;
    if (0 != f->suspend_mode) return 0;
    if (!bender_stack_shrink_parked_status(bender_fiber_status((BenderFiber *) f))) return 0;
    /* Stacks past the window size live in huge malloc blocks. The system
     * allocator may keep a freed huge block resident (macOS caches them,
     * even through malloc_zone_pressure_relief), and a regrowth then
     * allocates fresh memory on top: shrinking would raise the footprint,
     * not lower it. Those keep their capacity, as before. */
    if ((size_t) f->capacity * sizeof(Bender) > BENDER_STACK_SHRINK_MAX_BYTES) return 0;
    int32_t live = f->stacktop > BENDER_STACK_SHRINK_FLOOR ? f->stacktop : BENDER_STACK_SHRINK_FLOOR;
    return (int64_t) f->capacity > (int64_t) BENDER_STACK_SHRINK_RATIO * live;
}

/* Copy one eligible fiber's stack down. Returns the capacity bytes released
 * (what reaches the OS depends on the allocator; see the eligibility rule). */
static size_t bender_stack_shrink_one(BenderFiber *f) {
    int32_t target = bender_stack_shrink_target(f->stacktop);
    if (target >= f->capacity) return 0;
    size_t released = (size_t) (f->capacity - target) * sizeof(Bender);
    bender_fiber_stack_resize(f, target);
    f->capacity = target;
    return released;
}
#endif /* BENDER_NO_STACK_SHRINK */

BENDERGC_PRIVATE void bender_stack_shrink_parked(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
#ifndef BENDER_NO_STACK_SHRINK
    for (size_t i = 0; i < ss->fibers_count; i++) {
        BenderFiber *f = ss->fibers[i];
        if (!bender_stack_shrink_eligible(f)) continue;
        size_t released = bender_stack_shrink_one(f);
        if (released) {
            ss->stack_shrinks++;
            ss->stack_shrink_bytes += released;
        }
    }
#endif
#ifndef BENDER_NO_STACK_WINDOWS
    /* Released windows kept a small resident head for quick reuse; a major
     * is the point where an idle head goes back too. */
    bender_stack_windows_trim_free(&ss->stack_windows);
#endif
}
