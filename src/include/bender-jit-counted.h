/* AI-authored ARM64 lowering for bounded, head-tested numeric reductions.
 * The original bytecode is the plan key. No managed pointers are retained. */
#ifndef BENDER_JIT_COUNTED_H
#define BENDER_JIT_COUNTED_H

#include <bender-native-poll.h>

enum { AJ_COUNTED_SLOTS = 64, AJ_COUNTED_REGS = 16, AJ_COUNTED_BATCH = 128 };
typedef unsigned (*AJCountedBody)(Bender *, unsigned, const BenderNativePollView *);

typedef struct {
    uint32_t words[AJ_OPS + 1];
    unsigned distance, slots, counter, bound, condition, sum, calls;
    AJCountedBody run;
} AJCountedPlan;

typedef struct {
    /* 0 marks an unread/unwritten slot. D0..7 and D16..23 are volatile. */
    unsigned home[AJ_COUNTED_SLOTS];
    unsigned regs;
    uint64_t dirty, loaded;
    /* Positive integer bounds; hi == 0 for zero or a fractional result.
     * Only an integer with lo >= 1 can be a divisor. */
    uint64_t lo[AJ_COUNTED_SLOTS], hi[AJ_COUNTED_SLOTS];
} AJCountedProof;

static AJCountedPlan aj_counted_plan;
static __thread AJCountedPlan aj_counted_warm;
static unsigned aj_counted_phase;
static uint64_t aj_counted_entries, aj_counted_iterations;

static unsigned aj_counted_home(AJCountedProof *proof, unsigned slot) {
    if (!proof->home[slot] && proof->regs < AJ_COUNTED_REGS) {
        unsigned r = proof->regs++;
        proof->home[slot] = 1 + (r < 8 ? r : r + 8);
    }
    return proof->home[slot];
}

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

