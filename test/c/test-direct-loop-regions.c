/* AI-authored frame/PC oracles for ARM64 scalar exits and overwrite loops. */
#define BENDER_JIT_LOOP_PROBE 1
#include <bender-auto-jit.h>
#include <assert.h>
#include <fenv.h>

#if defined(BENDER_AUTO_JIT_MAC)
enum { I, X, TEST, ESCAPE, Y, LITERAL, RECEIVER, LIMIT, STRIDE, SLOTS };
#define ABC(op, a, b, c) ((op) | ((uint32_t)(a) << 8) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 24))
#define AE(op, a, e) ((op) | ((uint32_t)(a) << 8) | ((uint32_t)(e) << 16))
#define JMP(delta) (JOP_JUMP | ((uint32_t)(delta) << 8))

static const uint32_t scalar[] = {
    ABC(JOP_LESS_THAN_IMMEDIATE, TEST, I, 5), AE(JOP_JUMP_IF_NOT, TEST, 9),
    ABC(JOP_MULTIPLY, Y, X, X), ABC(JOP_GREATER_THAN_IMMEDIATE, ESCAPE, Y, 64),
    AE(JOP_JUMP_IF_NOT, ESCAPE, 2), JMP(5), AE(JOP_MOVE_NEAR, X, Y),
    AE(JOP_LOAD_INTEGER, LITERAL, 65408), ABC(JOP_ADD_IMMEDIATE, I, I, 1), JMP(-9)
};

static const uint32_t fill[] = {
    ABC(JOP_LESS_THAN, TEST, I, LIMIT), AE(JOP_JUMP_IF_NOT, TEST, 5),
    AE(JOP_LOAD_INTEGER, LITERAL, 65535), ABC(JOP_PUT, RECEIVER, I, LITERAL),
    ABC(JOP_ADD, I, I, STRIDE), JMP(-5)
};

static void reset(Bender *frame, double i, double x) {
    for (unsigned s = 0; s < SLOTS; ++s) frame[s] = bender_wrap_nil();
    frame[I] = bender_wrap_number(i);
    frame[X] = bender_wrap_number(x);
}

static void check_cold_refusal(const uint32_t *w, unsigned n) {
    Bender frame[SLOTS], before[SLOTS];
    reset(frame, 0, 2);
    memcpy(before, frame, sizeof frame);
    for (unsigned i = 0; i < 2; ++i) assert(!aj_loop(w, n, SLOTS, frame));
    assert(!memcmp(frame, before, sizeof frame));
    assert(!AJ_READ(aj_published));
    for (unsigned i = 0; i < AJ_COUNTED_SITES; ++i)
        assert(!aj_counted_warm[i].distance);
}

static void check_admission(void) {
    /* A full-copy loop, as in Fannkuch, passes the VM's five-word fill
     * screen. The CALL_1 rules it out before populating the warm table. */
    const uint32_t copy[] = {
        fill[0], fill[1], ABC(JOP_CALL_1, LITERAL, X, I), fill[3],
        ABC(JOP_ADD_IMMEDIATE, I, I, 1), fill[5]
    };
    check_cold_refusal(copy, 5);

    const uint32_t wrong_step[] = {
        fill[0], fill[1], fill[2], ABC(JOP_ADD, Y, Y, LITERAL),
        ABC(JOP_ADD_IMMEDIATE, I, I, 2), fill[5]
    };
    check_cold_refusal(wrong_step, 5);

    uint32_t changed[sizeof scalar / sizeof *scalar];
    memcpy(changed, scalar, sizeof changed);
    changed[1] = AE(JOP_JUMP_IF_NOT, ESCAPE, 9);
    check_cold_refusal(changed, 9);
    changed[1] = scalar[1];
    changed[9] ^= 0x80u;
    check_cold_refusal(changed, 9);

    const uint32_t wrong_capture[] = {
        ABC(JOP_LOAD_UPVALUE, LIMIT, 0, 0),
        ABC(JOP_LESS_THAN, TEST, I, X), /* comparison does not read LIMIT */
        AE(JOP_JUMP_IF_NOT, TEST, 3), ABC(JOP_ADD_IMMEDIATE, I, I, 1), JMP(-4)
    };
    aj_capture_bound_enabled = 1;
    check_cold_refusal(wrong_capture, 4);
    aj_capture_bound_enabled = 0;
    /* Preserve even the colliding worker-local indexed warmup record.
     * The indexed planner clears that slot before checking a new shape. */
    uint32_t indexed[] = {
        fill[0], scalar[1], AE(JOP_PUSH_2, I, X), 0, JOP_CALL, JOP_CALL_1,
        0, 0, ABC(JOP_ADD_IMMEDIATE, I, I, 2), JMP(-9)
    };
    aj_indexed_enabled = 1;
    for (unsigned i = 0; i < AJ_INDEXED_SITES; ++i) aj_indexed_warm[i].hot = 11;
    check_cold_refusal(indexed, AJ_INDEXED_DISTANCE);
    for (unsigned i = 0; i < AJ_INDEXED_SITES; ++i) {
        assert(aj_indexed_warm[i].hot == 11);
        aj_indexed_warm[i].hot = 0;
    }
    aj_indexed_enabled = 0;
    puts("loop admission: impossible shapes leave frames and warm-plan slots untouched");
}

