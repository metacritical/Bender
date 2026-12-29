/* AI-authored ARM64 scalar loop with exits at original VM branches.
 * Included by bender-jit-counted.h after the common ARM64 helpers. */
#ifndef BENDER_JIT_SCALAR_LOOP_H
#define BENDER_JIT_SCALAR_LOOP_H

enum { AJ_SCALAR_EXP = 32, AJ_SCALAR_EXITS = 2, AJ_SCALAR_CAPTURE = 25 };
#define AJ_SCALAR_LIMIT UINT64_C(0x41f0000000000000)

typedef struct {
    uint32_t *branch;
    uint64_t dirty, boolean, truth;
    unsigned pc, cc;
} AJScalarExit;

typedef struct {
    AJCountedProof homes;
    unsigned exp[AJ_COUNTED_SLOTS];
    uint64_t boolean, truth;
    AJScalarExit exits[AJ_SCALAR_EXITS];
    unsigned exit_count;
} AJScalarProof;

static unsigned aj_scalar_read(AJScalarProof *p, unsigned slot, unsigned slots) {
    if (slot >= slots) return 0;
    uint64_t bit = UINT64_C(1) << slot;
    if (p->boolean & bit) return 0;
    if (!(p->homes.dirty & bit)) {
        p->homes.loaded |= bit;
        p->exp[slot] = AJ_SCALAR_EXP;
    }
    return aj_counted_home(&p->homes, slot);
}

static void aj_scalar_int(uint32_t **out, unsigned dst, unsigned imm16) {
    *(*out)++ = imm16 < 32768 ? 0x52800009u | (imm16 << 5) :
                0x12800009u | ((65535u - imm16) << 5);      /* mov w9,#imm */
    *(*out)++ = 0x1e620120u | dst;                         /* scvtf Ddst,w9 */
}

static inline int aj_scalar_branch_matches(uint32_t compare, uint32_t branch) {
    /* Match opcode and condition slot; require a nonnegative displacement. */
    return (branch & 0x8000ffffu) == (JOP_JUMP_IF_NOT | (compare & 0xff00u));
}

static inline int aj_scalar_capture_head(const uint32_t *w, unsigned n) {
    unsigned bound = (w[0] >> 8) & 255u;
    return (w[1] & 255u) == JOP_LESS_THAN && (w[1] >> 24) == bound &&
           aj_scalar_branch_matches(w[1], w[2]) && 2 + (w[2] >> 16) > n;
}

/* Admit the head test and at most one more test. The continuing path either
 * falls through or skips a single forward jmp out of the loop. The side exit
 * publishes the comparison and returns to the unexecuted conditional. */
static unsigned aj_scalar_test(AJScalarProof *p, uint32_t **out, const uint32_t *w,
                               unsigned pc, unsigned n, unsigned slots) {
    uint32_t word = w[pc], op = word & 255u, dst = (word >> 8) & 255u;
    unsigned left = (word >> 16) & 255u, right = word >> 24;
    if (dst >= slots || pc + 1 >= n || p->exit_count == AJ_SCALAR_EXITS) return 0;
    uint32_t branch = w[pc + 1];
    if (!aj_scalar_branch_matches(word, branch)) return 0;
    unsigned next = pc + 2, to = pc + 1 + (branch >> 16);
    int truth = to > n;
    if (!truth) {
        if (to != pc + 3 || to >= n || (w[next] & 255u) != JOP_JUMP ||
            (w[next] >> 8) >= 0x800000u || next + (w[next] >> 8) <= n) return 0;
        next = to;
    }
    unsigned l = aj_scalar_read(p, left, slots);
    if (!l) return 0;
    unsigned r = 24;
    if (op == JOP_LESS_THAN) {
        r = aj_scalar_read(p, right, slots);
        if (!r) return 0;
        r = aj_loop_source(out, r, AJ_LOOP_RIGHT);
    } else {
        aj_scalar_int(out, 24, (right >= 128 ? 65280u : 0u) | right);
    }
    l = aj_loop_source(out, l, AJ_LOOP_LEFT);
    *(*out)++ = 0x1e602000u | (r << 16) | (l << 5);   /* fcmp Dl,Dr */
    /* Both operands are finite. ARM conditions LT/GE and GT/LE invert. */
    unsigned cc = op == JOP_GREATER_THAN_IMMEDIATE ? 12u : 11u;
    uint64_t bit = UINT64_C(1) << dst;
    p->homes.dirty |= bit;
    p->boolean |= bit;
    AJScalarExit *exit = &p->exits[p->exit_count++];
    *exit = (AJScalarExit){.branch = (*out)++, .dirty = p->homes.dirty, .boolean = p->boolean,
        .truth = truth ? p->truth & ~bit : p->truth | bit, .pc = pc + 1, .cc = cc ^ (unsigned)truth};
    p->truth = truth ? p->truth | bit : p->truth & ~bit;
    return next;
}

