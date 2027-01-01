/* AI-authored: allocation transaction for the standalone lexical branch
 * adapter. The adapter owns bytecode identity, the scalar body and the poll. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "native_activation_v2.h"
#include "native_frame.h"
#include "native_registry_internal.h"
#include "gc_internal.h"
#include "gc_fast.h"
#include "vm_gc_gate_impl.h"
#endif
#include <bender-native-helper.h>

/* AOT code and the linked runtime can have different barrier policies.
 * Even an immediate overwrite is observable in a full-barrier runtime. */
BENDER_API int bender_native_array_elision_ok(void) {
#if defined(BENDER_NATIVE_EXECUTORS) && !BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE && \
    !BENDER_GC_PRESSURE_ORACLE && !defined(BENDER_NATIVE_RETIRE_HOOK) && \
    !defined(BENDER_NATIVE_COMMIT_PROBE)
    return 1;
#else
    return 0;
#endif
}

/* Debug funcframe can refresh/reallocate an otherwise sufficient VM stack. */
#if defined(BENDER_NATIVE_EXECUTORS) && !BENDER_NURSERY_PAGES && \
        !BENDER_GC_PRESSURE_ORACLE && !defined(BENDER_NATIVE_V2_TEST) && !defined(BENDER_DEBUG)
#define BENDER_BRANCH_COMMIT_SUPPORTED 1

static int branch_below_limit(size_t pressure, size_t limit, size_t margin) {
    return margin < limit && pressure < limit - margin;
}

/* Both admissions require an ordinary, unobserved VM frame. Only a branch
 * which creates closures needs a budget for future allocation pressure.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static int native_speculation_context_ok(BenderFiber *f) {
    BenderVM *vm = &bender_vm;
    /* A PUSH2 hook can observe the otherwise skippable checkpoint or force
     * collection. Check the runtime's translation unit, not generated C. */
    if (bender_native_vm_gate_hook || vm->native_stepping) return 0;
    /* Even an unrelated attachment enables argument/frame hooks. A frame
     * record can still need retiring once the last attachment disappears. */
    if (NV2_FRAME_ENABLED() || nv2_count_load(&nv2_frame_total)) return 0;
    return f && f == vm->fiber && !f->proc && !f->heap_strict && !f->stack_overflowed &&
           !vm->gc_alloc_ctx && !vm->work_sites;
}
#endif

/* A fixed-slot, nonallocating leaf may omit its real frame only if both
 * frame checkpoints are unobservable. AI-authored by OpenAI GPT-6.2 Astra. */
int bender_native_call_frame_room(BenderFiber *f, int32_t slots, int32_t argc) {
#ifdef BENDER_BRANCH_COMMIT_SUPPORTED
    if (!native_speculation_context_ok(f) || !bender_vm.native_calls_ok ||
            bender_native_work_counting || bender_native_force_deopt ||
            bender_vm.profile_table || (f->flags & BENDER_FIBER_BREAKPOINT) ||
            (int64_t) f->stacktop - f->stackstart != argc || argc < 0 || slots < 1)
        return 0;
    int64_t end = (int64_t)f->stacktop + slots + BENDER_FRAME_SIZE;
    return end <= f->capacity && end <= f->maxstack && !vm_gc_due_at(&bender_vm, f);
#else
    (void)f; (void)slots; (void)argc;
    return 0;
#endif
}

int bender_native_leaf_frame_room(BenderFiber *f, int32_t slots) {
    return bender_native_call_frame_room(f, slots, 0);
}

/* This stricter gate is applied after array_write_ok has checked identity,
 * CPU stack room and barrier policy. A retained region does not allocate
 * but it can elide many frames and must refuse all observers.
 * AI-authored by OpenAI GPT-6.3 Astra. */
BENDER_API int bender_native_retained_room(BenderFiber *f, int32_t slots) {
#if defined(BENDER_BRANCH_COMMIT_SUPPORTED) && !defined(BENDER_NATIVE_RETIRE_CENSUS) && \
        !defined(BENDER_ALLOC_COUNT) && !BENDER_NATIVE_DIVIDE_AVAILABLE
    bender_native_calls_refresh();
    /* Record-sensitive callers expose every intervening CALL or PUT PC. */
    return (bender_native_s1a & 1) && slots <= 64 && bender_native_leaf_frame_room(f, slots) &&
           !bender_native_defers_pc(f);
#else
    (void)f; (void)slots;
    return 0;
#endif
}

/* No observer can enter the borrowed region. Publish only completed
 * call edges at its single exit. AI-authored by OpenAI GPT-6.3 Astra. */
BENDER_API void bender_native_retained_account(unsigned calls) {
#ifdef BENDER_NATIVE_EXECUTORS
    bender_vm.native_continuations += calls;
#else
    (void)calls;
#endif
}

/* The exact writer only stages immediate cells in fixed native storage.
 * Revalidate the live descriptor before the last pressure check. A cold
 * attachment also preserves the original refusal when GC is already due.
 * AI-authored by OpenAI GPT-6.3 Astra. */
