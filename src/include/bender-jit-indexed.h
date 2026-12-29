/* AI-authored ARM64 indexed reduction pilot. No heap pointers in cached
 * plans. Every entry checks the live callee and array values. */
#ifndef BENDER_JIT_INDEXED_H
#define BENDER_JIT_INDEXED_H

BENDER_API void bender_auto_jit_enable_indexed(int (*)(BenderFuncDef *, Bender *));
BENDER_API int bender_auto_jit_callee_ok(BenderFiber *, BenderFunction *);

enum { AJ_INDEXED_DISTANCE = 9, AJ_INDEXED_SITES = 8, AJ_INDEXED_BATCH = 128 };
typedef void (*AJIndexedBody)(Bender *, unsigned, const Bender *);

typedef struct {
    uint32_t words[AJ_INDEXED_DISTANCE + 1];
    unsigned slots, hash, hot;
    unsigned condition, counter, bound, row, tmp, value, receiver, term, sum;
    unsigned transpose;
    AJIndexedBody run;
} AJIndexedPlan;

static AJIndexedPlan aj_indexed_plans[AJ_INDEXED_SITES];
static __thread AJIndexedPlan aj_indexed_warm[AJ_INDEXED_SITES];
static unsigned aj_indexed_phase[AJ_INDEXED_SITES];
static uint64_t aj_indexed_entries, aj_indexed_iterations;
static int aj_indexed_enabled;

#ifdef BENDER_JIT_INDEXED_TEST_HOOKS
/* Only the dedicated test launcher defines this hook. */
void bender_indexed_test_hook(int, BenderFiber *, Bender *, unsigned);
#define AJ_INDEXED_TEST_HOOK(stage, fiber, frame, count) \
    bender_indexed_test_hook((stage), (fiber), (frame), (count))
#else
#define AJ_INDEXED_TEST_HOOK(stage, fiber, frame, count) ((void)0)
#endif

static uint32_t aj_indexed_word(unsigned op, unsigned a, unsigned b, unsigned c) {
    return (uint32_t)(op | (a << 8) | (b << 16) | (c << 24));
}

static unsigned aj_indexed_plain(uint32_t w) {
    unsigned op = w & 255u; /* Do not mask off the breakpoint bit. */
    switch (op) {
        case JOP_ADD_NUM: op = JOP_ADD; break;
        case JOP_MULTIPLY_NUM: op = JOP_MULTIPLY; break;
        case JOP_DIVIDE_NUM: op = JOP_DIVIDE; break;
    }
    return (w & ~255u) | op;
}

static int aj_indexed_plan(AJIndexedPlan *p, const uint32_t *w, unsigned slots) {
    unsigned cond = (w[0] >> 8) & 255u, j = (w[0] >> 16) & 255u, n = w[0] >> 24;
    unsigned a = (w[2] >> 8) & 255u, b = w[2] >> 16, i = a == j ? b : a;
    unsigned tmp = (w[3] >> 8) & 255u, value = (w[4] >> 8) & 255u;
    unsigned receiver = (w[5] >> 16) & 255u, term = (w[6] >> 8) & 255u, sum = (w[7] >> 8) & 255u;
    unsigned load = w[3] & 255u;
    int callee_load = load == JOP_LOAD_CONSTANT;
#ifdef BENDER_JIT_IMAGE
    /* Images can keep the helper in the lexical frame that installs it. */
    callee_load |= load == JOP_LOAD_UPVALUE;
#endif
    if ((w[0] & 255u) != JOP_LESS_THAN ||
        w[1] != aj_indexed_word(JOP_JUMP_IF_NOT, cond, AJ_INDEXED_DISTANCE, 0) ||
        (w[2] & 255u) != JOP_PUSH_2 || (a != j && b != j) ||
        !callee_load ||
        w[4] != aj_indexed_word(JOP_CALL, value, tmp, 0) ||
        w[5] != aj_indexed_word(JOP_CALL_1, tmp, receiver, j) ||
        aj_indexed_plain(w[6]) != aj_indexed_word(JOP_MULTIPLY, term, value, tmp) ||
        aj_indexed_plain(w[7]) != aj_indexed_word(JOP_ADD, sum, sum, term) ||
        w[8] != aj_indexed_word(JOP_ADD_IMMEDIATE, j, j, 1) ||
        w[9] != (JOP_JUMP | ((0u - AJ_INDEXED_DISTANCE) << 8))) return 0;
    const unsigned used[] = {cond, j, n, i, tmp, value, receiver, term, sum};
    uint64_t seen = 0;
    for (unsigned k = 0; k < sizeof used / sizeof *used; ++k) {
        if (used[k] >= slots || (seen & (UINT64_C(1) << used[k]))) return 0;
        seen |= UINT64_C(1) << used[k];
    }
    p->slots = slots;
    p->condition = cond; p->counter = j; p->bound = n; p->row = i;
    p->tmp = tmp; p->value = value; p->receiver = receiver; p->term = term; p->sum = sum;
    p->transpose = a == j;
    return 1;
}

