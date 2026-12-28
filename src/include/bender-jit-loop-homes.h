/* AI-authored ARM64 allocation for the single-latch reduction and scalar
 * CFGs. Every dirty slot is observable on the latch exit, and an earlier
 * branch can inherit its value from the previous iteration. Give each slot
 * one stable location across those edges; never use the VM as spill space. */
#ifndef BENDER_JIT_LOOP_HOMES_H
#define BENDER_JIT_LOOP_HOMES_H

enum { AJ_LOOP_SPILL = 33, AJ_LOOP_DST = 29, AJ_LOOP_LEFT = 30, AJ_LOOP_RIGHT = 31 };

static unsigned aj_counted_home(AJCountedProof *p, unsigned s) {
    if (!p->home[s]) {
        if (p->regs < AJ_COUNTED_REGS) {
            unsigned r = p->regs++;
            p->home[s] = 1 + (r < 8 ? r : r + 8);
        } else {
            p->home[s] = AJ_LOOP_SPILL + p->spills++;
        }
    }
    return p->home[s];
}

/* Allocation hints only. The encoder independently validates every operand
 * and computes the actual input/dirty masks. Prioritize loop-carried values
 * and then repeated reads over write-only frame results. */
static void aj_loop_rank(AJCountedProof *p, const uint32_t *w, unsigned n) {
    unsigned reads[AJ_COUNTED_SLOTS] = {0};
    uint64_t defined = 0, live = 0;
    for (unsigned pc = 0; pc < n; ++pc) {
        unsigned op = w[pc] & 255u, a = (w[pc] >> 8) & 255u;
        unsigned b = (w[pc] >> 16) & 255u, c = w[pc] >> 24;
        if (op == JOP_JUMP || op == JOP_JUMP_IF_NOT) continue;
        if (op != JOP_LOAD_INTEGER && b < AJ_COUNTED_SLOTS) {
            live |= (UINT64_C(1) << b) & ~defined;
            ++reads[b];
        }
        if (op == JOP_LESS_THAN_IMMEDIATE || op == JOP_GREATER_THAN_IMMEDIATE ||
            op == JOP_LESS_THAN) continue;
        if (op != JOP_LOAD_INTEGER && op != JOP_MOVE_NEAR &&
            op != JOP_ADD_IMMEDIATE && op != JOP_SUBTRACT_IMMEDIATE &&
            op != JOP_MULTIPLY_IMMEDIATE && c < AJ_COUNTED_SLOTS) {
            live |= (UINT64_C(1) << c) & ~defined;
            ++reads[c];
        }
        if (a < AJ_COUNTED_SLOTS) defined |= UINT64_C(1) << a;
    }
    for (uint64_t bits = live & defined; bits; bits &= bits - 1)
        reads[__builtin_ctzll(bits)] += 2 * AJ_OPS + 1;
    while (p->regs < AJ_COUNTED_REGS) {
        unsigned best = 0;
        for (unsigned s = 1; s < AJ_COUNTED_SLOTS; ++s)
            if (reads[s] > reads[best]) best = s;
        if (!reads[best]) break;
        aj_counted_home(p, best);
        reads[best] = 0;
    }
}

static unsigned aj_loop_dest(unsigned home) {
    return home < AJ_LOOP_SPILL ? home - 1 : AJ_LOOP_DST;
}

static unsigned aj_loop_source(uint32_t **out, unsigned home, unsigned scratch) {
    if (home < AJ_LOOP_SPILL) return home - 1;
    aj_transfer(out, scratch, home - AJ_LOOP_SPILL, 1, 0);
    return scratch;
}

static void aj_loop_save(uint32_t **out, unsigned home) {
    if (home >= AJ_LOOP_SPILL)
        aj_transfer(out, AJ_LOOP_DST, home - AJ_LOOP_SPILL, 1, 1);
}

static void aj_loop_stack(uint32_t **out, const AJCountedProof *p, int restore) {
    aj_adjust(out, (p->spills * 8 + 15) & ~15u, restore);
}

static void aj_loop_inputs(uint32_t **out, const AJCountedProof *p) {
    aj_loop_stack(out, p, 0);
    for (uint64_t bits = p->loaded; bits; bits &= bits - 1) {
        unsigned s = __builtin_ctzll(bits);
        aj_transfer(out, aj_loop_dest(p->home[s]), s, 0, 0);
        aj_loop_save(out, p->home[s]);
    }
}
#endif