static void check_inverted_scalar_head(void) {
    /* A forward skip and a non-induction final ADD_IMMEDIATE also pass
     * the VM's coarse immediate-scalar opcode screen. */
    static const uint32_t inverted[] = {
        ABC(JOP_GREATER_THAN_IMMEDIATE, TEST, I, 0), AE(JOP_JUMP_IF_NOT, TEST, 2),
        JMP(4), ABC(JOP_ADD_IMMEDIATE, I, I, 1), ABC(JOP_ADD_IMMEDIATE, Y, I, 0), JMP(-5)
    };
    Bender frame[SLOTS];
    for (unsigned i = 1; i <= AJ_HOT; ++i) {
        reset(frame, 0, 2);
        assert(aj_loop(inverted, 5, SLOTS, frame) == (i == AJ_HOT ? 1 : 0));
    }
    assert(frame[I].number == 1 && frame[Y].number == 1);
    assert(frame[TEST].u64 == bender_wrap_true().u64);
}

static void check_scalar(const AJCountedPlan *p, double i, double x, unsigned done,
                          unsigned exit, int32_t enabled, int32_t remaining, BenderAtomicInt suspend) {
    Bender frame[SLOTS], oracle[SLOTS];
    reset(frame, i, x);
    memcpy(oracle, frame, sizeof frame);
    int32_t before = remaining;
    BenderNativePollView view = {&suspend, &enabled, &remaining};
    unsigned ret = p->run(frame, AJ_COUNTED_BATCH, &view, NULL, 0);
    assert((ret & 255) == exit && (ret >> 8) == done);
    unsigned internal = done - (exit == 9);
    assert(remaining == before - (enabled ? (int32_t)internal : 0));
    for (unsigned k = 0; k < done; ++k) {
        x *= x;
        oracle[ESCAPE] = bender_wrap_false();
        oracle[Y] = oracle[X] = bender_wrap_number(x);
        oracle[I] = bender_wrap_number(++i);
        oracle[LITERAL] = bender_wrap_number(-128);
    }
    oracle[TEST] = bender_wrap_boolean(exit != 1);
    if (exit == 4) {
        oracle[Y] = bender_wrap_number(x * x);
        oracle[ESCAPE] = bender_wrap_true();
    }
    assert(!memcmp(frame, oracle, sizeof frame));
}

static void check_fill(const AJCountedPlan *p, int array, int32_t remaining,
                        BenderAtomicInt suspend, unsigned done) {
    enum { SIZE = 32 };
    Bender frame[SLOTS], expected[SLOTS], values[SIZE];
    uint8_t bytes[SIZE];
    reset(frame, -0.0, 0.0);
    frame[STRIDE] = bender_wrap_number(3);
    memcpy(expected, frame, sizeof frame);
    for (unsigned s = 0; s < SIZE; ++s) values[s] = bender_wrap_nil();
    memset(bytes, 41, sizeof bytes);
    int32_t enabled = 1, before = remaining;
    BenderNativePollView view = {&suspend, &enabled, &remaining};
    const unsigned demand = 9;
    assert(p->run(frame, demand, &view, array ? (void *)values : bytes, array) == demand - done);
    assert(remaining == before - (int32_t)(done - 1));
    expected[I] = bender_wrap_number(3 * done);
    expected[LITERAL] = bender_wrap_number(-1);
    assert(!memcmp(frame, expected, sizeof frame));
    for (unsigned s = 0; s < SIZE; ++s) {
        int wrote = s % 3 == 0 && s / 3 < done;
        if (array) assert(values[s].u64 == (wrote ? bender_wrap_number(-1) : bender_wrap_nil()).u64);
        else assert(bytes[s] == (wrote ? 255 : 41));
    }
}

/* All 21 accumulators cross the latch. Two additional stack-resident
 * inputs feed a subtraction; a side exit must preserve the previous tail. */