/* Closed positive-denominator leaf only. Exact slots, order, constants and
 * bytecode are the proof, not the function's name/hints or its profile. */
static BenderFunction *aj_indexed_callee(const AJIndexedPlan *p, Bender *frame,
                                        const BenderFuncDef *caller) {
    static const uint32_t words[] = {
        JOP_ADD | (2u << 8) | (1u << 24),
        JOP_ADD_IMMEDIATE | (3u << 8) | (2u << 16) | (1u << 24),
        JOP_MULTIPLY | (4u << 8) | (2u << 16) | (3u << 24),
        JOP_DIVIDE_IMMEDIATE | (3u << 8) | (4u << 16) | (2u << 24),
        JOP_ADD | (4u << 8) | (3u << 16),
        JOP_ADD_IMMEDIATE | (4u << 8) | (4u << 16) | (1u << 24),
        JOP_LOAD_INTEGER | (5u << 8) | (1u << 16),
        JOP_DIVIDE | (3u << 8) | (5u << 16) | (4u << 24),
        JOP_RETURN | (3u << 8)
    };
    uint32_t load = p->words[3];
    Bender value;
    if ((load & 255u) == JOP_LOAD_CONSTANT) {
        unsigned index = load >> 16;
        if (index >= (unsigned)caller->constants_length) return NULL;
        value = caller->constants[index];
    } else if (!bender_auto_jit_capture_bound(frame, load, &value)) {
        /* Reuse the VM's detached/same-fiber ancestor validation. The
         * closed helper and call-free chunk cannot change that binding. */
        return NULL;
    }
    if (!bender_nanbox_checkauxtype(value, BENDER_FUNCTION)) return NULL;
    BenderFunction *f = bender_unwrap_function(value);
    const BenderFuncDef *d = f->def;
    if (d->arity != 2 || d->min_arity != 2 || d->max_arity != 2 || d->slotcount != 6 ||
        d->bytecode_length != (int32_t)(sizeof words / sizeof *words) ||
        d->environments_length || d->defs_length || d->constants_length || d->named_args_count ||
        (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                    BENDER_FUNCDEF_FLAG_NAMEDARGS | BENDER_FUNCDEF_FLAG_STRUCTARG |
                    BENDER_FUNCDEF_FLAG_FFI_ALIAS))) return NULL;
    for (unsigned pc = 0; pc < sizeof words / sizeof *words; ++pc)
        if (aj_indexed_plain(d->bytecode[pc]) != words[pc]) return NULL;
    return f;
}

