/* AI-authored scratch executor for one exact compiled definition, not a
 * general opcode implementation. All logical slots live in the fiber. */
#include "state.h"
#include "fiber.h"
#include "fib-executor.h"
#include <math.h>

#ifdef BENDER_FIB_NO_PROBE
#define FIB_COUNT(field) ((void)0)
#else
FibProbe fib_probe;
#define FIB_COUNT(field) ((void)++fib_probe.field)
#endif

static int small_natural(Bender x, int32_t max) {
    if (!bender_checktype(x, BENDER_NUMBER)) return -1;
    double d = bender_unwrap_number(x);
    if (!(d >= 0 && d <= max) || signbit(d)) return -1;
    int32_t n = (int32_t)d;
    return n == d ? n : -1;
}

static BenderNativeStep self_call(BenderFiber *f, BenderFunction *self, Bender *s,
                                  uint32_t *callpc, uint32_t **pc, int site) {
    (void)site; /* Only the untimed differential build records per-site work. */
    *pc = callpc;
    Bender callee = s[1];
    if (!bender_checktype(callee, BENDER_FUNCTION) || bender_unwrap_function(callee) != self) {
        FIB_COUNT(identity);
        return BENDER_NATIVE_VM;
    }
    if (small_natural(s[3], 20) < 0) {
        FIB_COUNT(numeric);
        return BENDER_NATIVE_VM;
    }
    int32_t top = f->stacktop;
    if (top != f->stackstart) {
        FIB_COUNT(pending);
        return BENDER_NATIVE_VM;
    }
    /* CALL_1 normally polls with an empty pending stack, then pushes.
     * The stock helper polls an already-prepared JOP_CALL. Stage exactly
     * one value only in reserved capacity; no allocation or callbacks
     * are permitted until the helper commits. Refusal and park must restore
     * the logical top: the interpreter re-executes this fused call word.
     * In particular, if the prospective push would exceed maxstack, the
     * VM owns both the pre-push poll and the subsequent overflow error. */
    if (top >= f->maxstack) {
        FIB_COUNT(limit);
        return BENDER_NATIVE_VM;
    }
    if (top >= f->capacity || top > INT32_MAX / 2 - (6 + BENDER_FRAME_SIZE)) {
        FIB_COUNT(capacity);
        return BENDER_NATIVE_VM;
    }
    f->data[top] = s[3];
    f->stacktop = top + 1;
    int result = bender_native_call_enter(f, callee, 1, callpc, pc);
    if (result == 1) {
        FIB_COUNT(entered_call[site]);
        return BENDER_NATIVE_FRAME;
    }
    f->stacktop = top;
    if (result == 2) {
        FIB_COUNT(parked_call[site]);
        return BENDER_NATIVE_INTERRUPT;
    }
    FIB_COUNT(refused_call[site]);
    return BENDER_NATIVE_VM;
}

static BenderNativeStep execute_fib(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    BenderFunction *self = bender_fiber_frame(f)->func;
    if (bender_vm.profile_table || f->flags & BENDER_FIBER_BREAKPOINT ||
            self->gc.flags & BENDER_FUNCFLAG_TRACE)
        return BENDER_NATIVE_VM;
    Bender *s = f->data + f->frame;
    uint32_t *base = d->bytecode;
    int32_t n, x, y;
    FIB_COUNT(entered);
    switch (*pc - base) {
        case 0: s[1] = bender_wrap_function(self); /* lds */
                /* fall through */
        case 1: n = small_natural(s[0], 20);
                if (n < 0) { *pc = base + 1; goto guard; }
                s[2] = bender_wrap_boolean(n < 2);
                /* fall through */
        case 2: if (!bender_truthy(s[2])) goto sub1;
                /* fall through */
        case 3: *pc = base + 3; return BENDER_NATIVE_VM; /* trampoline return */
        case 4: sub1:
                n = small_natural(s[0], 20);
                if (n < 2) { *pc = base + 4; goto guard; }
                s[3] = bender_wrap_number((double)(n - 1));
                /* fall through */
        case 5: return self_call(f, self, s, base + 5, pc, 0);
        case 6: n = small_natural(s[0], 20);
                if (n < 2) goto guard;
                s[3] = bender_wrap_number((double)(n - 2));
                /* fall through */
        case 7: return self_call(f, self, s, base + 7, pc, 1);
        case 8: x = small_natural(s[4], 6765);
                y = small_natural(s[5], 6765);
                if (x < 0 || y < 0) goto guard;
                s[3] = bender_wrap_number((double)(x + y));
                /* fall through */
        case 9: *pc = base + 9; return BENDER_NATIVE_VM; /* trampoline return */
        default: return BENDER_NATIVE_VM;
    }
guard:
    FIB_COUNT(numeric);
    return BENDER_NATIVE_VM;
}

/* Actual generation-3 instructions from the vendored source. Immutable
 * words, all supported resume PCs, arity/slot/flag checks at attachment and
 * on runtime revalidation. No descriptor reads heap or runtime addresses. */
static const uint32_t words[] = {
    302, 33554980, 131614, 3, 16777991, 50398292, 33555207, 50398548, 84148998, 771
};
static const uint64_t mask = UINT64_C(0x3ff);
const BenderNativeCode fib_code = {
    .execute = execute_fib, .words = words, .region_mask = &mask, .length = 10,
    .slotcount = 6, .arity = 1, .min_arity = 1, .max_arity = 1,
    .flags = 1625030656, .region_mask_words = 1
};