static void spilled_loop(int descending) {
    enum { N = 28, HEAD = 60, SIDE, DIFF, TAIL, WIDTH };
    uint32_t w[N + 1], code[AJ_COUNTED_CODE];
    w[0] = ABC(JOP_LESS_THAN_IMMEDIATE, HEAD, 0, 4);
    w[1] = AE(JOP_JUMP_IF_NOT, HEAD, N);
    for (unsigned s = 0; s <= 20; ++s)
        w[s + 2] = ABC(JOP_ADD_IMMEDIATE, s, s, 1);
    w[23] = ABC(JOP_SUBTRACT, DIFF, 58, 59);
    w[24] = ABC(JOP_GREATER_THAN_IMMEDIATE, SIDE, 20, 2);
    w[25] = AE(JOP_JUMP_IF_NOT, SIDE, 2);
    w[26] = JMP(3);
    w[27] = AE(JOP_MOVE_NEAR, TAIL, 20);
    w[N] = JMP(-N);
    if (descending) {
        w[0] = ABC(JOP_GREATER_THAN_IMMEDIATE, HEAD, 0, 254);
        w[2] = ABC(JOP_SUBTRACT_IMMEDIATE, 0, 0, 1);
        w[18] = ABC(JOP_SUBTRACT_IMMEDIATE, 16, 16, 128);
        w[19] = ABC(JOP_MULTIPLY_IMMEDIATE, 17, 17, 255);
        w[21] = ABC(JOP_MULTIPLY_IMMEDIATE, 19, 19, 128);
    }
    AJCountedPlan plan = {.distance = N, .slots = WIDTH};
    int words = aj_scalar_encode(&plan, w, code);
    assert(words > 0 && words <= AJ_COUNTED_CODE);
    assert(plan.inputs == (((UINT64_C(1) << 21) - 1) | (UINT64_C(3) << 58)));
    plan.run = (AJCountedBody)aj_seal(code, (size_t)words * sizeof(*code));
    assert(plan.run);
    for (unsigned k = 0; k < 1024; ++k) {
        Bender frame[WIDTH], ref[WIDTH];
        for (unsigned s = 0; s < WIDTH; ++s)
            frame[s] = s <= 20 ? bender_wrap_number((int)s - 19) : bender_wrap_nil();
        frame[0] = bender_wrap_number((int)(k % 7) - 2);
        frame[20] = bender_wrap_number((int)((k / 7) % 9) - 4);
        frame[58] = bender_wrap_number(k);
        frame[59] = bender_wrap_number(512);
        if (k % 11 == 0) frame[18] = bender_wrap_number(0x1p32);
        assert(aj_scalar_guard(&plan, frame));
        memcpy(ref, frame, sizeof frame);
        int32_t enabled = 1, remaining = 1 + k % 6, credit = remaining;
        BenderAtomicInt suspend = k % 13 == 0;
        BenderNativePollView view = {&suspend, &enabled, &remaining};
        unsigned done = 0, pc = N, batch = 1 + (k / 9) % 8;
        while (done < batch) {
            int enter = descending ? ref[0].number > -2 : ref[0].number < 4;
            ref[HEAD] = bender_wrap_boolean(enter);
            if (!enter) { pc = 1; break; }
            for (unsigned s = 0; s <= 20; ++s) {
                if (descending && s == 0) ref[s].number -= 1;
                else if (descending && s == 16) ref[s].number -= -128;
                else if (descending && s == 17) ref[s].number *= -1;
                else if (descending && s == 19) ref[s].number *= -128;
                else ref[s].number += 1;
            }
            ref[DIFF].number = ref[58].number - ref[59].number;
            int escape = ref[20].number > 2;
            ref[SIDE] = bender_wrap_boolean(escape);
            if (escape) { pc = 25; break; }
            ref[TAIL] = ref[20];
            ++done;
            if (done == batch || ref[18].number > 0x1p32 || suspend || credit <= 1) break;
            --credit;
        }
        unsigned result = plan.run(frame, batch, &view, NULL, 0);
        assert(result == ((done << 8) | pc));
        assert(remaining == credit);
        assert(!memcmp(frame, ref, sizeof frame));
    }
    munmap((void *)plan.run, (size_t)sysconf(_SC_PAGESIZE));
    puts("1024 spilled scalar-loop exits: exact frame, PC, poll and carried bounds");
}