static int aj_counted_encode(AJCountedPlan *plan, const uint32_t *w, uint32_t *code) {
    unsigned n = plan->distance;
    plan->condition = (w[0] >> 8) & 255u;
    plan->counter = (w[0] >> 16) & 255u;
    plan->bound = w[0] >> 24;
    unsigned counter = plan->counter, bound = plan->bound, cond = plan->condition;
    if (counter >= plan->slots || bound >= plan->slots || cond >= plan->slots ||
        counter == bound || cond == counter || cond == bound ||
        (w[0] & 255u) != JOP_LESS_THAN ||
        w[1] != (JOP_JUMP_IF_NOT | (cond << 8) | (n << 16)) ||
        w[n - 1] != (JOP_ADD_IMMEDIATE | (counter << 8) | (counter << 16) | (1u << 24)) ||
        w[n] != (JOP_JUMP | ((0u - n) << 8))) return 0;

    uint32_t body[3 * AJ_OPS], *p = body;
    AJCountedProof proof = {0};
    proof.lo[counter] = proof.lo[bound] = 1;
    proof.hi[counter] = proof.hi[bound] = UINT64_C(1) << 20;
    plan->sum = AJ_COUNTED_SLOTS;
    for (unsigned pc = 2; pc < n; ++pc) {
        uint32_t word = w[pc];
        unsigned op = word & 255u, dst = (word >> 8) & 255u;
        unsigned left = (word >> 16) & 255u, right = word >> 24;
        if (dst >= plan->slots || dst == bound || dst == cond ||
            (dst == counter && pc != n - 1) || dst == plan->sum) return 0;

        unsigned d = aj_counted_home(&proof, dst);
        if (!d) return 0;
        uint64_t low = 0, high = 0;
        if (op == JOP_LOAD_INTEGER) {
            unsigned value = word >> 16;
            if (value > 32767) return 0;
            low = high = value;
            *p++ = 0x52800009u | (value << 5);              /* mov w9, #value */
            *p++ = 0x1e620120u | (d - 1);                  /* scvtf Ddst, w9 */
        } else if (pc == n - 1) {
            unsigned l = aj_counted_read(&proof, plan, counter);
            if (!l) return 0;
            aj_math(&p, AJ_ADD, d - 1, l - 1, 1, 1);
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
            *p++ = ins | ((r - 1) << 16) | ((l - 1) << 5) | (d - 1);
        }
        proof.lo[dst] = low;
        proof.hi[dst] = high;
        proof.dirty |= UINT64_C(1) << dst;
    }
    if (plan->sum == AJ_COUNTED_SLOTS) return 0;

    /* x0 = frame, w1 = iterations, x2 = current VM's poll view. Each
     * successful internal backedge consumes the original credit. Leave the
     * last latch (or an interrupting latch) wholly unexecuted for the VM. */
    uint32_t *out = code;
    *out++ = 0xf940004au | ((offsetof(BenderNativePollView, auto_suspend) / 8) << 10);
    *out++ = 0xf940004bu | ((offsetof(BenderNativePollView, quantum) / 8) << 10);
    *out++ = 0xf940004cu | ((offsetof(BenderNativePollView, remaining) / 8) << 10);
    for (unsigned s = 0; s < plan->slots; ++s) {
        if (proof.loaded & (UINT64_C(1) << s)) *out++ = 0xfd400000u | (s << 10) | (proof.home[s] - 1);
    }
    uint32_t *start = out;
    memcpy(out, body, (size_t)(p - body) * sizeof(*p));
    out += p - body;
    *out++ = 0x71000421u;                                  /* subs w1,w1,#1 */
    uint32_t *finished = out++;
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
    aj_counted_patch(finished, out, 0x54000000u);            /* b.eq */
    aj_counted_patch(interrupt, out, 0x3500000du);           /* cbnz w13 */
    aj_counted_patch(expired, out, 0x5400000du);             /* b.le */
    for (unsigned s = 0; s < plan->slots; ++s) {
        if (proof.dirty & (UINT64_C(1) << s)) *out++ = 0xfd000000u | (s << 10) | (proof.home[s] - 1);
    }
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

static int aj_counted_match(const AJCountedPlan *plan, const uint32_t *words, unsigned n, unsigned slots) {
    return plan->distance == n && plan->slots == slots &&
           !memcmp(plan->words, words, (n + 1) * sizeof(*words));
}

static __attribute__((noinline)) int aj_counted_prepare(const uint32_t *w, unsigned n,
                                                        unsigned slots, Bender *frame) {
    if (__atomic_load_n(&aj_counted_phase, __ATOMIC_ACQUIRE) != AJ_EMPTY || AJ_READ(aj_blocked)) return 0;
    AJCountedPlan *p = &aj_counted_warm;
    /* Bound the staging space: <=3 words per original op, plus at most
     * sixteen loads and sixteen stores and the fixed poll/return code. */
    uint32_t code[3 * AJ_OPS + 2 * AJ_COUNTED_REGS + 16];
    int words = 0;
    if (!aj_counted_match(p, w, n, slots)) {
        *p = (AJCountedPlan){.distance = n, .slots = slots};
        memcpy(p->words, w, (n + 1) * sizeof(*w));
        words = aj_counted_encode(p, w, code);
        if (!words) p->sum = AJ_COUNTED_SLOTS;
    }
    if (p->sum == AJ_COUNTED_SLOTS || !aj_counted_trips(p, frame) || ++p->calls < AJ_HOT) return 0;
    unsigned empty = AJ_EMPTY;
    if (!__atomic_compare_exchange_n(&aj_counted_phase, &empty, AJ_BUILDING, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return 0;
    if (!words) words = aj_counted_encode(p, w, code);
    uint64_t start = aj_reporting ? aj_now() : 0;
    p->run = words ? (AJCountedBody)aj_seal(code, (size_t)words * sizeof(*code)) : NULL;
    if (aj_reporting) __atomic_fetch_add(&aj_compile_ns, aj_now() - start, __ATOMIC_RELAXED);
    if (!p->run) {
        __atomic_store_n(&aj_counted_phase, AJ_REFUSED, __ATOMIC_RELEASE);
        return 0;
    }
    aj_counted_plan = *p;
    AJ_COUNT(aj_published);
    __atomic_store_n(&aj_counted_phase, AJ_READY, __ATOMIC_RELEASE);
    return 1;
}

static int aj_counted_loop(const uint32_t *w, unsigned n, unsigned slots, Bender *frame) {
    if (n < 5 || n > AJ_OPS || slots > AJ_COUNTED_SLOTS) return 0;
    if (__atomic_load_n(&aj_counted_phase, __ATOMIC_ACQUIRE) != AJ_READY &&
        !aj_counted_prepare(w, n, slots, frame)) return 0;
    const AJCountedPlan *p = &aj_counted_plan;
    if (!aj_counted_match(p, w, n, slots)) return 0;
    unsigned trips = aj_counted_trips(p, frame);
    if (!trips) return 0;
    BenderNativePollView view;
    if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof view, &view)) return 0;
    unsigned left = p->run(frame, trips, &view);
    frame[p->condition] = bender_wrap_boolean(1);
    if (aj_reporting) {
        aj_note_entry();
        AJ_COUNT(aj_counted_entries);
        __atomic_fetch_add(&aj_counted_iterations, trips - left, __ATOMIC_RELAXED);
    }
    return (int)n;
}
#endif