static unsigned aj_scalar_assign(AJScalarProof *p, uint32_t **out, uint32_t word, unsigned slots) {
    unsigned op = word & 255u, dst = (word >> 8) & 255u;
    unsigned left = (word >> 16) & 255u, right = word >> 24;
    if (dst >= slots) return 0;
    unsigned home = aj_counted_home(&p->homes, dst);
    unsigned d = aj_loop_dest(home);
    unsigned bound = 15;
    if (op == JOP_LOAD_INTEGER) {
        aj_scalar_int(out, d, word >> 16);
    } else if (op == JOP_MOVE_NEAR) {
        unsigned l = aj_scalar_read(p, word >> 16, slots);
        if (!l) return 0;
        bound = p->exp[left];
        l = aj_loop_source(out, l, AJ_LOOP_LEFT);
        *(*out)++ = 0x1e604000u | (l << 5) | d; /* fmov Ddst,Dl */
    } else {
        unsigned math;
        int immediate = 0;
        switch (op) {
            case JOP_ADD: case JOP_ADD_NUM: math = AJ_ADD; break;
            case JOP_SUBTRACT: case JOP_SUBTRACT_NUM: math = AJ_SUB; break;
            case JOP_MULTIPLY: case JOP_MULTIPLY_NUM: math = AJ_MUL; break;
            case JOP_ADD_IMMEDIATE: math = AJ_ADD; immediate = 1; break;
            case JOP_SUBTRACT_IMMEDIATE: math = AJ_SUB; immediate = 1; break;
            case JOP_MULTIPLY_IMMEDIATE: math = AJ_MUL; immediate = 1; break;
            default: return 0;
        }
        unsigned l = aj_scalar_read(p, left, slots);
        unsigned r = immediate ? 0 : aj_scalar_read(p, right, slots);
        if (!l || (!immediate && !r)) return 0;
        unsigned a = p->exp[left], b = immediate ? 7 : p->exp[right];
        bound = math == AJ_MUL ? a + b : 1 + (a > b ? a : b);
        if (bound > 1023) return 0;
        /* The shared immediate emitter uses D16, which can hold a live
         * loop slot here. Materialize the immediate in our spare D24. */
        if (immediate) aj_scalar_int(out, 24, (right >= 128 ? 65280u : 0u) | right);
        l = aj_loop_source(out, l, AJ_LOOP_LEFT);
        r = immediate ? 24 : aj_loop_source(out, r, AJ_LOOP_RIGHT);
        aj_math(out, math, d, l, r, 0);
    }
    aj_loop_save(out, home);
    uint64_t bit = UINT64_C(1) << dst;
    p->homes.dirty |= bit;
    p->boolean &= ~bit;
    p->truth &= ~bit;
    p->exp[dst] = bound;
    return 1;
}

static void aj_scalar_store(uint32_t **out, const AJCountedProof *p,
                            uint64_t dirty, uint64_t boolean, uint64_t truth) {
    for (uint64_t bits = dirty; bits; bits &= bits - 1) {
        unsigned s = (unsigned)__builtin_ctzll(bits);
        uint64_t bit = UINT64_C(1) << s;
        if (boolean & bit) {
            unsigned tag = (unsigned)(bender_nanbox_tag(BENDER_BOOLEAN) >> 48);
            /* Boolean tag occupies the high 17 bits; preserve the low tag bit. */
            const unsigned low = (unsigned)((bender_nanbox_tag(BENDER_BOOLEAN) >> 32) & 65535u);
            *(*out)++ = 0xd2e0000du | (tag << 5);           /* movz x13,tag,lsl #48 */
            if (low) *(*out)++ = 0xf2c0000du | (low << 5); /* movk x13,low,lsl #32 */
            if (truth & bit) *(*out)++ = 0xb24001adu;        /* orr x13,x13,#1 */
            *(*out)++ = 0xf900000du | (s << 10);            /* str x13,[x0,#s*8] */
        } else {
            aj_counted_slot(out, s, aj_loop_source(out, p->home[s], AJ_LOOP_LEFT), 1);
        }
    }
}

static void aj_scalar_write_exit(uint32_t **out, const AJCountedProof *p, AJScalarExit exit) {
    aj_scalar_store(out, p, exit.dirty, exit.boolean, exit.truth);
    aj_loop_stack(out, p, 1);
    /* Return completed iterations in bits 8+ and the original PC offset
     * in bits 0..7. A partial iteration is represented by its frame/PC. */
    *(*out)++ = 0x4b010040u;                               /* sub w0,w2,w1 */
    *(*out)++ = 0x53185c00u;                               /* lsl w0,w0,#8 */
    *(*out)++ = 0x11000000u | (exit.pc << 10);              /* add w0,w0,#pc */
    *(*out)++ = 0xd65f03c0u;                               /* ret */
}

