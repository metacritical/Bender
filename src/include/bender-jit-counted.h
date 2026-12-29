/* AI-authored ARM64 lowering for bounded, head-tested numeric reductions.
 * The original bytecode is the plan key. No managed pointers are retained. */
#ifndef BENDER_JIT_COUNTED_H
#define BENDER_JIT_COUNTED_H

#include <bender-native-poll.h>

BENDER_API void bender_auto_jit_enable_capture_bound(int (*)(BenderFuncDef *, Bender *));
BENDER_API int bender_auto_jit_capture_bound(Bender *, uint32_t, Bender *);

enum {
    AJ_COUNTED_SLOTS = 64, AJ_COUNTED_REGS = 16, AJ_COUNTED_BATCH = 128,
    /* Per input: two loads/stores. Per op: up to five body words, four
     * latch guard words and four stores per exit (at most three exits).
     * Reserve 80 more for poll, branches, stack adjustments and returns. */
    AJ_COUNTED_SITES = 16, AJ_COUNTED_CODE = 2 * AJ_COUNTED_SLOTS + 21 * AJ_OPS + 80
};
typedef unsigned (*AJCountedBody)(Bender *, unsigned, const BenderNativePollView *, void *, unsigned);
typedef enum {
    AJ_LOOP_REDUCTION, AJ_LOOP_SCALAR, AJ_LOOP_FILL, AJ_LOOP_VECTOR_UPDATE, AJ_LOOP_ARRAY_COPY
} AJLoopKind;

typedef struct {
    uint32_t words[AJ_OPS + 1];
    uint64_t inputs;
    uint32_t hash;
    unsigned distance, slots, counter, bound, condition, sum, receiver, stride, calls;
    unsigned load, updated, index, source;
    int refused;
    AJCountedBody run;
} AJCountedPlan;

typedef struct {
    /* 0 marks an unread/unwritten slot. D0..7 and D16..23 are volatile. */
    unsigned home[AJ_COUNTED_SLOTS];
    unsigned regs, spills;
    uint64_t dirty, loaded;
    /* Positive integer bounds; hi == 0 for zero or a fractional result.
     * Only an integer with lo >= 1 can be a divisor. */
    uint64_t lo[AJ_COUNTED_SLOTS], hi[AJ_COUNTED_SLOTS];
} AJCountedProof;

static AJCountedPlan aj_counted_plans[AJ_COUNTED_SITES];
static __thread AJCountedPlan aj_counted_warm[AJ_COUNTED_SITES];
static unsigned aj_counted_phase[AJ_COUNTED_SITES];
static uint64_t aj_counted_entries, aj_counted_iterations;
static uint64_t aj_scalar_entries, aj_scalar_iterations;
static uint64_t aj_fill_entries, aj_fill_iterations;
static int aj_capture_bound_enabled;

#include <bender-jit-loop-homes.h>

static int aj_counted_read(AJCountedProof *proof, const AJCountedPlan *plan, unsigned slot) {
    if (slot >= plan->slots || slot == plan->condition) return 0;
    uint64_t bit = UINT64_C(1) << slot;
    if (proof->dirty & bit) return proof->home[slot];
    if (slot != plan->counter && slot != plan->bound && slot != plan->sum) return 0;
    proof->loaded |= bit;
    return aj_counted_home(proof, slot);
}

static void aj_counted_patch(uint32_t *from, uint32_t *to, uint32_t op) {
    /* All conditional forward/backward spans fit in the signed 19-bit field. */
    *from = op | (((uint32_t)(to - from) & 0x7ffffu) << 5);
}

static void aj_counted_poll_view(uint32_t **out) {
    *(*out)++ = 0xf940004au | ((offsetof(BenderNativePollView, auto_suspend) / 8) << 10);
    *(*out)++ = 0xf940004bu | ((offsetof(BenderNativePollView, quantum) / 8) << 10);
    *(*out)++ = 0xf940004cu | ((offsetof(BenderNativePollView, remaining) / 8) << 10);
}

