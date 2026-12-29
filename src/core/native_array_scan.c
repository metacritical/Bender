/* AI-authored shared-archive implementation. AOT selects regions; an
 * unrelated CALL_1 has no new VM hook. Keep all VM effects outside the
 * specialized loops at their original bytecode PCs. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include "native_array_scan.h"
#include "native_fib_frame.h"
#include "gc_fast.h"
#endif

#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) && !defined(BENDER_TTFX_SITE_PROFILE)
static int bscan_shape(const uint32_t *w, int32_t slots) {
    if ((w[0] & 255) != JOP_CALL_1) return 0;
    unsigned e = (w[0] >> 8) & 255, a = (w[0] >> 16) & 255, i = w[0] >> 24;
    unsigned op = w[1] & 255, c = (w[1] >> 8) & 255, k = w[1] >> 24;
    unsigned inc = w[3] & 255;
    if ((op != JOP_LESS_THAN && op != JOP_GREATER_THAN && op != JOP_LESS_THAN_EQUAL &&
         op != JOP_GREATER_THAN_EQUAL) || ((w[1] >> 16) & 255) != e ||
        w[2] != (JOP_JUMP_IF_NOT | c << 8 | 3u << 16) ||
        (inc != JOP_ADD_IMMEDIATE && inc != JOP_SUBTRACT_IMMEDIATE) ||
        w[3] >> 8 != (i | i << 8 | 1u << 16) ||
        w[4] != (JOP_JUMP | UINT32_C(0xFFFFFC00))) return 0;
    if (slots <= 0 || a >= (unsigned)slots || i >= (unsigned)slots || k >= (unsigned)slots ||
        e >= (unsigned)slots || c >= (unsigned)slots || a == i || a == k || a == e || a == c ||
        i == k || i == e || i == c || k == e || k == c || e == c) return 0;
    return 1;
}
#endif

int bender_native_array_scan_vm_self(const BenderNativeCode *n) {
#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) && !defined(BENDER_TTFX_SITE_PROFILE)
    /* The VM executes the initial LOAD_SELF. A native entry or a native
     * branch must never reach that PC. The rest of the original function
     * still goes through the ordinary opcode whitelist and bender_verify. */
    if (n->length < 6 || n->length > 256 || n->constants_length || n->known_capture_mask ||
        (n->region_mask[0] & 1) || (n->words[0] & 255) != JOP_LOAD_SELF) return 0;
    int has_scan = 0;
    for (int32_t i = 1; i < n->length; ++i) {
        uint32_t w = n->words[i];
        switch (w & 255) {
            case JOP_LOAD_SELF: return 0;
            case JOP_JUMP: if (i + ((int32_t)w >> 8) <= 0) return 0; break;
            case JOP_JUMP_IF: case JOP_JUMP_IF_NOT: case JOP_JUMP_IF_NIL: case JOP_JUMP_IF_NOT_NIL:
                if (i + ((int32_t)w >> 16) <= 0) return 0;
                break;
            case JOP_CALL_1:
                if (i < n->length - 5 && bscan_shape(n->words + i, n->slotcount)) has_scan = 1;
                break;
        }
    }
    return has_scan;
#else
    (void)n;
    return 0;
#endif
}

/* Invocation-local borrow: the generated strip makes no calls which can
 * allocate, re-enter the interpreter, change lanes, or run user code.
 * Acquire anew on every entrance (including after a park). */
int bender_native_array_scan_view(BenderFiber *f, BenderNativePollView *view) {
#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) && !defined(BENDER_TTFX_SITE_PROFILE)
    BenderVM *v = &bender_vm;
    Bender *s = f->data + f->frame;
    if (v->profile_table || bender_native_force_deopt || f->stack_overflowed ||
        f->stacktop != f->stackstart || f->stacktop >= f->maxstack ||
        (f->flags & BENDER_FIBER_BREAKPOINT) || (bender_stack_frame(s)->func->gc.flags & BENDER_FUNCFLAG_TRACE)) return 0;
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    return !fpcr && bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof(*view), view);
#else
    (void)f; (void)view;
    return 0;
#endif
}

/* 0 = no effect, VM owns PUT; 1 = done; 2 = collection, resume at PUT+1.
 * Only an in-range numeric overwrite qualifies. Keep the same PC, no-useval
 * protocol, barrier and minor/major checks as VM PUT. */
int bender_native_array_scan_store(BenderFiber *f, uint32_t *pc, Bender ds, Bender key, Bender val) {
#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) && !defined(BENDER_TTFX_SITE_PROFILE)
    if (!bender_checktype(val,BENDER_NUMBER) || !bender_checktype(ds,BENDER_ARRAY) ||
        !bender_checkint(key)) return 0;
    BenderArray *a = bender_unwrap_array(ds);
    int32_t i = bender_unwrap_integer(key);
    if (i < 0 || i >= a->count) return 0;
    bender_fiber_frame(f)->pc = pc;
    f->flags |= BENDER_FIBER_RESUME_NO_USEVAL;
    /* The live array and index guards already exclude growth and dispatch.
     * Use the same barrier policy as an ordinary in-range array overwrite. */
    a->data[i] = val;
    bender_gc_barrier_array_value(a, val);
    f->flags &= ~BENDER_FIBER_RESUME_NO_USEVAL;
    if (!bender_native_gc_due()) return 1;
    bender_native_alias_after_call();
    return 2;
#else
    (void)f; (void)pc; (void)ds; (void)key; (void)val;
    return 0;
#endif
}
