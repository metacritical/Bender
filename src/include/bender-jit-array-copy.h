/* AI-authored ARM64 lowering of a counted CALL_1/PUT array copy.
 * Included by bender-jit-counted.h. Only the invocation borrows backing. */
#ifndef BENDER_JIT_ARRAY_COPY_H
#define BENDER_JIT_ARRAY_COPY_H

BENDER_API void bender_auto_jit_enable_array_copy(int (*)(BenderFuncDef *, Bender *));
BENDER_API BenderFiber *bender_auto_jit_array_copy_arrays(Bender *, Bender, Bender, int32_t, BenderArray **);
BENDER_API BenderFiber *bender_auto_jit_copy_storage(Bender *, Bender, Bender, int32_t, BenderArray **,
                                                    const BenderFuncDef *);
BENDER_API void bender_auto_jit_bind_copy(int (*)(BenderFuncDef *, Bender *),
                                         int (*)(BenderFuncDef *, const uint32_t *, Bender *));

enum { AJ_COPY_CALL_PC = 2, AJ_COPY_PUT_PC = 3, AJ_COPY_DISTANCE = 5 };
static int aj_array_copy_enabled;
static uint64_t aj_array_copy_entries, aj_array_copy_iterations;
static uint64_t aj_linked_copy_entries, aj_linked_copy_iterations;

typedef struct {
    const Bender *source;
    Bender *destination;
    const uint32_t *call_pc, *put_pc;
    uint32_t **saved_pc;
    Bender truth;
    BenderFiber *fiber;
    const BenderFuncDef *executor;
} AJArrayCopyData;

#ifdef BENDER_JIT_ARRAY_COPY_TEST_HOOKS
/* Test launchers may inject poll state immediately before machine entry.
 * The callback must not change the frame, array backing or GC state. */
void bender_array_copy_test_hook(const uint32_t *, BenderFiber *, Bender *, unsigned);
#define AJ_ARRAY_COPY_TEST_HOOK(w, fiber, frame, trips) \
    bender_array_copy_test_hook((w), (fiber), (frame), (trips))
#else
#define AJ_ARRAY_COPY_TEST_HOOK(w, fiber, frame, trips) ((void)0)
#endif

static void aj_array_copy_load(uint32_t **out, size_t offset, unsigned reg) {
    *(*out)++ = 0xf9400060u | ((offset / 8) << 10) | reg; /* ldr Xreg,[x3,#offset] */
}

/* Unlike aj_counted_poll, a tripped poll is debited here, just as in
 * run_vm. The VM handles that result at the original PC without polling
 * again. Interrupt short-circuits before the quantum read or debit. */
static void aj_array_copy_poll(uint32_t **emit, uint32_t **interrupt, uint32_t **expired) {
    uint32_t *out = *emit;
    *out++ = 0xb940014du;                                  /* ldr w13,[x10] */
    *interrupt = out++;                                   /* cbnz w13,exit */
    *out++ = 0xb940016du;                                  /* ldr w13,[x11] */
    uint32_t *unmetered = out++;
    *out++ = 0xb940018du;                                  /* ldr w13,[x12] */
    *out++ = 0x710005adu;                                  /* subs w13,w13,#1 */
    *out++ = 0xb900018du;                                  /* str w13,[x12] */
    *expired = out++;                                      /* b.le exit */
    aj_counted_patch(unmetered, out, 0x3400000du);          /* cbz w13,success */
    *emit = out;
}

static void aj_array_copy_exit(uint32_t **out, unsigned pc, uint32_t *interrupt, uint32_t *expired) {
    aj_counted_patch(interrupt, *out, 0x3500000du);
    aj_counted_patch(expired, *out, 0x5400000du);
    /* Pack remaining work and the original PC of the tripped poll. */
    *(*out)++ = 0x2a0123e0u;                               /* orr w0,wzr,w1,lsl #8 */
    *(*out)++ = 0x11000000u | (pc << 10);                  /* add w0,w0,#pc */
    *(*out)++ = 0xd65f03c0u;                               /* ret */
}

