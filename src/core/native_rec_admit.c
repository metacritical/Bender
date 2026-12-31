/* AI-authored entry admission for generated native-recursion executors
 * (docs/internals/native-recursive-executor-design.md, §3). Generated code
 * sees only public headers. Every VM-internal condition Candidate B checks
 * once at entry is evaluated here, in the same terms, so a generated executor
 * never needs the VM layout. Shape-specific checks (entry PC, argument tags)
 * stay in the generated code. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "native_activation_v2.h"
#include "native_rec_runtime.h"
#include "vm_gc_gate_impl.h"
#endif
#include <bender-native-rec.h>

#ifdef NV2_FRAME_ENABLED
#define NRA_NV2_ACTIVE() (NV2_FRAME_ENABLED() || nv2_count_load(&nv2_frame_total))
#else
#define NRA_NV2_ACTIVE() 0
#endif

/* Default-FP-mode check, as nff_fp_ok, for the targets the executors certify
 * (Apple arm64). Elsewhere the executor is not admitted at all. */
static int nra_fp_ok(void) {
#if defined(__aarch64__) && (defined(__clang__) || defined(__GNUC__))
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    return fpcr == 0;
#else
    return 0;
#endif
}

/* 1: the current frame of `f` may be executed natively by a generated
 * recursive executor, and *view holds the poll view. 0: run the VM (nothing
 * in the VM has been changed). The caller
 * has already checked that the VM is entering the frame at PC 0. Mirrors
 * Candidate B's entry refusals: observers needing real per-call frames
 * (profiling, tracing, breakpoints, NV2), forced deopt, a disabled native
 * continuation, an environment or tail-call frame, a pending stack overflow,
 * pending arguments, a due collection (the chain does not allocate, so the
 * gate stays false only if it is false now), a non-default FP mode, and
 * native-stack headroom for NFR_DEPTH_MAX levels. */
int bender_native_rec_admit(BenderFiber *f, BenderNativePollView *view) {
    BenderVM *v = &bender_vm;
    BenderStackFrame *frame = bender_fiber_frame(f);
    BenderFunction *self = frame->func;
    if (!v->native_continuation || bender_native_force_deopt || v->profile_table ||
            (f->flags & BENDER_FIBER_BREAKPOINT) || (self->gc.flags & BENDER_FUNCFLAG_TRACE) ||
            frame->env || (frame->flags & BENDER_STACKFRAME_TAILCALL) || NRA_NV2_ACTIVE() ||
            f->stack_overflowed || f->stacktop != f->stackstart || vm_gc_due_at(v, f) ||
            !nra_fp_ok() || !nfr_stack_ok_need(f, NRG_STACK_NEED))
        return 0;
    /* One call per entry: the poll view comes with the admission. */
    *view = (BenderNativePollView){0};
    return bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof *view, view) &&
           view->auto_suspend && view->quantum && view->remaining;
}

/* The recursive-executor contract. Images publish generated descriptors with
 * bender_native_rec_registry_add, which records them here before the ordinary
 * registry publication. The registry then admits LOAD_SELF at PC 0 for a
 * recorded descriptor only if the runtime itself re-verifies, from the words,
 * that it is inside the shape the generator compiles: the opcode list below,
 * jumps inside the body, LOAD_SELF only at PC 0, native entry at PC 0 only,
 * no capture mask, and no shift contract unless it is 2 (the masked shifts
 * under the VM's operand guards) for a body with immediate shifts. Backward
 * jumps, PUT and the immediate shifts belong to the extended plans
 * (AI-authored, Phase 3d; tools/native-recursive.ben). The image's executor is trusted as
 * any linked executor is; this check keeps the registry from admitting LOAD_SELF
 * for anything outside the generator's contract. Recording happens in
 * native_init, before the registry lock publishes the descriptor. */
#define NRA_CODES_MAX 64
static const BenderNativeCode *nra_codes[NRA_CODES_MAX];
static int nra_codes_len;

static int nra_shape_ok(const BenderNativeCode *n) {
    if (!n || !n->words || !n->region_mask || n->length < 2 || n->length > 64 ||
            n->region_mask_words != 1 || n->region_mask[0] != 1 || n->known_capture_mask ||
            (n->shift_boundary_contract != 0 && n->shift_boundary_contract != 2) ||
            n->arity != n->min_arity || n->arity != n->max_arity ||
            (n->words[0] & 255) != JOP_LOAD_SELF)
        return 0;
    int calls = 0, shifts = 0, returns_value = 0, returns_nil = 0;
    for (int32_t i = 0; i < n->length; ++i) {
        uint32_t w = n->words[i];
        switch (w & 255) {
            case JOP_LOAD_SELF: if (i) return 0; break;
            case JOP_LOAD_CONSTANT: {
                int32_t k = (int32_t)(w >> 16);
                if (k >= n->constants_length || !n->constants || n->constants[k].type != BENDER_NUMBER)
                    return 0;
                break;
            }
            case JOP_JUMP:
                if (i + ((int32_t)w >> 8) < 0 || i + ((int32_t)w >> 8) >= n->length) return 0;
                break;
            case JOP_JUMP_IF: case JOP_JUMP_IF_NOT:
                if (i + ((int32_t)w >> 16) < 0 || i + ((int32_t)w >> 16) >= n->length) return 0;
                break;
            case JOP_SHIFT_LEFT_IMMEDIATE: case JOP_SHIFT_RIGHT_IMMEDIATE:
                if (n->shift_boundary_contract != 2) return 0;
                ++shifts;
                break;
            case JOP_CALL: case JOP_CALL_1: ++calls; break;
            case JOP_LOAD_INTEGER: case JOP_LOAD_TRUE: case JOP_LOAD_FALSE:
            case JOP_MOVE_NEAR: case JOP_MOVE_FAR:
            case JOP_ADD: case JOP_SUBTRACT: case JOP_MULTIPLY:
            case JOP_ADD_IMMEDIATE: case JOP_SUBTRACT_IMMEDIATE: case JOP_MULTIPLY_IMMEDIATE:
            case JOP_LESS_THAN: case JOP_GREATER_THAN:
            case JOP_LESS_THAN_EQUAL: case JOP_GREATER_THAN_EQUAL:
            case JOP_LESS_THAN_IMMEDIATE: case JOP_GREATER_THAN_IMMEDIATE:
            case JOP_EQUALS_IMMEDIATE: case JOP_NOT_EQUALS_IMMEDIATE:
            case JOP_PUSH: case JOP_PUSH_2: case JOP_PUSH_3:
            case JOP_PUT: case JOP_PUT_INDEX: case JOP_CALL_I:
                break;
            case JOP_RETURN: returns_value = 1; break;
            case JOP_RETURN_NIL: returns_nil = 1; break;
            default: return 0;
        }
    }
    /* Contract 2 only on a body that has immediate shifts. */
    if (n->shift_boundary_contract == 2 && !shifts) return 0;
    return calls > 0 && !(returns_nil && returns_value);
}

void bender_native_rec_registry_add(const BenderNativeCode *n) {
    if (nra_shape_ok(n) && nra_codes_len < NRA_CODES_MAX) nra_codes[nra_codes_len++] = n;
    bender_native_registry_add(n);
}

int bender_native_rec_vm_self(const BenderNativeCode *n) {
    for (int i = 0; i < nra_codes_len; ++i)
        if (nra_codes[i] == n) return 1; /* shape verified when recorded */
    return 0;
}
