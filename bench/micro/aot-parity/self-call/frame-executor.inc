/* AI-authored exact-shape experiment. Included only in the private static
 * parity archive, next to the VM's poll and collection predicates. */
#if !defined(BENDER_AMALG) || !defined(BENDER_NATIVE_EXECUTORS) || \
    !defined(__APPLE__) || !defined(__aarch64__) || !defined(__clang__) || \
    !defined(BENDER_NANBOX_64) || defined(BENDER_NO_COMPUTED_GOTOS) || \
    defined(BENDER_NO_INTERPRETER_INTERRUPT) || defined(BENDER_NO_EV) || \
    defined(BENDER_GC_PRESSURE_ORACLE) || defined(BENDER_DEBUG) || \
    defined(BENDER_NATIVE_V2_TEST) || defined(__FAST_MATH__)
#error "Frame experiment requires the static Apple arm64 Clang NaN-box VM"
#endif
typedef char FibFrameExactHeader[
    sizeof(BenderStackFrame) == BENDER_FRAME_SIZE * sizeof(Bender) ? 1 : -1];

static BenderNativeStep fib_frame_unavailable(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc;
    return BENDER_NATIVE_VM;
}

static const uint32_t fib_frame_words[] = {
    /* lds 1; lt 2,0,2; jmpf 2,+2; ret 0; subi 3,0,1; call1 4,1,3;
     * subi 3,0,2; call1 5,1,3; add 3,4,5; ret 3 */
    302, 33554980, 131614, 3, 16777991, 50398292, 33555207, 50398548, 84148998, 771
};
static const uint64_t fib_frame_mask = 1; /* Only an unexecuted PC 0 grants authority. */
const BenderNativeCode fib_frame_code = {
    .execute = fib_frame_unavailable, .words = fib_frame_words,
    .region_mask = &fib_frame_mask, .region_mask_words = 1, .length = 10,
    .slotcount = 6, .arity = 1, .min_arity = 1, .max_arity = 1,
    .flags = 1625030656, .constants_length = 0
};

/* Inspect the representation without touching FP, including sNaNs, -0 and
 * tagged values. The interval bounds the exponent to 0..4 before shifting. */
static inline int fib_frame_natural(Bender value) {
    uint64_t x = bender_u64(value);
    if (x == 0) return 1;
    if (x < UINT64_C(0x3ff0000000000000) || x > UINT64_C(0x4034000000000000)) return 0;
    unsigned fractional_bits = 1075 - (unsigned)(x >> 52);
    return !(x & ((UINT64_C(1) << fractional_bits) - 1));
}

/* This is an experiment-specific, per-entry hardware check, NOT a positive
 * result from the production strict-FP capability API. All accepted FP
 * operations are on exact integers with magnitude <=6765. */
static inline int fib_frame_fp_ok(void) {
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    return fpcr == 0;
}

__attribute__((noinline, cold))
static void fib_frame_collect(void) {
    maybe_collect();
    /* Finalizers may change the code or observer state. No execution in
     * this body after the slow seam; subsequent entries revalidate. */
    bender_vm.native_epoch++;
}

/* Only this one linked descriptor maps to this body. The existing VM
 * dispatcher has verified it and committed PC 0 before entering. Returning
 * here goes directly to vm_native, never to an opportunistic trampoline pop. */