static int aj_array_copy_encode(AJCountedPlan *p, const uint32_t *w, uint32_t *code) {
    unsigned n = p->distance;
    if (n != AJ_COPY_DISTANCE || (w[0] & 255u) != JOP_LESS_THAN ||
        !aj_counted_head_exit(w, n) || !aj_counted_unit_step(w, n) ||
        !aj_counted_latch(w, n)) return 0;
    unsigned cond = (w[0] >> 8) & 255u, index = (w[0] >> 16) & 255u, bound = w[0] >> 24;
    unsigned temp = (w[2] >> 8) & 255u, src = (w[2] >> 16) & 255u, dst = (w[3] >> 8) & 255u;
    if (w[2] != (JOP_CALL_1 | (temp << 8) | (src << 16) | (index << 24)) ||
        w[3] != (JOP_PUT | (dst << 8) | (index << 16) | (temp << 24))) return 0;

    /* The condition and CALL result may share a compiler scratch slot.
     * Neither may overwrite an invariant or the induction variable. The
     * two array operands may themselves share a slot. */
    const unsigned slots[] = {index, bound, src, dst, cond, temp};
    uint64_t used = 0;
    for (unsigned i = 0; i < sizeof slots / sizeof *slots; ++i) {
        unsigned s = slots[i];
        if (s >= p->slots) return 0;
        if ((i == 3 && dst == src) || (i == 5 && temp == cond)) continue;
        uint64_t bit = UINT64_C(1) << s;
        if (used & bit) return 0;
        used |= bit;
    }
    p->condition = cond;
    p->counter = index;
    p->bound = bound;
    p->source = src;
    p->receiver = dst;
    p->load = temp;

    /* ABI: x0 = slots, w1 = remaining iterations, x2 = poll view,
     * x3 = invocation data. No native stack use or nested calls. */
    uint32_t *out = code;
    aj_counted_poll_view(&out);
    aj_array_copy_load(&out, offsetof(AJArrayCopyData, source), 5);
    aj_array_copy_load(&out, offsetof(AJArrayCopyData, destination), 6);
    aj_array_copy_load(&out, offsetof(AJArrayCopyData, saved_pc), 7);
    aj_array_copy_load(&out, offsetof(AJArrayCopyData, call_pc), 8);
    aj_array_copy_load(&out, offsetof(AJArrayCopyData, put_pc), 9);
    aj_array_copy_load(&out, offsetof(AJArrayCopyData, truth), 14);
    aj_counted_slot(&out, index, 0, 0);
    *out++ = 0x1e6e1001u;                                  /* fmov d1,#1.0 */
    uint32_t *start = out;
    *out++ = 0xf900000eu | (cond << 10);                    /* str x14,[x0,#cond*8] */
    uint32_t *call_interrupt, *call_expired;
    aj_array_copy_poll(&out, &call_interrupt, &call_expired);
    *out++ = 0xf90000e8u;                                  /* str x8,[x7] (CALL_1 commit) */
    *out++ = 0xfc4084a2u;                                  /* ldr d2,[x5],#8 */
    aj_counted_slot(&out, temp, 2, 1);
    *out++ = 0xf90000e9u;                                  /* str x9,[x7] (PUT commit) */
    *out++ = 0xfc0084c2u;                                  /* str d2,[x6],#8 */
    aj_math(&out, AJ_ADD, 0, 0, 1, 0);
    aj_counted_slot(&out, index, 0, 1);
    *out++ = 0x71000421u;                                  /* subs w1,w1,#1 */
    uint32_t *finished = out++;
    uint32_t *latch_interrupt, *latch_expired;
    aj_array_copy_poll(&out, &latch_interrupt, &latch_expired);
    *out = 0x14000000u | ((uint32_t)(start - out) & 0x03ffffffu);
    ++out;
    /* Normal batch exit leaves the final JMP and its poll to the VM. */
    aj_counted_patch(finished, out, 0x54000000u);            /* b.eq */
    *out++ = 0x52800000u;                                  /* mov w0,#0 */
    *out++ = 0xd65f03c0u;                                  /* ret */
    aj_array_copy_exit(&out, AJ_COPY_CALL_PC, call_interrupt, call_expired);
    aj_array_copy_exit(&out, AJ_COPY_DISTANCE, latch_interrupt, latch_expired);
    return (int)(out - code);
}

static unsigned aj_array_copy_trips(const AJCountedPlan *p, Bender *frame, AJArrayCopyData *data) {
    int lo = aj_fill_index(frame[p->counter]), hi = aj_fill_index(frame[p->bound]);
    /* PUT's integer key must be below INT32_MAX - 1. Within this interval
     * every LT is true and ADDIM by 1 is exact in both tiers. */
    if (lo < 0 || hi <= lo || hi == INT32_MAX || !aj_fp_default()) return 0;
    BenderArray *arrays[2];
    BenderFiber *fiber = bender_auto_jit_copy_storage(
        frame, frame[p->source], frame[p->receiver], hi, arrays, data->executor);
    if (!fiber) return 0;
    const Bender *src = arrays[0]->data + lo;
    Bender *dst = arrays[1]->data + lo;
    unsigned trips = (unsigned)(hi - lo);
    if (trips > AJ_COUNTED_BATCH) trips = AJ_COUNTED_BATCH;
    /* Inspect the entire batch before mutation. The bit test excludes tags,
     * NaNs and infinities without touching floating-point status. IEEE bits,
     * including signed zero, go unchanged from source to temporary to PUT. */
    const uint64_t magnitude = UINT64_C(0x7fffffffffffffff);
    const uint64_t infinity = UINT64_C(0x7ff0000000000000);
    for (unsigned i = 0; i < trips; ++i)
        if ((src[i].u64 & magnitude) >= infinity || (dst[i].u64 & magnitude) >= infinity)
            return 0;
    data->source = src;
    data->destination = dst;
    data->saved_pc = &((BenderStackFrame *)(frame - BENDER_FRAME_SIZE))->pc;
    data->fiber = fiber;
    return trips;
}

#endif