static void aj_counted_slot(uint32_t **out, unsigned slot, unsigned reg, int store) {
    *(*out)++ = (store ? 0xfd000000u : 0xfd400000u) | (slot << 10) | reg;
}

static void aj_counted_poll(uint32_t **emit, uint32_t *start) {
    uint32_t *out = *emit;
    *out++ = 0xb940014du;                                  /* ldr w13,[x10] */
    uint32_t *interrupt = out++;
    *out++ = 0xb940016du;                                  /* ldr w13,[x11] */
    aj_counted_patch(out, start, 0x3400000du); ++out;       /* cbz w13,start */
    *out++ = 0xb940018du;                                  /* ldr w13,[x12] */
    *out++ = 0x710005adu;                                  /* subs w13,w13,#1 */
    uint32_t *expired = out++;
    *out++ = 0xb900018du;                                  /* str w13,[x12] */
    *out = 0x14000000u | ((uint32_t)(start - out) & 0x03ffffffu);
    ++out;
    aj_counted_patch(interrupt, out, 0x3500000du);           /* cbnz w13 */
    aj_counted_patch(expired, out, 0x5400000du);             /* b.le */
    *emit = out;
}

static inline int aj_counted_head_exit(const uint32_t *w, unsigned n) {
    return w[1] == (JOP_JUMP_IF_NOT | (w[0] & 0xff00u) | (n << 16));
}

static inline int aj_counted_latch(const uint32_t *w, unsigned n) {
    return w[n] == (JOP_JUMP | ((0u - n) << 8));
}

static inline int aj_counted_unit_step(const uint32_t *w, unsigned n) {
    unsigned counter = (w[0] >> 16) & 255u;
    return w[n - 1] == (JOP_ADD_IMMEDIATE | (counter << 8) | (counter << 16) | (1u << 24));
}