static AJIndexedBody aj_indexed_encode(const AJIndexedPlan *p) {
    uint32_t code[40], *out = code;
    /* x0 = frame, w1 = count, x2 = checked array prefix; D0..7 and D16,
     * D24..25 only (caller-saved). No calls, metadata or heap stores. */
    aj_counted_slot(&out, p->counter, 0, 0);
    aj_counted_slot(&out, p->row, 1, 0);
    aj_counted_slot(&out, p->sum, 2, 0);
    *out++ = 0x1e6e1018u; /* fmov d24,#1.0 */
    *out++ = 0x1e601019u; /* fmov d25,#2.0 */
    unsigned a = p->transpose ? 0 : 1, b = p->transpose ? 1 : 0;
    uint32_t *start = out;
    aj_math(&out, AJ_ADD, 3, a, b, 0);
    aj_math(&out, AJ_ADD, 4, 3, 24, 0);
    aj_math(&out, AJ_MUL, 5, 3, 4, 0);
    *out++ = 0x1e601800u | (25u << 16) | (5u << 5) | 3u; /* fdiv d3,d5,d25 */
    aj_math(&out, AJ_ADD, 4, 3, a, 0);
    aj_math(&out, AJ_ADD, 4, 4, 24, 0);
    *out++ = 0x1e601800u | (4u << 16) | (24u << 5) | 6u; /* fdiv d6,d24,d4 */
    *out++ = 0xfc408447u;                                /* ldr d7,[x2],#8 */
    aj_math(&out, AJ_MUL, 16, 6, 7, 0);
    aj_math(&out, AJ_ADD, 2, 2, 16, 0);
    aj_math(&out, AJ_ADD, 0, 0, 24, 0);
    *out++ = 0x71000421u;                                /* subs w1,w1,#1 */
    aj_counted_patch(out, start, 0x54000001u); ++out;     /* b.ne */
    aj_counted_slot(&out, p->counter, 0, 1);
    aj_counted_slot(&out, p->sum, 2, 1);
    aj_counted_slot(&out, p->value, 6, 1);
    aj_counted_slot(&out, p->tmp, 7, 1);
    aj_counted_slot(&out, p->term, 16, 1);
    *out++ = 0xd65f03c0u;
    return (AJIndexedBody)aj_seal(code, (size_t)(out - code) * sizeof(*code));
}

static int aj_indexed_qualified(const AJIndexedPlan *p, BenderFiber *fiber,
                               Bender *frame, const BenderFuncDef *caller) {
    const uint64_t magnitude = UINT64_C(0x7fffffffffffffff);
    const uint64_t sum_limit = UINT64_C(0x43f0000000000000); /* 2^64 */
    if ((frame[p->sum].u64 & magnitude) > sum_limit || !aj_fp_default()) return 0;
    BenderFunction *f = aj_indexed_callee(p, frame, caller);
    return f && bender_auto_jit_callee_ok(fiber, f);
}

