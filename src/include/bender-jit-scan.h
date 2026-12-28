/* AI-authored linear scan for direct arithmetic regions, following the
 * user's Poletto/Sarkar example. Called only after aj_encode validates
 * every word, operand, magnitude bound and the region's exit. */
#ifndef BENDER_JIT_SCAN_H
#define BENDER_JIT_SCAN_H

#ifdef BENDER_DIRECT_ARM64
/* X0 frame; W9/D16 immediate; D8..15 are callee-saved. */
static const unsigned char aj_pool[] = {
    0,1,2,3,4,5,6,7,17,18,19,20,21,22,23,24,25,26,27,28,29
};
enum { AJ_LEFT = 30, AJ_RIGHT = 31 };
#else
/* SysV RDI frame; EAX and XMM8 reserved by aj_math. Restrict the
 * remaining SSE2 instructions to low registers (no REX prefix). */
static const unsigned char aj_pool[] = {0,1,2,3,4,5};
enum { AJ_LEFT = 6, AJ_RIGHT = 7 };
#endif
enum { AJ_REGS = sizeof aj_pool, AJ_VALUES = AJ_SLOTS + AJ_OPS };

typedef struct {
    unsigned char start, end, slot;
    int reg, spill;
} AJInterval;
typedef struct {
    unsigned char op, dst, lhs, rhs, immediate;
} AJInstruction;
typedef struct {
    AJInterval values[AJ_VALUES];
    AJInstruction ops[AJ_OPS];
    unsigned current[AJ_SLOTS]; /* one-based; zero means no definition */
    unsigned count, spills;
} AJScan;

static unsigned aj_define(AJScan *p, unsigned slot, unsigned pos) {
    unsigned id = p->count++;
    p->values[id] = (AJInterval){pos, pos, slot, -1, -1};
    p->current[slot] = id + 1;
    return id;
}

static unsigned aj_use(AJScan *p, unsigned slot, unsigned pos) {
    /* Inputs can start at first use: all VM stores follow the last op. */
    unsigned id = p->current[slot] ? p->current[slot] - 1 : aj_define(p, slot, pos);
    p->values[id].end = pos;
    return id;
}

static void aj_record(AJScan *p, unsigned k, unsigned op, unsigned a,
                      unsigned b, unsigned c, int immediate) {
    /* Version each assignment, including a = b - a. Read before write
     * lets the destination reuse either dying operand's physical home. */
    unsigned left = aj_use(p, b, 2 * k);
    unsigned right = immediate ? c : aj_use(p, c, 2 * k);
    unsigned dst = aj_define(p, a, 2 * k + 1);
    p->ops[k] = (AJInstruction){op, dst, left, right, immediate};
}

static void aj_allocate(AJScan *p, unsigned dirty, unsigned n, unsigned budget) {
    /* The VM can inspect every dirty slot at the return or loop boundary.
     * No edge inside this region calls, polls, branches or deoptimizes. */
    for (unsigned bits = dirty; bits; bits &= bits - 1)
        p->values[p->current[__builtin_ctz(bits)] - 1].end = 2 * n;
    AJInterval *active[AJ_REGS];
    unsigned count = 0, available = (1u << budget) - 1;
    /* Creation order is start order. Active is sorted by increasing end.
     * Eviction changes the entire interval before any code is emitted. */
    for (unsigned i = 0; i < p->count; i++) {
        AJInterval *v = &p->values[i];
        while (count && active[0]->end < v->start) {
            available |= 1u << active[0]->reg;
            --count;
            memmove(active, active + 1, count * sizeof(*active));
        }
        if (available) {
            v->reg = __builtin_ctz(available);
            available &= available - 1;
        } else {
            AJInterval *victim = active[count - 1];
            if (victim->end > v->end) {
                --count;
                v->reg = victim->reg;
                victim->reg = -1;
            } else {
                victim = v;
            }
            /* Even starts are immutable VM inputs, already in memory. */
            if (victim->start & 1) victim->spill = (int)p->spills++;
            if (victim == v) continue;
        }
        unsigned j = count++;
        while (j && active[j - 1]->end > v->end) {
            active[j] = active[j - 1];
            j--;
        }
        active[j] = v;
    }
}

static void aj_adjust(AJEmitter *emit, unsigned bytes, int restore) {
    if (!bytes) return;
#ifdef BENDER_DIRECT_ARM64
    *(*emit)++ = (restore ? 0x910003ffu : 0xd10003ffu) | (bytes << 10);
#else
    /* RSP is 8 mod 16 on SysV entry. Align the spill area. */
    bytes += 8;
    AJEmitter q = *emit;
    *q++ = 0x48; *q++ = 0x81; *q++ = restore ? 0xc4 : 0xec;
    memcpy(q, &bytes, 4);
    *emit = q + 4;
#endif
}

static void aj_transfer(AJEmitter *emit, unsigned reg, unsigned slot, int stack, int store) {
#ifdef BENDER_DIRECT_ARM64
    *(*emit)++ = (store ? 0xfd000000u : 0xfd400000u) | (slot << 10)
               | (stack ? 31u << 5 : 0u) | reg;
#else
    AJEmitter q = *emit;
    *q++ = 0xf2; *q++ = 0x0f; *q++ = store ? 0x11 : 0x10;
    *q++ = (unsigned char)((slot < 16 ? 0x40 : 0x80) | (reg << 3) | (stack ? 4 : 7));
    if (stack) *q++ = 0x24; /* SIB [rsp + offset] */
    unsigned offset = slot * 8;
    if (slot < 16) *q++ = (unsigned char)offset;
    else { memcpy(q, &offset, 4); q += 4; }
    *emit = q;
#endif
}

static unsigned aj_fetch(AJEmitter *emit, const AJInterval *v, unsigned scratch) {
    if (v->reg >= 0) return aj_pool[v->reg];
    if (v->spill >= 0) aj_transfer(emit, scratch, v->spill, 1, 0);
    else aj_transfer(emit, scratch, v->slot, 0, 0);
    return scratch;
}

static int aj_rewrite(AJScan *p, unsigned dirty, unsigned n, uint32_t *out) {
    AJEmitter emit = aj_begin(out);
    unsigned bytes = (p->spills * 8 + 15) & ~15u;
    aj_adjust(&emit, bytes, 0);
    unsigned next = 0;
    for (unsigned k = 0; k < n; ++k) {
        while (next < p->count && p->values[next].start <= 2 * k) {
            const AJInterval *v = &p->values[next++];
            if (!(v->start & 1) && v->reg >= 0)
                aj_transfer(&emit, aj_pool[v->reg], v->slot, 0, 0);
        }
        AJInstruction ins = p->ops[k];
        const AJInterval *dst = &p->values[ins.dst];
        unsigned a = dst->reg < 0 ? AJ_LEFT : aj_pool[dst->reg];
        unsigned b = aj_fetch(&emit, &p->values[ins.lhs], AJ_LEFT);
        unsigned c = ins.immediate ? ins.rhs : aj_fetch(&emit, &p->values[ins.rhs], AJ_RIGHT);
        aj_math(&emit, ins.op, a, b, c, ins.immediate);
        if (dst->spill >= 0) aj_transfer(&emit, a, dst->spill, 1, 1);
    }
    for (unsigned bits = dirty; bits; bits &= bits - 1) {
        unsigned s = __builtin_ctz(bits);
        unsigned r = aj_fetch(&emit, &p->values[p->current[s] - 1], AJ_LEFT);
        aj_transfer(&emit, r, s, 0, 1);
    }
    aj_adjust(&emit, bytes, 1);
    return aj_finish(&emit, out);
}
#endif
