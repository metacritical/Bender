/* AI-authored (general native tier, Step 1): runtime half of the light-frame
 * calling convention (src/include/bender-native-frame.h; design doc
 * docs/internals/native-general-tier-design.md, section 2.4).
 *
 * This file owns the per-VM native_calls_ok word, the stack-growth slow path
 * of the inline frame push, the in-place quantum trip and the VM-parameterised
 * GC gate. The word is recomputed at every writer of its inputs (profile
 * start/stop, trace/untrace, breakpoint writes) and at each native frame
 * entry, which also covers native activation v2 attach/detach. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "native_activation_v2.h"
#include "native_frame.h"
#include "vm_gc_gate_impl.h"
#endif
#include <bender-native-frame.h>

#ifdef BENDER_NATIVE_EXECUTORS

extern Bender cfun_array_new_filled(int32_t, Bender *);

BENDER_API uint32_t bender_native_frame_version(void) {
    return BENDER_NATIVE_FRAME_VERSION;
}

static uint32_t native_frame_refresh(BenderVM *vm) {
    uint32_t ok = vm->native_gate != 0;
    /* The forced-deoptimization differential (BENDER_NATIVE_FORCE_DEOPT) turns
     * every identity-guarded fast path off, light calls included. */
    if (bender_native_force_deopt) ok = 0;
    if (vm->native_traced || vm->native_code_mutated) ok = 0;
#ifdef NV2_FRAME_ENABLED
    if (NV2_FRAME_ENABLED()) ok = 0;
#endif
    vm->native_calls_ok = ok && vm->native_continuation;
    /* P10 Phase C: light frames record at IEP entry and return while profiling. */
    vm->native_profile_on = (NULL != vm->profile_table) ? 1u : 0u;
    return ok;
}

void bender_native_calls_refresh(void) {
    native_frame_refresh(&bender_vm);
}

void bender_native_calls_traced(int delta) {
    BenderVM *vm = &bender_vm;
    if (delta > 0) vm->native_traced++;
    else if (vm->native_traced) vm->native_traced--;
    bender_native_calls_refresh();
}

void bender_native_calls_code_mutated(void) {
    bender_vm.native_code_mutated = 1;
    bender_native_calls_refresh();
}

/* One TLS lookup per entry; nothing below the entry touches thread-local
 * state on the call path. A native entry that is itself nested inside direct
 * call edges (native_call_edge.c) starts with their depth charged, so the
 * product of the two nesting levels stays bounded by NF_DEPTH_MAX. */
BENDER_API int bender_native_frame_enter(NfCtx *cx, BenderFiber *f, uint32_t version,
                                         uint32_t size) {
    /* Generated code compiled against another layout of the frame ABI fails
     * closed: the entry declines and the VM runs the function. */
    int local_gc = version == BENDER_NATIVE_FRAME_LOCAL_GC_VERSION;
    if ((!local_gc && version != BENDER_NATIVE_FRAME_VERSION && version != BENDER_NATIVE_FRAME_GC_VERSION) ||
            size != (uint32_t) sizeof(NfCtx)) return 0;
    BenderVM *vm = &bender_vm;
    uint32_t execution_ok = native_frame_refresh(vm);
    if (local_gc && (!execution_ok || vm->native_profile_on)) return 0;
    BenderNativePollCache init = BENDER_NATIVE_POLL_CACHE_INIT;
    cx->f = f;
    cx->vm = vm;
    cx->okp = &vm->native_calls_ok;
    cx->profilep = &vm->native_profile_on;
    cx->cf_new_filled = cfun_array_new_filled;
    cx->poll = init;
    cx->exitpc = NULL;
    cx->status = 0;
    cx->depth = (uint32_t) vm->native_edge_depth * 32u;
    /* Nursery Step 2: generated code bumps the fiber's young cursors inline
     * only when that is exactly the runtime's birth (gc_young_pages.c). */
    cx->ytop = bender_young_native_cursor(f);
    cx->gc.next_collection = NULL;
#if !BENDER_GC_PRESSURE_ORACLE
    /* The view stores addresses, never a snapshot of counts or thresholds. */
    if (local_gc || version == BENDER_NATIVE_FRAME_GC_VERSION) {
        cx->gc = (NfGcView) {
            .next_collection = &vm->next_collection,
            .gc_interval = &vm->gc_interval,
            .gc_major_live_blocks = &vm->gc_major_live_blocks,
            .gc_minor_threshold = &vm->gc_minor_threshold,
            .gc_young_bytes = &vm->gc_young_bytes,
            .block_count = &vm->block_count
        };
    }
#endif
    return 1;
}

/* The inline push found stack capacity short: grow as funcframe does
 * (bender_fiber_setcapacity may realloc the value stack, which is why the
 * generated code re-derives its slot pointer after every call). 0: refuse and
 * let the VM raise whatever it raises. */
BENDER_API int bender_native_frame_grow(NfCtx *cx, int32_t needtop) {
    if (needtop <= 0 || needtop > INT32_MAX / 2) return 0;
    bender_fiber_setcapacity(cx->f, 2 * needtop);
    return 1;
}

/* A tripped poll: JOP_CALL's own uncontested refill, applied in place. The
 * frame's saved PC is committed first, as for the interrupt exit it replaces.
 * Returns 1 when the refill is declined: the caller unwinds with INTERRUPT
 * and the VM re-executes the instruction at `pc`, polling again. */
BENDER_API int bender_native_frame_trip(NfCtx *cx, uint32_t *pc) {
    bender_native_set_pc(cx->f, pc);
    do {
        if (!bender_native_quantum_refill(BENDER_NATIVE_QUANTUM_REFILL_VERSION)) return 1;
    } while (bender_native_poll_cached(&cx->poll, 1));
    return 0;
}

/* maybe_collect() with the VM and fiber passed in: the due test is the same
 * predicate (vm_gc_due_at); the collection itself is the VM's. */
BENDER_API void bender_native_gc_gate_vm(BenderVM *vm, BenderFiber *f) {
    if (NF_UNLIKELY(vm_gc_due_at(vm, f))) bender_native_maybe_collect();
}

#else /* !BENDER_NATIVE_EXECUTORS */

/* AI-authored: generated descriptors can still reference the light-frame ABI
 * when linked against a VM-only runtime. Refuse entry without touching the
 * context or fiber, and keep the helpers inert. */
BENDER_API uint32_t bender_native_frame_version(void) {
    return 0;
}

BENDER_API int bender_native_frame_enter(NfCtx *cx, BenderFiber *f, uint32_t version,
                                         uint32_t size) {
    (void) cx; (void) f; (void) version; (void) size;
    return 0;
}

BENDER_API int bender_native_frame_grow(NfCtx *cx, int32_t needtop) {
    (void) cx; (void) needtop;
    return 0;
}

BENDER_API int bender_native_frame_trip(NfCtx *cx, uint32_t *pc) {
    (void) cx; (void) pc;
    return 1;
}

BENDER_API void bender_native_gc_gate_vm(BenderVM *vm, BenderFiber *f) {
    (void) vm; (void) f;
}

void bender_native_calls_refresh(void) {}
void bender_native_calls_traced(int delta) { (void) delta; }
void bender_native_calls_code_mutated(void) {}

#endif