BENDER_API int bender_native_array_write_ok(BenderFiber *f, Bender callee,
        const BenderNativeCode *code, int32_t argc, uintptr_t sp) {
#ifdef BENDER_BRANCH_COMMIT_SUPPORTED
    if (!bender_native_array_elision_ok() || !native_speculation_context_ok(f) ||
            !bender_native_machine_stack_room(f, sp, 32u * 1024u) ||
            bender_native_force_deopt || !bender_checktype(callee, BENDER_FUNCTION) ||
            !code || (int64_t) f->capacity - f->stackstart < (int64_t) code->slotcount + BENDER_FRAME_SIZE)
        return 0;
    BenderFuncDef *def = bender_unwrap_function(callee)->def;
    if (!def) return 0;
    if (!def->native_code && def->native_attach_gen != bender_native_registry_generation()) {
        /* Registry lookup snapshots up to the registry limit on the
         * native stack. Leave the ordinary 32 KiB free beyond the snapshot.
         * AI-authored by OpenAI GPT-6.3 Astra. */
        const size_t snapshot = BENDER_NATIVE_REGISTRY_MAX * sizeof(code);
        if (!bender_native_machine_stack_room(f, sp, 32u * 1024u + snapshot) ||
                vm_gc_due_at(&bender_vm, f)) return 0;
        bender_native_try_attach(def);
    }
    return bender_native_inline_ok(f, callee, code, argc) && !vm_gc_due_at(&bender_vm, f);
#else
    (void)f; (void)callee; (void)code; (void)argc; (void)sp;
    return 0;
#endif
}

BENDER_API int bender_native_branch_room(BenderFiber *f) {
#ifdef BENDER_BRANCH_COMMIT_SUPPORTED
    BenderVM *vm = &bender_vm;
    if (!native_speculation_context_ok(f) || vm_gc_due_at(vm, f)) return 0;

    /* A new young cursor can sync every old cursor of this fiber. Budget
     * one full page per class for all such prior unsynced births, plus a
     * full page for each of the two new births. This covers any prefix,
     * including listed/shy allocation, free-list reuse, and a page refill
     * that crosses the shy/own boundary. No collection or allocation
     * context change can intervene between these two ordinary births. */
    const size_t margin = (BENDER_SLAB_NCLASSES + 2u) * BENDER_SLAB_PAGE_SIZE;
    const size_t minor = vm->gc_minor_threshold;
    if (vm->gc_major_live_blocks > (SIZE_MAX - vm->gc_interval) / BENDER_FULL_SCALE ||
            minor > SIZE_MAX - BENDER_PLAIN_FIBER_MINOR_BASE ||
            f->gc_minor_blocks > (SIZE_MAX - minor - BENDER_PLAIN_FIBER_MINOR_BASE) /
                BENDER_PLAIN_FIBER_MINOR_SCALE ||
            f->gc_total_bytes > SIZE_MAX - margin) return 0;
    /* Use today's block count as a lower bound on the global threshold,
     * but also prove that new births and sync cannot wrap that threshold.
     * Each additional block accounts for at least one byte in the margin,
     * even when the existing cursor counters were previously deferred. */
    const size_t block_limit = (SIZE_MAX - minor) / BENDER_FIBER_MINOR_SCALE;
    if (block_limit < margin || vm->block_count > block_limit - margin) return 0;
    const size_t major = vm->gc_interval + vm->gc_major_live_blocks * BENDER_FULL_SCALE;
    const size_t scoped = minor + BENDER_FIBER_MINOR_EXTRA(f);
    const size_t global = minor + vm->block_count * BENDER_FIBER_MINOR_SCALE;
    return branch_below_limit(vm->next_collection, major, margin) &&
           branch_below_limit(f->gc_nursery_bytes, scoped, margin) &&
           branch_below_limit(vm->gc_young_bytes, global, margin);
#else
    (void)f;
    return 0;
#endif
}

BENDER_API int bender_native_branch_commit(BenderFiber *f, const BenderFuncDef *d) {
#ifdef BENDER_BRANCH_COMMIT_SUPPORTED
    if (!d || d->defs_length != 2 || !d->defs ||
            !d->defs[0] || !d->defs[1] || d->defs[0] == d->defs[1] ||
            d->defs[0]->environments_length || d->defs[1]->environments_length ||
            !bender_native_branch_room(f)) return 0;

    for (int i = 0; i < 2; i++) {
        /* bender_thunk is the zero-environment JOP_CLOSURE birth. Its
         * result cannot escape; the adapter roots the caller/definitions.
         * Preserve the allocator route, work counters, debt and block
         * bookkeeping, including deferred young accounting. The preflight
        * proves that this real checkpoint cannot collect: without the
         * original frames, an invariant failure is fatal, never a retry. */
        (void)bender_thunk(d->defs[i]);
        bender_assert(!f->stack_overflowed, "branch closure exceeded its native stack budget");
        bender_assert(!vm_gc_due_at(&bender_vm, f), "branch closure exceeded its GC budget");
        bender_native_maybe_collect();
    }
    return 1;
#else
    (void)f;
    (void)d;
    return 0;
#endif
}