static int aj_counted_encode(AJCountedPlan *plan, const uint32_t *w, uint32_t *code) {
    unsigned n = plan->distance;
    plan->condition = (w[0] >> 8) & 255u;
    plan->counter = (w[0] >> 16) & 255u;
    plan->bound = w[0] >> 24;
    unsigned counter = plan->counter, bound = plan->bound, cond = plan->condition;
    if (counter >= plan->slots || bound >= plan->slots || cond >= plan->slots ||
        counter == bound || cond == counter || cond == bound ||
        (w[0] & 255u) != JOP_LESS_THAN ||
        !aj_counted_head_exit(w, n) || !aj_counted_unit_step(w, n) || !aj_counted_latch(w, n))
        return 0;

    uint32_t body[4 * AJ_OPS], *p = body;
    AJCountedProof proof = {0};
    aj_loop_rank(&proof, w, n);
    proof.lo[counter] = proof.lo[bound] = 1;
    proof.hi[counter] = proof.hi[bound] = UINT64_C(1) << 20;
    plan->sum = AJ_COUNTED_SLOTS;
    for (unsigned pc = 2; pc < n; ++pc) {
        uint32_t word = w[pc];
        unsigned op = word & 255u, dst = (word >> 8) & 255u;
        unsigned left = (word >> 16) & 255u, right = word >> 24;
        if (dst >= plan->slots || dst == bound || dst == cond ||
            (dst == counter && pc != n - 1) || dst == plan->sum) return 0;

        unsigned home = aj_counted_home(&proof, dst);
        unsigned d = aj_loop_dest(home);
        uint64_t low = 0, high = 0;
        if (op == JOP_LOAD_INTEGER) {
            unsigned value = word >> 16;
            if (value > 32767) return 0;
            low = high = value;
            *p++ = 0x52800009u | (value << 5);              /* mov w9, #value */
            *p++ = 0x1e620120u | d;                        /* scvtf Ddst, w9 */
        } else if (pc == n - 1) {
            unsigned l = aj_counted_read(&proof, plan, counter);
            if (!l) return 0;
            aj_math(&p, AJ_ADD, d, aj_loop_source(&p, l, AJ_LOOP_LEFT), 24, 0);
        } else {
            const uint64_t exact = UINT64_C(1) << 52;
            unsigned numeric_add = op == JOP_ADD || op == JOP_ADD_NUM;
            uint64_t written = UINT64_C(1) << dst;
            if (numeric_add && left == dst && !(proof.dirty & written)) {
                if (plan->sum != AJ_COUNTED_SLOTS || right == dst) return 0;
                plan->sum = dst;
            }
            unsigned l = aj_counted_read(&proof, plan, left);
            unsigned r = aj_counted_read(&proof, plan, right);
            if (!l || !r || right == plan->sum) return 0;
            uint32_t ins;
            if (dst == plan->sum && numeric_add) {
                ins = 0x1e602800u;                          /* fadd */
            } else if (left == plan->sum) {
                return 0;
            } else if (op == JOP_MULTIPLY || op == JOP_MULTIPLY_NUM) {
                if (!proof.hi[left] || !proof.hi[right] ||
                    proof.hi[left] > exact / proof.hi[right]) return 0;
                low = proof.lo[left] * proof.lo[right];
                high = proof.hi[left] * proof.hi[right];
                ins = 0x1e600800u;                          /* fmul */
            } else if (op == JOP_DIVIDE || op == JOP_DIVIDE_NUM) {
                if (!proof.lo[left] || !proof.lo[right]) return 0;
                ins = 0x1e601800u;                          /* fdiv */
            } else {
                return 0;
            }
            l = aj_loop_source(&p, l, AJ_LOOP_LEFT);
            r = aj_loop_source(&p, r, AJ_LOOP_RIGHT);
            *p++ = ins | (r << 16) | (l << 5) | d;
        }
        aj_loop_save(&p, home);
        proof.lo[dst] = low;
        proof.hi[dst] = high;
        proof.dirty |= UINT64_C(1) << dst;
    }
    if (plan->sum == AJ_COUNTED_SLOTS) return 0;

    /* x0 = frame, w1 = iterations, x2 = current VM's poll view. Each
     * successful internal backedge consumes the original credit. Leave the
     * last latch (or an interrupting latch) wholly unexecuted for the VM. */
    uint32_t *out = code;
    aj_counted_poll_view(&out);
    *out++ = 0x1e6e1018u;                                  /* fmov d24,#1.0; outside the slot homes */
    aj_loop_inputs(&out, &proof);
    uint32_t *start = out;
    memcpy(out, body, (size_t)(p - body) * sizeof(*p));
    out += p - body;
    *out++ = 0x71000421u;                                  /* subs w1,w1,#1 */
    uint32_t *finished = out++;
    aj_counted_poll(&out, start);
    aj_counted_patch(finished, out, 0x54000000u);            /* b.eq */
    for (unsigned s = 0; s < plan->slots; ++s) {
        if (proof.dirty & (UINT64_C(1) << s))
            aj_counted_slot(&out, s, aj_loop_source(&out, proof.home[s], AJ_LOOP_LEFT), 1);
    }
    aj_loop_stack(&out, &proof, 1);
    *out++ = 0x2a0103e0u;                                  /* mov w0,w1 */
    *out++ = 0xd65f03c0u;                                  /* ret */
    return (int)(out - code);
}

static unsigned aj_counted_trips(const AJCountedPlan *plan, const Bender *frame) {
    uint64_t counter = frame[plan->counter].u64, bound = frame[plan->bound].u64;
    uint64_t sum = frame[plan->sum].u64 & UINT64_C(0x7fffffffffffffff);
    if (counter < UINT64_C(0x3ff0000000000000) || bound <= counter ||
        bound > UINT64_C(0x4130000000000000) || sum > UINT64_C(0x4630000000000000)) return 0;
    /* Guard the representations before FP work, including sticky status on
     * a fractional, NaN, or non-number refusal. */
    unsigned cshift = 1075u - (unsigned)(counter >> 52);
    unsigned bshift = 1075u - (unsigned)(bound >> 52);
    if ((counter & ((UINT64_C(1) << cshift) - 1)) ||
        (bound & ((UINT64_C(1) << bshift) - 1)) || !aj_fp_default()) return 0;
    unsigned n = (unsigned)frame[plan->bound].number - (unsigned)frame[plan->counter].number;
    return n < AJ_COUNTED_BATCH ? n : AJ_COUNTED_BATCH;
}