int main(void) {
    check_admission();
    spilled_loop(0);
    spilled_loop(1);
    uint32_t code[AJ_COUNTED_CODE];
    AJCountedPlan p = {.distance = 9, .slots = SLOTS};
    int words = aj_scalar_encode(&p, scalar, code);
    assert(words);
    p.run = (AJCountedBody)aj_seal(code, (size_t)words * sizeof(*code));
    assert(p.run);
    check_scalar(&p, 5, 1, 0, 1, 0, 0, 0); /* first head exit: no previous stores */
    check_scalar(&p, 0, 1, 5, 1, 1, 10, 0);
    check_scalar(&p, 0, 16, 0, 4, 1, 10, 0); /* first body exit */
    check_scalar(&p, 0, 2, 2, 4, 1, 10, 0);
    check_scalar(&p, 0, -0.0, 3, 9, 1, 3, 0);
    check_scalar(&p, 0, 1, 1, 9, 1, 3, 1);
    munmap((void *)p.run, (size_t)sysconf(_SC_PAGESIZE));

    uint32_t changed[sizeof scalar / sizeof *scalar];
    memcpy(changed, scalar, sizeof changed);
    changed[3] = ABC(JOP_GREATER_THAN_IMMEDIATE, ESCAPE, I, 64);
    words = aj_scalar_encode(&p, changed, code);
    assert(words);
    p.run = (AJCountedBody)aj_seal(code, (size_t)words * sizeof(*code));
    assert(p.run);
    check_scalar(&p, 0, 0x1p16, 2, 9, 1, 10, 0); /* carried value exceeds proof */
    munmap((void *)p.run, (size_t)sysconf(_SC_PAGESIZE));
    for (unsigned pc = 0; pc < sizeof scalar / sizeof *scalar; ++pc) {
        changed[pc] ^= 0x80u;
        assert(!aj_scalar_encode(&p, changed, code));
        changed[pc] ^= 0x80u;
    }

    /* Identical endpoints and frame layout, changed interior. Both versions
     * get 256 qualifying entries and keep their own immutable plans. */
    assert(AJ_READ(aj_published) == 0);
    for (unsigned pass = 0; pass < 3; ++pass) {
        Bender frame[SLOTS];
        const uint32_t *w = pass == 1 ? changed : scalar;
        unsigned entries = pass < 2 ? AJ_HOT : 1;
        for (unsigned i = 1; i <= entries; ++i) {
            reset(frame, 0, 2);
            int pc = aj_loop(w, 9, SLOTS, frame);
            assert(pc == (i < entries ? 0 : pass == 1 ? 1 : 4));
        }
        assert(frame[I].number == (pass == 1 ? 5 : 2));
        assert(AJ_READ(aj_published) == (pass ? 2u : 1u));
    }
    check_inverted_scalar_head();

    p.distance = 5;
    words = aj_fill_encode(&p, fill, code);
    assert(words);
    p.run = (AJCountedBody)aj_seal(code, (size_t)words * sizeof(*code));
    assert(p.run);
    for (int array = 0; array < 2; ++array) {
        check_fill(&p, array, 10, 0, 9);
        check_fill(&p, array, 3, 0, 3);
        check_fill(&p, array, 10, 1, 1);
    }
    munmap((void *)p.run, (size_t)sysconf(_SC_PAGESIZE));
    memcpy(changed, fill, sizeof fill);
    changed[4] = ABC(JOP_ADD, I, I, LITERAL); /* loop-carried stride is overwritten */
    assert(!aj_fill_encode(&p, changed, code));
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(aj_fill_index(bender_wrap_number(-0.0)) == 0);
    assert(aj_fill_index(bender_wrap_number(INT32_MAX)) == INT32_MAX);
    assert(aj_fill_index(bender_wrap_number(0x1p31)) == -1);
    assert(aj_fill_index(bender_wrap_number(3.5)) == -1);
    assert(aj_fill_index(bender_wrap_nil()) == -1);
    assert(!fetestexcept(FE_ALL_EXCEPT));

    /* These refusals precede the store and do no FP work. The VM still owns
     * buffer growth and non-buffer/non-array PUT behavior. */
    uint8_t byte = 41;
    BenderBuffer buffer = {.count = 1, .capacity = 1, .data = &byte};
    Bender frame[SLOTS];
    reset(frame, 0, 0);
    frame[STRIDE] = bender_wrap_number(1);
    frame[LIMIT] = bender_wrap_number(2);
    frame[RECEIVER] = bender_wrap_buffer(&buffer);
    void *data = NULL;
    unsigned array = 0;
    assert(!aj_fill_trips(&p, frame, &data, &array) && !data);
    buffer.count = buffer.capacity = INT32_MAX;
    frame[I] = bender_wrap_number(INT32_MAX - 1);
    frame[LIMIT] = bender_wrap_number(INT32_MAX);
    assert(!aj_fill_trips(&p, frame, &data, &array) && !data);
    frame[I] = bender_wrap_number(0);
    buffer.count = buffer.capacity = 1;
    frame[LIMIT] = bender_wrap_number(1);
    buffer.gc.flags |= BENDER_BUFFER_FLAG_NO_REALLOC;
    assert(!aj_fill_trips(&p, frame, &data, &array) && !data);
    frame[RECEIVER] = bender_wrap_nil();
    assert(!aj_fill_trips(&p, frame, &data, &array) && !data);
    assert(byte == 41 && !fetestexcept(FE_ALL_EXCEPT));
    puts("scalar/fill: exact original exit PCs, full frames, overwrites, poll credits, and recompile");
    return 0;
}
#else
int main(void) { return 0; }
#endif
