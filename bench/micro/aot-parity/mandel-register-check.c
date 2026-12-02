/* AI-authored differential of the two C executors extracted from emitted AOT.
 * Observe (but do not replace) the real VM poll. No changes to the runtime. */
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include <string.h>
#include "state.h"

enum { SLOTS = 9, MAX_POLLS = 81 };
typedef struct {
    uint64_t slots[SLOTS];
    int remaining, exceptions;
} Snapshot;
typedef struct {
    Snapshot at_poll[MAX_POLLS], exit;
    int count, pc, result;
    uint32_t word;
} Trace;

static Bender *observed;
static Trace *trace;
static int entries, checks, parks, refused, resumed;

static void snapshot(Snapshot *out) {
    for (int k = 0; k < SLOTS; k++) out->slots[k] = observed[k].u64;
    out->remaining = bender_vm.quantum_remaining;
    out->exceptions = fetestexcept(FE_ALL_EXCEPT);
}

static int observing_poll(int condition) {
    assert(condition == 1 && trace->count < MAX_POLLS);
    snapshot(&trace->at_poll[trace->count++]);
    return bender_native_poll(condition);
}

#define bender_native_poll observing_poll
#define MANDEL_WITNESS_ENTER() (++entries)
#include "mandel-extract.h"
#undef bender_native_poll

static Trace execute(const BenderNativeCode *code, const Bender *initial, int start,
                     int budget, int suspend, int exceptions) {
    Trace out = {0};
    Bender slots[SLOTS];
    uint32_t words[23];
    memcpy(slots, initial, sizeof slots);
    memcpy(words, code->words, sizeof words);
    BenderFiber f = {.data = slots, .maxstack = SLOTS + 1};
    BenderFuncDef d = {.bytecode = words};
    uint32_t *pc = words + start;
    trace = &out;
    observed = slots;
    bender_vm.quantum = budget >= 0;
    bender_vm.quantum_remaining = budget;
    if (suspend) bender_interpreter_interrupt(NULL);
    assert(!feclearexcept(FE_ALL_EXCEPT));
    if (exceptions) assert(!feraiseexcept(exceptions));
    out.result = code->execute(&f, &d, &pc);
    snapshot(&out.exit);
    out.pc = (int)(pc - words);
    out.word = *pc;
    if (suspend) bender_interpreter_interrupt_handled(NULL);
    return out;
}

static int equal_snapshot(const Snapshot *a, const Snapshot *b) {
    return !memcmp(a->slots, b->slots, sizeof a->slots) &&
           a->remaining == b->remaining && a->exceptions == b->exceptions;
}

static Trace pair(const Bender *initial, int pc, int budget, int suspend,
                  int ex, int expect_entry) {
    Trace a = execute(&nx_original_code, initial, pc, budget, suspend, ex);
    int before = entries;
    Trace b = execute(&nx_candidate_code, initial, pc, budget, suspend, ex);
    if (!(entries - before == (EXPECT_ACTIVE && expect_entry) &&
          a.result == b.result && a.pc == b.pc && a.word == b.word &&
          a.count == b.count && equal_snapshot(&a.exit, &b.exit))) {
        fprintf(stderr, "Mismatch at start PC %d budget %d: end PC %d/%d, polls %d/%d\n",
                pc, budget, a.pc, b.pc, a.count, b.count);
        abort();
    }
    for (int i = 0; i < a.count; i++) assert(equal_snapshot(a.at_poll+i, b.at_poll+i));
    if (a.result == BENDER_NATIVE_INTERRUPT) {
        assert(a.pc == 21 && a.word == UINT32_C(4294962716) && a.count > 0);
        assert(suspend ? a.exit.remaining == budget : a.exit.remaining <= 0);
        ++parks;
    }
    if (!EXPECT_ACTIVE || !expect_entry) ++refused;
    ++checks;
    return a;
}