#include <bender-jit-scalar-loop.h>
#include <bender-jit-fill-loop.h>
#include <bender-jit-vector-update.h>
#include <bender-jit-array-copy.h>

static unsigned aj_loop_trips(const AJCountedPlan *p, Bender *frame, AJLoopKind kind,
                              void **data, unsigned *format) {
    if (kind == AJ_LOOP_SCALAR) return aj_scalar_guard(p, frame) ? AJ_COUNTED_BATCH : 0;
    if (kind == AJ_LOOP_FILL) return aj_fill_trips(p, frame, data, format);
    if (kind == AJ_LOOP_VECTOR_UPDATE) return aj_vector_update_trips(p, frame, data, format);
    if (kind == AJ_LOOP_ARRAY_COPY) return aj_array_copy_trips(p, frame, *data);
    return aj_counted_trips(p, frame);
}

static uint32_t aj_counted_hash(const uint32_t *words, unsigned n, unsigned slots) {
    uint32_t hash = UINT32_C(2166136261) ^ slots;
    for (unsigned pc = 0; pc <= n; ++pc) hash = (hash ^ words[pc]) * UINT32_C(16777619);
    return hash ^ (hash >> 16);
}

static int aj_counted_match(const AJCountedPlan *plan, const uint32_t *words,
                            unsigned n, unsigned slots, uint32_t hash) {
    return plan->hash == hash && plan->distance == n && plan->slots == slots &&
           !memcmp(plan->words, words, (n + 1) * sizeof(*words));
}

static int aj_read_bound(Bender *frame, uint32_t word, Bender *bound) {
    return bender_auto_jit_capture_bound(frame, word, bound) && aj_scalar_number_ok(*bound);
}