static int aj_indexed_loop(const uint32_t *w, unsigned slots, Bender *frame) {
    if (!slots || slots > AJ_COUNTED_SLOTS || AJ_READ(aj_blocked) || BENDER_NATIVE_DIVIDE_AVAILABLE)
        return 0;
    BenderFiber *fiber = bender_current_fiber();
    if (!fiber || frame != fiber->data + fiber->frame || fiber->frame < BENDER_FRAME_SIZE) return 0;
    BenderStackFrame *saved = (BenderStackFrame *)(frame - BENDER_FRAME_SIZE);
    const BenderFuncDef *caller = saved->func->def;
    uint32_t hash = aj_counted_hash(w, AJ_INDEXED_DISTANCE, slots);
    const AJIndexedPlan *p = NULL;
    unsigned id;
    for (unsigned probe = 0; probe < AJ_INDEXED_SITES; ++probe) {
        id = (hash + probe) % AJ_INDEXED_SITES;
        unsigned phase = __atomic_load_n(aj_indexed_phase + id, __ATOMIC_ACQUIRE);
        if (phase == AJ_BUILDING) return 0;
        if (phase == AJ_EMPTY) {
            AJIndexedPlan *warm = aj_indexed_warm + id;
            if (warm->hash != hash || warm->slots != slots ||
                memcmp(warm->words, w, sizeof warm->words)) {
                *warm = (AJIndexedPlan){0};
                if (!aj_indexed_plan(warm, w, slots)) return 0;
                warm->hash = hash;
                memcpy(warm->words, w, sizeof warm->words);
            }
            p = warm;
            break;
        }
        const AJIndexedPlan *ready = aj_indexed_plans + id;
        if (phase == AJ_READY && ready->hash == hash && ready->slots == slots &&
            !memcmp(ready->words, w, sizeof ready->words)) {
            p = ready;
            break;
        }
    }
    if (!p || !aj_indexed_qualified(p, fiber, frame, caller)) return 0;
    int lo = aj_fill_index(frame[p->counter]), hi = aj_fill_index(frame[p->bound]);
    int row = aj_fill_index(frame[p->row]);
    if (lo < 0 || hi <= lo || hi > (1 << 20) || row < 0 || row > (1 << 20) ||
        !bender_nanbox_checkauxtype(frame[p->receiver], BENDER_ARRAY)) return 0;
    /* Negative zero is a valid index and helper argument: the FP loads
     * below preserve its sign. Do not canonicalize either value. */
    const BenderArray *a = bender_unwrap_array(frame[p->receiver]);
    if (hi > a->count) return 0;
    unsigned trips = (unsigned)(hi - lo);
    if (trips > AJ_INDEXED_BATCH) trips = AJ_INDEXED_BATCH;
    BenderNativePollView view = {0};
    if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof view, &view)) return 0;
    if (*view.quantum) {
        if (*view.remaining < 3) return 0;
        unsigned room = (unsigned)*view.remaining / 3;
        if (room < trips) trips = room;
    }
    const Bender *data = a->data + lo;
    /* Bender arrays are VM-owned. Scan only the prefix that this bounded
     * call-free, non-allocating chunk will read. On a tag/range miss leave
     * the whole failing iteration (including both polls) to bytecode. */
    const uint64_t elem_limit = UINT64_C(0x41f0000000000000); /* 2^32 */
    unsigned count = 0;
    while (count < trips && (data[count].u64 & UINT64_C(0x7fffffffffffffff)) <= elem_limit)
        ++count;
    AJ_INDEXED_TEST_HOOK(1, fiber, frame, count);
    if (!count || !bender_native_poll_room_visible(&view, (int32_t)(3 * count - 1))) return 0;
    if (!p->run) {
        AJIndexedPlan *warm = aj_indexed_warm + id;
        if (!aj_hot(++warm->hot, AJ_HOT, 3, slots, 0, AJ_INDEXED_DISTANCE, w)) return 0;
        unsigned empty = AJ_EMPTY;
        if (!__atomic_compare_exchange_n(aj_indexed_phase + id, &empty, AJ_BUILDING, 0,
                                         __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return 0;
        uint64_t start = aj_reporting ? aj_now() : 0;
        warm->run = aj_indexed_encode(warm);
        if (aj_reporting) __atomic_fetch_add(&aj_compile_ns, aj_now() - start, __ATOMIC_RELAXED);
        if (!warm->run) {
            __atomic_store_n(aj_indexed_phase + id, AJ_REFUSED, __ATOMIC_RELEASE);
            return 0;
        }
        aj_indexed_plans[id] = *warm;
        AJ_COUNT(aj_published);
        __atomic_store_n(aj_indexed_phase + id, AJ_READY, __ATOMIC_RELEASE);
        p = aj_indexed_plans + id;
        /* mmap/seal is a cold external operation. Sample interrupt and
         * quantum room again before executing the first emitted chunk. */
        AJ_INDEXED_TEST_HOOK(2, fiber, frame, count);
        if (!bender_native_poll_room_visible(&view, (int32_t)(3 * count - 1))) return 0;
    }
    AJ_INDEXED_TEST_HOOK(3, fiber, frame, count);
    p->run(frame, count, data);
    frame[p->condition] = bender_wrap_boolean(1);
    /* The last CALL_1 committed its own PC; the last latch is unexecuted. */
    saved->pc = (uint32_t *)w + 5;
    bender_native_poll_consume_visible(&view, (int32_t)(3 * count - 1));
    if (aj_reporting) {
        aj_note_entry();
        aj_record_seeded(p->hot);
        AJ_COUNT(aj_indexed_entries);
        __atomic_fetch_add(&aj_indexed_iterations, count, __ATOMIC_RELAXED);
    }
    return AJ_INDEXED_DISTANCE;
}
#undef AJ_INDEXED_TEST_HOOK
#endif