static int aj_scalar_encode(AJCountedPlan *plan, const uint32_t *w, uint32_t *code) {
    unsigned n = plan->distance, slots = plan->slots;
    unsigned head = w[0] & 255u;
    int capture = head == JOP_LOAD_UPVALUE;
    if ((!capture && head != JOP_LESS_THAN_IMMEDIATE && head != JOP_GREATER_THAN_IMMEDIATE) ||
        !aj_counted_latch(w, n)) return 0;
    uint32_t body[5 * AJ_OPS], *p = body;
    AJScalarProof proof = {0};
    unsigned pc = 0;
    aj_loop_rank(&proof.homes, w + capture, n - capture);
    if (capture) {
        unsigned bound = (w[0] >> 8) & 255u;
        if (bound >= slots || !aj_scalar_capture_head(w, n)) return 0;
        /* Reproduce LDU at every head, even if the body overwrote its
         * destination. This also materializes the actual bound on a head exit. */
        unsigned home = aj_counted_home(&proof.homes, bound);
        *p++ = 0x1e604000u | (AJ_SCALAR_CAPTURE << 5) | aj_loop_dest(home);
        aj_loop_save(&p, home);
        proof.homes.dirty |= UINT64_C(1) << bound;
        proof.exp[bound] = AJ_SCALAR_EXP;
        pc = aj_scalar_test(&proof, &p, w, 1, n, slots);
        if (!pc) return 0;
    }
    for (; pc < n;) {
        unsigned op = w[pc] & 255u;
        if (op == JOP_LESS_THAN_IMMEDIATE || op == JOP_GREATER_THAN_IMMEDIATE) {
            pc = aj_scalar_test(&proof, &p, w, pc, n, slots);
            if (!pc) return 0;
        } else if (!aj_scalar_assign(&proof, &p, w[pc++], slots)) {
            return 0;
        }
    }
    const AJCountedProof *homes = &proof.homes;
    if (homes->loaded & proof.boolean) return 0;
    plan->inputs = homes->loaded;

    uint32_t *out = code;
    aj_counted_poll_view(&out);
    *out++ = 0x2a0103e2u;                                  /* mov w2,w1 */
    *out++ = 0xd2f07c0eu;                                  /* movz x14,#0x83e0,lsl #48 */
    if (capture)
        *out++ = 0xfd400060u | AJ_SCALAR_CAPTURE;           /* ldr d25,[x3] */
    aj_loop_inputs(&out, homes);
    uint32_t *start = out;
    memcpy(out, body, (size_t)(p - body) * sizeof(*p));
    out += p - body;
    *out++ = 0x71000421u;                                  /* subs w1,w1,#1 */
    uint32_t *finished = out++;
    uint32_t *guards[AJ_OPS];
    unsigned guard_count = 0;
    for (uint64_t bits = homes->loaded & homes->dirty; bits; bits &= bits - 1) {
        unsigned s = (unsigned)__builtin_ctzll(bits);
        if (proof.exp[s] <= AJ_SCALAR_EXP) continue;
        unsigned reg = aj_loop_source(&out, homes->home[s], AJ_LOOP_LEFT);
        *out++ = 0x9e66000du | (reg << 5);  /* fmov x13,Ds */
        *out++ = 0xeb0d05dfu;                              /* cmp x14,x13,lsl #1 */
        guards[guard_count++] = out++;
    }
    aj_counted_poll(&out, start);
    aj_counted_patch(finished, out, 0x54000000u);            /* b.eq */
    for (unsigned i = 0; i < guard_count; ++i) {
        aj_counted_patch(guards[i], out, 0x54000003u);       /* b.lo */
    }
    aj_scalar_write_exit(&out, homes, (AJScalarExit){
        .dirty = homes->dirty, .boolean = proof.boolean, .truth = proof.truth, .pc = n
    });
    for (unsigned i = 0; i < proof.exit_count; ++i) {
        AJScalarExit exit = proof.exits[i];
        aj_counted_patch(start + (exit.branch - body), out, 0x54000000u | exit.cc);
        /* A side exit can precede writes made by the last complete
         * iteration. Those values are resident in registers only after
         * at least one full iteration. The prefix overwrites its own slots. */
        uint64_t inherited = homes->dirty & ~exit.dirty;
        if (inherited) {
            *out++ = 0x6b02003fu;                          /* cmp w1,w2 */
            uint32_t *first = out++;
            aj_scalar_store(&out, homes, inherited, proof.boolean, proof.truth);
            aj_counted_patch(first, out, 0x54000000u);      /* b.eq */
        }
        aj_scalar_write_exit(&out, homes, exit);
    }
    return (int)(out - code);
}

static int aj_scalar_number_ok(Bender value) {
    return (value.u64 & UINT64_C(0x7fffffffffffffff)) <= AJ_SCALAR_LIMIT;
}

static unsigned aj_scalar_guard(const AJCountedPlan *plan, const Bender *frame) {
    for (uint64_t bits = plan->inputs; bits; bits &= bits - 1) {
        unsigned s = (unsigned)__builtin_ctzll(bits);
        if (!aj_scalar_number_ok(frame[s])) return 0;
    }
    return aj_fp_default();
}
#endif