static __attribute__((noinline)) int aj_counted_prepare(const uint32_t *w, unsigned n, unsigned slots,
        Bender *frame, unsigned id, uint32_t hash, AJLoopKind kind, void *data) {
    if (AJ_READ(aj_blocked)) return 0;
    AJCountedPlan *p = aj_counted_warm + id;
    uint32_t code[AJ_COUNTED_CODE];
    static int (*const encode[])(AJCountedPlan *, const uint32_t *, uint32_t *) = {
        aj_counted_encode, aj_scalar_encode, aj_fill_encode, aj_vector_update_encode, aj_array_copy_encode
    };
    int words = 0;
    if (!aj_counted_match(p, w, n, slots, hash)) {
        *p = (AJCountedPlan){.distance = n, .slots = slots, .hash = hash};
        memcpy(p->words, w, (n + 1) * sizeof(*w));
        words = encode[kind](p, w, code);
        p->refused = !words;
    }
    /* Reject unsupported shapes before walking the defining frame chain. */
    if (p->refused || (kind == AJ_LOOP_SCALAR && data && !aj_read_bound(frame, w[0], data))) return 0;
    unsigned format;
    /* No executable allocation when the linked VM cannot provide polls. */
    if (kind == AJ_LOOP_ARRAY_COPY || kind == AJ_LOOP_VECTOR_UPDATE || (w[0] & 255u) == JOP_LOAD_UPVALUE) {
        BenderNativePollView view = {0};
        if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof view, &view)) return 0;
    }
    if (!aj_loop_trips(p, frame, kind, &data, &format) ||
        !aj_hot(++p->calls, AJ_HOT, 2, slots, 0, n, w)) return 0;
    unsigned empty = AJ_EMPTY;
    if (!__atomic_compare_exchange_n(aj_counted_phase + id, &empty, AJ_BUILDING, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return 0;
    uint64_t start = aj_reporting ? aj_now() : 0;
    if (!words) words = encode[kind](p, w, code);
    p->run = words ? (AJCountedBody)aj_seal(code, (size_t)words * sizeof(*code)) : NULL;
    if (aj_reporting) __atomic_fetch_add(&aj_compile_ns, aj_now() - start, __ATOMIC_RELAXED);
    if (!p->run) {
        __atomic_store_n(aj_counted_phase + id, AJ_REFUSED, __ATOMIC_RELEASE);
        return 0;
    }
    aj_counted_plans[id] = *p;
    AJ_COUNT(aj_published);
    __atomic_store_n(aj_counted_phase + id, AJ_READY, __ATOMIC_RELEASE);
    return 1;
}

static __attribute__((noinline)) int aj_counted_run(const uint32_t *w, unsigned n, unsigned slots,
                                                     Bender *frame, AJLoopKind kind, void *data) {
    Bender captured;
    if (kind == AJ_LOOP_SCALAR && (w[0] & 255u) == JOP_LOAD_UPVALUE) {
        /* The batch cannot call or yield with the snapshot live. It returns
         * to the VM at a latch that must poll or at the original side branch. */
        data = &captured;
    }
    uint32_t hash = aj_counted_hash(w, n, slots);
    const AJCountedPlan *p = NULL;
    for (unsigned probe = 0; probe < AJ_COUNTED_SITES; ++probe) {
        unsigned id = (hash + probe) % AJ_COUNTED_SITES;
        unsigned phase = __atomic_load_n(aj_counted_phase + id, __ATOMIC_ACQUIRE);
        if (phase == AJ_BUILDING) return 0;
        if (phase == AJ_EMPTY) {
            if (!aj_counted_prepare(w, n, slots, frame, id, hash, kind, data)) return 0;
        } else if (phase != AJ_READY || !aj_counted_match(aj_counted_plans + id, w, n, slots, hash)) {
            continue;
        } else if (kind == AJ_LOOP_SCALAR && data && !aj_read_bound(frame, w[0], &captured)) {
            return 0;
        }
        p = aj_counted_plans + id;
        break;
    }
    if (!p) return 0;
    unsigned format = 0;
    BenderNativePollView view = {0};
    unsigned trips = aj_loop_trips(p, frame, kind, &data, &format);
    if (!trips || !bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof view, &view)) return 0;
    if (kind == AJ_LOOP_VECTOR_UPDATE && !bender_native_poll_room_visible(&view, 0)) return 0;
    if (kind == AJ_LOOP_ARRAY_COPY) {
        AJArrayCopyData *copy = data;
        BenderFiber *fiber = copy->fiber;
        AJ_ARRAY_COPY_TEST_HOOK(w, fiber, frame, trips);
        if (fiber->stack_overflowed || !view.auto_suspend || !view.quantum || !view.remaining ||
            (*view.quantum && *view.remaining <= 0)) return 0;
    }
    unsigned result = p->run(frame, trips, &view, data, format);
    if (kind == AJ_LOOP_ARRAY_COPY) {
        unsigned completed = trips - (result >> 8), interrupted = result & 255u;
        if (completed && aj_reporting) {
            aj_note_entry();
            aj_record_seeded(p->calls);
            AJ_COUNT(aj_array_copy_entries);
            __atomic_fetch_add(&aj_array_copy_iterations, completed, __ATOMIC_RELAXED);
            if (((AJArrayCopyData *)data)->executor) {
                AJ_COUNT(aj_linked_copy_entries);
                __atomic_fetch_add(&aj_linked_copy_iterations, completed, __ATOMIC_RELAXED);
            }
        }
        return interrupted ? -(int)interrupted : (int)n;
    }
    if (aj_reporting) aj_record_seeded(p->calls);
    if (kind == AJ_LOOP_SCALAR) {
        if (aj_reporting) {
            aj_note_entry();
            AJ_COUNT(aj_scalar_entries);
            __atomic_fetch_add(&aj_scalar_iterations, result >> 8, __ATOMIC_RELAXED);
        }
        return (int)(result & 255);
    }
    if (kind != AJ_LOOP_VECTOR_UPDATE || (p->condition != p->load && p->condition != p->updated))
        frame[p->condition] = bender_wrap_boolean(1);
    if (aj_reporting) {
        aj_note_entry();
        if (kind == AJ_LOOP_FILL) {
            AJ_COUNT(aj_fill_entries);
            __atomic_fetch_add(&aj_fill_iterations, trips - result, __ATOMIC_RELAXED);
        } else if (kind == AJ_LOOP_VECTOR_UPDATE) {
            AJ_COUNT(aj_vector_update_entries);
            __atomic_fetch_add(&aj_vector_update_iterations, trips - result, __ATOMIC_RELAXED);
        } else {
            AJ_COUNT(aj_counted_entries);
            __atomic_fetch_add(&aj_counted_iterations, trips - result, __ATOMIC_RELAXED);
        }
    }
    return (int)n;
}