static void init(Bender *slots, Bender cr, Bender ci) {
    slots[0] = cr;
    slots[1] = ci;
    for (int k = 2; k < SLOTS; k++) slots[k] = bender_wrap_number(k + 0.125);
}

int main(void) {
    assert(!bender_init());
    assert(!memcmp(nx_original_code.words, nx_candidate_code.words, 23 * sizeof(uint32_t)));
    /* Six accepted bit patterns, then finite out-of-domain, infinities,
     * quiet NaN, signalling NaN and a non-number. Do not box untrusted NaNs. */
    const Bender values[] = {
        {.number = 0.0}, {.number = -0.0}, {.number = -2.0}, {.number = 2.0},
        {.number = -0.75}, {.u64 = UINT64_C(1)},
        {.number = 2.0000000000000004}, {.number = INFINITY}, {.number = -INFINITY},
        {.u64 = UINT64_C(0x7ff8000000000000)}, {.u64 = UINT64_C(0x7ff0000000000001)},
        bender_wrap_nil()
    };
    const int budgets[] = {-1, 0, 1, 2, 3, 79, 80, 81};
    Bender slots[SLOTS];
    for (int i = 0; i < (int)(sizeof values / sizeof values[0]); i++)
        for (int j = 0; j < (int)(sizeof values / sizeof values[0]); j++) {
            init(slots, values[i], values[j]);
            for (int k = 0; k < (int)(sizeof budgets / sizeof budgets[0]); k++)
                pair(slots, 0, budgets[k], 0, 0, i < 6 && j < 6);
        }
    init(slots, values[0], values[0]);
    for (int pc = 1; pc < 23; pc++) pair(slots, pc, 2, 0, 0, 0);
    Trace interrupt = pair(slots, 0, 17, 1, FE_DIVBYZERO, 1);
    assert(interrupt.result == BENDER_NATIVE_INTERRUPT && interrupt.count == 1);
    /* Refill and re-enter the exact PC21 after every park. Budget 2 allows
     * the replayed taken jump and one complete iteration per refill. */
    Trace t = pair(slots, 0, 1, 0, 0, 1);
    assert(t.result == BENDER_NATIVE_INTERRUPT && t.exit.slots[4] == UINT64_C(0x3ff0000000000000));
    while (t.result == BENDER_NATIVE_INTERRUPT) {
        assert(++resumed <= 80);
        for (int k = 0; k < SLOTS; k++) slots[k].u64 = t.exit.slots[k];
        t = pair(slots, t.pc, 2, 0, t.exit.exceptions, 0);
    }
    assert(resumed == 80 && t.pc == 22 && t.word == 1027);
    assert(t.exit.slots[4] == bender_wrap_number(80.0).u64);

    init(slots, values[4], bender_wrap_number(0.12));
    int round_modes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    for (int i = 0; i < 4; i++) {
        assert(!fesetround(round_modes[i]));
        pair(slots, 0, 2, 0, 0, 1);
        pair(slots, 0, -1, 0, FE_DIVBYZERO, 1);
    }
    assert(!fesetround(FE_TONEAREST));

    bender_vm.profile_table = bender_table(1);
    pair(slots, 0, 2, 0, 0, 0);
    bender_vm.profile_table = NULL;
#if BENDER_NATIVE_TELEMETRY
#define CHECK_STAT(K) assert(nx_original_##K == nx_candidate_##K)
    CHECK_STAT(entries); CHECK_STAT(edges); CHECK_STAT(fallbacks);
    CHECK_STAT(ops); CHECK_STAT(vmexits); CHECK_STAT(conts);
#undef CHECK_STAT
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
    assert(!memcmp(nx_original_retired, nx_candidate_retired, sizeof nx_original_retired));
    assert(!memcmp(nx_original_retired_overflow, nx_candidate_retired_overflow,
                   sizeof nx_original_retired_overflow));
#endif
    printf("checks=%d scalar_entries=%d parks=%d generic_entries=%d resumed=%d\n",
           checks, entries, parks, refused, resumed);
    bender_deinit();
    return 0;
}
