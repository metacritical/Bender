/* AI-authored oracle for ARM64 counted-loop code and original latch state. */
#define BENDER_JIT_LOOP_PROBE 1
#include <bender-auto-jit.h>
#include <assert.h>
#include <fenv.h>
#include <math.h>

#if defined(BENDER_AUTO_JIT_MAC)
enum { COUNT = 17, BOUND, CONDITION, SUM, SQUARE, ONE, TERM, SLOTS };

static const uint32_t reduction[] = {
    JOP_LESS_THAN | (CONDITION << 8) | (COUNT << 16) | (BOUND << 24),
    JOP_JUMP_IF_NOT | (CONDITION << 8) | (7 << 16),
    JOP_MULTIPLY | (SQUARE << 8) | (COUNT << 16) | (COUNT << 24),
    JOP_LOAD_INTEGER | (ONE << 8) | (1 << 16),
    JOP_DIVIDE | (TERM << 8) | (ONE << 16) | (SQUARE << 24),
    JOP_ADD | (SUM << 8) | (SUM << 16) | (TERM << 24),
    JOP_ADD_IMMEDIATE | (COUNT << 8) | (COUNT << 16) | (1 << 24),
    JOP_JUMP | (UINT32_C(0xfffff9) << 8)
};

static void compare(const AJCountedPlan *plan, unsigned trips, unsigned done,
                    int32_t enabled, int32_t remaining, BenderAtomicInt suspend) {
    Bender frame[SLOTS], expected[SLOTS];
    for (unsigned i = 0; i < SLOTS; ++i) frame[i] = bender_wrap_nil();
    frame[COUNT] = bender_wrap_number(2);
    frame[SUM] = bender_wrap_number(-0.0);
    memcpy(expected, frame, sizeof frame);
    int32_t before = remaining;
    BenderNativePollView view = {&suspend, &enabled, &remaining};
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(plan->run(frame, trips, &view, NULL, 0) == trips - done);
    int flags = fetestexcept(FE_ALL_EXCEPT);
    assert(remaining == before - (enabled ? (int32_t)done - 1 : 0));
    assert(!feclearexcept(FE_ALL_EXCEPT));
    double sum = -0.0;
    for (unsigned i = 2; i < done + 2; ++i) {
        volatile double square = (double)i * (double)i;
        volatile double term = 1.0 / square;
        sum += term;
        expected[SQUARE] = bender_wrap_number(square);
        expected[ONE] = bender_wrap_number(1);
        expected[TERM] = bender_wrap_number(term);
    }
    expected[COUNT] = bender_wrap_number(done + 2);
    expected[SUM] = bender_wrap_number(sum);
    assert(!memcmp(frame, expected, sizeof frame));
    assert(fetestexcept(FE_ALL_EXCEPT) == flags);
}

/* Keep the counter and accumulator hot while forcing temporary spills.
 * Check all frame values, including the slot using D16 (leaf scratch). */
static void wide_reduction(void) {
    enum { LATCH = 21, TRIPS = 128 };
    uint32_t code[AJ_COUNTED_CODE], words[LATCH + 1];
    words[0] = reduction[0];
    words[1] = JOP_JUMP_IF_NOT | (CONDITION << 8) | (LATCH << 16);
    for (unsigned i = 0; i < 17; ++i) words[i + 2] = JOP_LOAD_INTEGER | (i << 8) | ((i + 3) << 16);
    words[19] = JOP_ADD | (SUM << 8) | (SUM << 16) | (16 << 24);
    words[20] = reduction[6];
    words[LATCH] = JOP_JUMP | ((0u - LATCH) << 8);
    AJCountedPlan plan = {.distance = LATCH, .slots = SLOTS};
    int n = aj_counted_encode(&plan, words, code);
    assert(n);
    AJCountedBody run = (AJCountedBody)aj_seal(code, (size_t)n * sizeof(*code));
    assert(run);
    Bender frame[SLOTS];
    for (unsigned i = 0; i < SLOTS; ++i) frame[i] = bender_wrap_nil();
    frame[COUNT] = bender_wrap_number(2);
    frame[BOUND] = bender_wrap_number(TRIPS + 2);
    frame[SUM] = bender_wrap_number(0);
    assert(aj_counted_trips(&plan, frame) == TRIPS);
    int32_t enabled = 0, remaining = 0;
    BenderAtomicInt suspend = 0;
    BenderNativePollView view = {&suspend, &enabled, &remaining};
    assert(!run(frame, TRIPS, &view, NULL, 0));
    assert(frame[SUM].u64 == bender_wrap_number(TRIPS * 19).u64);
    assert(frame[COUNT].u64 == bender_wrap_number(TRIPS + 2).u64);
    for (unsigned i = 0; i < 17; ++i) assert(frame[i].u64 == bender_wrap_number(i + 3).u64);
    munmap((void *)run, (size_t)sysconf(_SC_PAGESIZE));
}

int main(void) {
    AJCountedPlan plan = {.distance = 7, .slots = SLOTS};
    uint32_t code[3 * AJ_OPS + 2 * AJ_COUNTED_REGS + 16], mutated[8];
    for (unsigned pc = 0; pc < 8; ++pc) {
        memcpy(mutated, reduction, sizeof mutated);
        mutated[pc] ^= 0x80u;
        assert(!aj_counted_encode(&plan, mutated, code));
    }
    memcpy(mutated, reduction, sizeof mutated);
    mutated[3] = JOP_LOAD_INTEGER | (ONE << 8);
    mutated[4] = JOP_DIVIDE | (TERM << 8) | (COUNT << 16) | (ONE << 24);
    assert(!aj_counted_encode(&plan, mutated, code));
    int words = aj_counted_encode(&plan, reduction, code);
    assert(words);
    plan.run = (AJCountedBody)aj_seal(code, (size_t)words * sizeof(*code));
    assert(plan.run);
    compare(&plan, 1, 1, 1, 1, 0);
    compare(&plan, 128, 128, 0, 0, 0);
    compare(&plan, 128, 128, 1, 200, 0);
    compare(&plan, 128, 3, 1, 3, 0);
    compare(&plan, 128, 1, 1, 120, 1);
    munmap((void *)plan.run, (size_t)sysconf(_SC_PAGESIZE));

    Bender frame[SLOTS];
    frame[COUNT] = bender_wrap_number(2.5);
    frame[BOUND] = bender_wrap_number(10000.0);
    frame[SUM] = bender_wrap_number(-0.0);
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(aj_counted_trips(&plan, frame) == 0);
    frame[COUNT] = bender_wrap_number(0.0);
    assert(aj_counted_trips(&plan, frame) == 0);
    frame[COUNT] = bender_wrap_number(2.0);
    frame[SUM] = bender_wrap_number(INFINITY);
    assert(aj_counted_trips(&plan, frame) == 0);
    assert(!fetestexcept(FE_ALL_EXCEPT));
    wide_reduction();
    puts("counted loop: exact slots and FP status, breakpoint and range refusals, latch poll accounting");
    return 0;
}
#else
int main(void) { return 0; }
#endif