/* AI-authored: only the executor callback supplies an owner. The two
 * routes share an immutable instruction plan, never invocation data. */
static int aj_copy_batch(const uint32_t *w, unsigned slots, Bender *frame, BenderFuncDef *owner) {
    if (!aj_array_copy_enabled || slots > AJ_COUNTED_SLOTS ||
        (w[0] & 255u) != JOP_LESS_THAN || (w[2] & 255u) != JOP_CALL_1 ||
        (w[3] & 255u) != JOP_PUT || !aj_counted_head_exit(w, AJ_COPY_DISTANCE) ||
        !aj_counted_latch(w, AJ_COPY_DISTANCE) || !aj_counted_unit_step(w, AJ_COPY_DISTANCE)) return 0;
    AJArrayCopyData copy = {
        .call_pc = w + AJ_COPY_CALL_PC, .put_pc = w + AJ_COPY_PUT_PC,
        .truth = bender_wrap_true(), .executor = owner
    };
    return aj_counted_run(w, AJ_COPY_DISTANCE, slots, frame, AJ_LOOP_ARRAY_COPY, &copy);
}

static int aj_linked_copy(BenderFuncDef *d, const uint32_t *w, Bender *frame) {
    return aj_copy_batch(w, (unsigned)d->slotcount, frame, d);
}

static inline int aj_counted_loop(const uint32_t *w, unsigned n, unsigned slots, Bender *frame) {
    if (n < 4 || n > AJ_OPS || slots > AJ_COUNTED_SLOTS) return 0;
    unsigned head = w[0] & 255u;
    AJLoopKind kind;
    /* The VM's opcode screen is intentionally coarse. Check only fixed
     * prerequisites here; a candidate still needs the full shape and proof. */
    if (head == JOP_LESS_THAN) {
        if (n == 5 && (w[3] & 255u) == JOP_PUT) {
            if ((w[2] & 255u) == JOP_CALL_1) return aj_copy_batch(w, slots, frame, NULL);
            if ((w[2] & 255u) != JOP_LOAD_INTEGER) return 0;
            kind = AJ_LOOP_FILL;
        } else if (n == AJ_VECTOR_UPDATE_DISTANCE && aj_vector_update_enabled &&
                   aj_vector_update_shape(w, n)) {
            kind = AJ_LOOP_VECTOR_UPDATE;
        } else {
            if (!aj_counted_unit_step(w, n)) return 0;
            kind = AJ_LOOP_REDUCTION;
        }
        if (!aj_counted_head_exit(w, n)) return 0;
    } else {
        if (head == JOP_LOAD_UPVALUE) {
            if (!aj_capture_bound_enabled || !aj_scalar_capture_head(w, n)) return 0;
        } else if ((head != JOP_LESS_THAN_IMMEDIATE && head != JOP_GREATER_THAN_IMMEDIATE) ||
                   !aj_scalar_branch_matches(w[0], w[1])) {
            return 0;
        }
        kind = AJ_LOOP_SCALAR;
    }
    return aj_counted_latch(w, n) ? aj_counted_run(w, n, slots, frame, kind, NULL) : 0;
}
#undef AJ_ARRAY_COPY_TEST_HOOK
#endif
