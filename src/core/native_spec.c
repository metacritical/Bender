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

/* AI-authored (S4): runtime support for whole-function specialized
 * executors (tools/native-spec.ben, docs/internals/native-spec-s4.md).
 *
 * An S4 executor runs a loop-free leaf on its own live VM frame from an
 * entry PC to its first exit, with numbers in C doubles and type knowledge
 * from one entry guard. Every slot write is stored through to the frame, so
 * an exit at PC k is exact by construction: the frame already holds exactly
 * the VM's state before k, the polls made so far are charged, and the VM
 * executes k once. The helpers here are the out-of-line parts: the entry
 * guard (everything the VM would do differently from the body -- profiling,
 * breakpoints, a pending overflow, the poll budget) and a pure-key table
 * removal fast path. Every helper refuses without touching any state. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include "vm_gc_gate_impl.h"
#endif

/* Run-time kill switch (BENDER_NATIVE_S4=<mask>, read once by the VM with the
 * other native masks): bit 1 enables S4 bodies, bit 2 the native-to-native
 * continuations into and out of them, bit 4 the executors' direct calls of
 * pure C functions (tools/native-spec-cfun.ben). */
BENDER_API int bender_native_s4 = 7;

/* Test-only rotating deopt point for BENDER_NATIVE_FORCE_DEOPT=2: each entry
 * deopts at the n-th guarded op, n cycling through 1..BENDER_NATIVE_S4_FD_CYCLE.
 * Thread-local so lanes never share the counter. */
#define BENDER_NATIVE_S4_FD_CYCLE 13
static BENDER_THREAD_LOCAL int32_t bender_native_s4_fd_state = 0;

BENDER_API int32_t bender_native_s4_force_budget(void) {
    if (bender_native_force_deopt != 2) return 0;
    bender_native_s4_fd_state = bender_native_s4_fd_state % BENDER_NATIVE_S4_FD_CYCLE + 1;
    return bender_native_s4_fd_state;
}

/* 1 when an S4 body may run from the current (entry) PC with `maxp` polls
 * pre-proven. Mirrors what the body leaves out:
 *  - a recording profiler (call, receiver and edge profiles are VM-only);
 *  - a breakpoint on the fiber (the debugger owns stepping);
 *  - a pending native-stack overflow (every call op raises it first);
 *  - pending arguments or a full frame (the superinstruction container fast
 *    path needs stacktop == stackstart < maxstack, which the body assumes);
 *  - an interrupt due within the body's polls (bender_native_poll_room);
 *  - BENDER_NATIVE_FORCE_DEOPT=1. */
BENDER_API int bender_native_s4_enter_ok(BenderFiber *f, int32_t maxp) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_force_deopt == 1) return 0;
    if (NULL != bender_vm.profile_table) return 0;
    if (f->flags & BENDER_FIBER_BREAKPOINT) return 0;
    if (f->stack_overflowed) return 0;
    if (f->stacktop != f->stackstart || f->stacktop >= f->maxstack) return 0;
    if (maxp > 0 && !bender_native_poll_room(maxp)) return 0;
    return 1;
#else
    (void) f; (void) maxp;
    return 0;
#endif
}

/* AI-authored: a speculative region has no collection checkpoint of its
 * own. Do not consume the pressure oracle's first observation of an epoch
 * here; the actual VM return or fallback checkpoint still owns it. */
BENDER_API int bender_native_machine_enter_ok(BenderFiber *f) {
    return f && f == bender_vm.fiber && !bender_native_force_deopt &&
           bender_native_s4_enter_ok(f, 0) && !vm_gc_due_at(&bender_vm, f);
}

/* AI-authored: check the caller's actual SP against the current mapping,
 * without growing or committing pages. A shared fiber has no private mapping.
 * The physical leaf cannot switch fibers or call out while it uses this room. */
BENDER_API int bender_native_machine_stack_room(BenderFiber *f, uintptr_t sp, size_t bytes) {
    if (!f || f != bender_vm.fiber) return 0;
    uintptr_t base = (uintptr_t)(f->shared_stack ? bender_vm.shared_stack_base : f->native_stack_base);
    uintptr_t usable = (uintptr_t)(f->shared_stack ? bender_vm.shared_stack : f->native_stack);
    uintptr_t low = (uintptr_t)(f->shared_stack ? bender_vm.shared_stack_committed : f->native_stack_committed);
    size_t size = f->shared_stack ? bender_vm.shared_stack_size : f->native_stack_size;
    if (!low) low = usable;
    return base && usable >= base && low >= usable && sp >= low &&
           sp - base < size && bytes <= sp - low;
}

/* `put ds key nil` on a table with a key whose hash and comparison are pure
 * (number, boolean, string, symbol, keyword): exactly bender_put's
 * bender_table_put, which for a nil value is bender_table_remove (a tombstone,
 * no allocation, no barrier). A nil or NaN key is bender_table_put's no-op.
 * Returns 0 without touching anything for every other case. */
BENDER_API int bender_native_table_remove_fast(Bender ds, Bender key, Bender value) {
    if (!bender_checktype(ds, BENDER_TABLE)) return 0;
    if (!bender_checktype(value, BENDER_NIL)) return 0;
    switch (bender_type(key)) {
        case BENDER_NIL:
        case BENDER_NUMBER:
        case BENDER_BOOLEAN:
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            break;
        default:
            return 0;
    }
    bender_table_put(bender_unwrap_table(ds), key, value);
    return 1;
}

/* The existing-key branch of bender_table_put for a bucket the caller has
 * proven holds exactly `key` (S3-lite hint match: a table holds each key at
 * most once, so it is bender_table_find's bucket): the value store and both
 * generational barriers, in bender_table_put's order. */
BENDER_API void bender_native_table_kv_set(BenderTable *t, BenderKV *kv, Bender key, Bender value) {
    kv->value = value;
    bender_gc_barrier_table(t, key);
    bender_gc_barrier_table(t, value);
}