__attribute__((noinline))
static BenderNativeStep fib_frame_execute(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    BenderVM *v = &bender_vm;
    uint32_t *base = d->bytecode;
    int32_t root = f->frame;
    Bender *s = f->data + root;
    BenderFunction *self = bender_stack_frame(s)->func;
    if (*pc != base || !v->native_continuation || bender_native_force_deopt ||
            v->profile_table || f->flags & BENDER_FIBER_BREAKPOINT ||
            self->gc.flags & BENDER_FUNCFLAG_TRACE || bender_stack_frame(s)->env ||
            bender_stack_frame(s)->flags & BENDER_STACKFRAME_TAILCALL ||
            NV2_FRAME_ENABLED() || nv2_count_load(&nv2_frame_total) ||
            !fib_frame_fp_ok() || !fib_frame_natural(s[0]))
        return BENDER_NATIVE_VM;

    FF_COUNT(entries);
    unsigned budget = BENDER_NATIVE_CHAIN_BUDGET;
    Bender self_box = bender_wrap_function(self);
    Bender nil = bender_wrap_nil(), yes = bender_wrap_true(), no = bender_wrap_false();
    double arg = bender_unwrap_number(s[0]), child;
    Bender ret, boxed;
    int site, retpc, due;
    int32_t top, caller;
    uint32_t *callpc;

body:
    s[1] = self_box;
    if (arg < 2.0) {
        s[2] = yes;
        ret = s[0];
        retpc = 3;
        goto return_child;
    }
    s[2] = no;
    child = arg - 1.0;
    site = 0;
    goto call_child;

after_first:
    child = bender_unwrap_number(s[0]) - 2.0;
    site = 1;
    goto call_child;

after_second:
    /* slot 4 was set by the first return and slot 5 by the second.
     * No reassociation or inferred relationship between the two calls. */
    ret = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[5]));
    s[3] = ret;
    retpc = 9;
    goto return_child;

call_child:
    boxed = bender_wrap_number(child);
    s[3] = boxed;
    callpc = base + (site ? 7 : 5);
    top = f->stacktop;
    /* Before the poll, decline to the *unexecuted* fused call. Its stock
     * path handles overflow before polling, maxstack and arity after polling,
     * and push/frame growth in its original order. Never retry a paid poll. */
    if (f->stack_overflowed || top != f->stackstart || top >= f->maxstack ||
            top > INT32_MAX - (6 + BENDER_FRAME_SIZE)) {
        *pc = callpc;
        return BENDER_NATIVE_VM;
    }
    if (top + 6 + BENDER_FRAME_SIZE > f->capacity) {
        FF_COUNT(growth_exits);
        *pc = callpc;
        return BENDER_NATIVE_VM;
    }
    FF_POLL(f, callpc, 1);
    if (vm_poll_at(v, 1)) {
        FF_COUNT(park[site]);
        *pc = callpc;
        return BENDER_NATIVE_INTERRUPT;
    }
    bender_stack_frame(s)->pc = callpc;
    caller = f->frame;
    s = f->data + top;
    s[0] = boxed;
    s[1] = s[2] = s[3] = s[4] = s[5] = nil;
    *bender_stack_frame(s) = (BenderStackFrame){
        .func = self, .pc = base, .env = NULL, .prevframe = caller, .flags = 0
    };
    f->frame = top;
    f->stacktop = f->stackstart = top + 6 + BENDER_FRAME_SIZE;
    FF_COUNT(push[site]);
    FF_GATE(f, 1, 1, 0);
    due = fib_frame_gc_due(v, f);
    if (BENDER_UNLIKELY(due)) {
        FF_COUNT(gc[0]);
        fib_frame_collect();
    }
    FF_GATE(f, 1, 1, 1);
    if (--budget == 0 || BENDER_UNLIKELY(due)) {
        FF_CAP(!budget, f, base, 1);
        *pc = base;
        return BENDER_NATIVE_VM;
    }
    arg = child;
    goto body;

return_child:
    if (f->frame == root) {
        *pc = base + retpc; /* entrance, tail and general callers: stock RETURN */
        return BENDER_NATIVE_VM;
    }
    /* Only pop a frame installed in this same entry. Its env and flags are
     * zero, and its parent saved one of two original call PCs. */
    caller = bender_stack_frame(s)->prevframe;
    f->stacktop = f->stackstart = f->frame;
    f->frame = caller;
    s = f->data + caller;
    callpc = bender_stack_frame(s)->pc;
    site = callpc == base + 7;
    s[4 + site] = ret;
    FF_COUNT(pop[site]);
    FF_GATE(f, 2, 1, 0);
    due = fib_frame_gc_due(v, f);
    if (BENDER_UNLIKELY(due)) {
        FF_COUNT(gc[1]);
        fib_frame_collect(); /* caller's old call PC is still visible */
    }
    FF_GATE(f, 2, 1, 1);
    if (--budget == 0 || BENDER_UNLIKELY(due)) {
        FF_CAP(!budget, f, callpc + 1, 2);
        *pc = callpc + 1;
        return BENDER_NATIVE_VM;
    }
    if (site) goto after_second;
    goto after_first;
}
