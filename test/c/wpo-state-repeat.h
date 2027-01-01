/* Exercise the actual generated helper, then resume the caller in the VM.
 * No fallback can mask a premature store, an omitted poll or a bad slot.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static unsigned replacement_calls;
static Bender replacement_append(int32_t argc, Bender *argv) {
    assert(argc == 2);
    ++replacement_calls;
    return argv[0];
}

static void repeat_case(BenderTuple all, int n, int width, int space, int budget,
                        int skips, int late, int count, int pc, int cost) {
    BenderFunction *producer = bender_unwrap_function(all[0]);
    BenderFunction *consumer = bender_unwrap_function(all[1]);
    BenderFunction *caller = bender_unwrap_function(all[2]);
    BenderBuffer *output = bender_unwrap_buffer(all[3]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(producer, &STATE_CODE));
    assert(bender_native_register(consumer, &CHAIN_CODE));
    assert(bender_native_register(caller, &REPEAT_CODE));
    assert(d->slotcount == 12 && d->bytecode_length == 43);
    assert(!caller->envs[0]->offset && caller->envs[0]->length > 16);
    Bender *cells = caller->envs[0]->as.values;
    assert(cells[12].u64 == all[1].u64 && cells[5].u64 == all[0].u64);
    cells[0] = bender_wrap_integer(width);
    cells[4] = bender_wrap_integer(42);
    cells[14] = bender_wrap_integer(0);
    output->count = 0;
    BenderArray *thresholds = bender_array(skips + 2);
    for (int i = 0; i < skips; ++i) bender_array_push(thresholds, bender_wrap_integer(0));
    if (late) bender_array_push(thresholds, bender_wrap_number(0.5));
    bender_array_push(thresholds, bender_wrap_integer(1));
    uint8_t chars[132];
    memset(chars, 'a', sizeof chars);
    Bender args[] = {bender_wrap_array(thresholds), bender_wrap_string(bender_string(chars, late ? 1 : 132)),
                     bender_wrap_integer(n)};
    BenderFiber *f = bender_fiber(caller, 256, 3, args);
    bender_gcroot(bender_wrap_fiber(f));
    BenderBuffer *buf = bender_buffer(128);
    int capacity = buf->capacity;
    memset(buf->data, 0xab, 128);
    buf->capacity = space;
    Bender *s = f->data + f->frame;
    s[3] = bender_wrap_buffer(buf);
    s[4] = s[5] = bender_wrap_integer(0);
    s[6] = bender_wrap_true();
    s[7] = all[1];
    Bender before[12];
    memcpy(before, s, sizeof before);
    memcpy(f->data + f->stackstart, args, 2 * sizeof(Bender));
    f->stacktop += 2;
    bender_fiber_frame(f)->pc = d->bytecode + 10;
    attach_stack(f);
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum_remaining = budget;
    uint64_t edges = bender_vm.native_continuations;
    assert(!fesetenv(FE_DFL_ENV) && !feraiseexcept(FE_DIVBYZERO));
#if TEST_CARRY
    if (count == 3 && pc == 31) {
        /* Try each first matching index and exhaustion on both sides of the
         * mask cutoff. Equal thresholds must be skipped, and a later lower
         * value must not change the earliest hit. Include an exact-budget
         * refusal before each commit. AI-authored by OpenAI GPT-6.3 Astra. */
        BenderArray *a = bender_array(17);
        Bender inputs[] = {bender_wrap_array(a), bender_cstringv("abcdefghijklmnopq")};
        unsigned next_seed = (42u * 3877u + 29573u) % 139968u;
        double draw = (double)next_seed / 139968.0;
        for (int len = 1; len <= 17; ++len) {
            a->count = len;
            for (int j = 0; j <= len; ++j) {
                for (int k = 0; k < len; ++k)
                    a->data[k] = bender_wrap_number(k == j || k > j + 1 ? 1.0 : k == j + 1 ? -1.0 : draw);
                int charge = 3 * j + (j == len ? 5 : 7);
                memcpy(s, inputs, sizeof inputs);
                s[2] = bender_wrap_integer(1);
                memcpy(f->data + f->stackstart, inputs, sizeof inputs);
                Bender saved_slots[12];
                memcpy(saved_slots, s, sizeof saved_slots);
                assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
                bender_vm.quantum_remaining = charge;
                assert(STATE_REPEAT(f, d, s, all[1]) == -1);
                assert(!memcmp(s, saved_slots, sizeof saved_slots) && !buf->count && buf->data[0] == 0xab);
                assert(bender_vm.quantum_remaining == charge && bender_vm.native_continuations == edges);
                assert(cells[4].u64 == bender_wrap_integer(42).u64 && fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
                bender_vm.quantum_remaining = charge + 1;
                assert(STATE_REPEAT(f, d, s, all[1]) == 31);
                assert(bender_vm.quantum_remaining == 1 && bender_vm.native_continuations == edges + 2);
                assert(buf->count == 1 && buf->data[0] == 'a' + (j == len ? j - 1 : j));
                assert(cells[4].u64 == bender_wrap_integer(next_seed).u64);
                edges += 2;
                buf->count = 0;
                buf->data[0] = 0xab;
                cells[4] = bender_wrap_integer(42);
                bender_fiber_frame(f)->pc = d->bytecode + 10;
                memcpy(s, before, sizeof before);
            }
        }
        memcpy(f->data + f->stackstart, args, 2 * sizeof(Bender));
        bender_vm.quantum_remaining = budget;
        assert(!fesetenv(FE_DFL_ENV) && !feraiseexcept(FE_DIVBYZERO));
        puts("PASS first match: 170 positions and misses, exact poll refusals and commits");
#if TEST_COUNTERS
        /* Check all four live inputs before the first floating operation.
         * AI-authored by OpenAI GPT-6.3 Astra. */
        Bender *sources[] = {s + 4, s + 5, s + 2, cells};
        for (int k = 0; k < 4; k++) {
            Bender old = *sources[k];
            for (int j = 0; j < 5; j++) {
                Bender bad = bender_wrap_number(j == 0 ? -0.0 : j == 1 ? 0.5 : j == 2 ? -1.0 :
                                                k < 2 ? 4294967233.0 : 4294967296.0);
                if (j == 4) bad.u64 = UINT64_C(0x7ff0000000000001);
                *sources[k] = bad;
                assert(STATE_REPEAT(f, d, s, all[1]) == -1);
                assert(sources[k]->u64 == bad.u64 && fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
                *sources[k] = old;
                assert(!memcmp(s, before, sizeof before) && buf->count == 0 && buf->data[0] == 0xab);
                assert(bender_vm.quantum_remaining == budget && bender_vm.native_continuations == edges);
                assert(cells[4].u64 == bender_wrap_integer(42).u64 && bender_fiber_frame(f)->pc == d->bytecode + 10);
            }
        }
        puts("PASS carried counters: 20 bit-exact guard refusals");
        /* The second element is never reached. A batch still refuses it,
         * while the single-call path checks just the first element. */
        bender_array_push(thresholds, bender_wrap_nil());
        assert(STATE_REPEAT(f, d, s, all[1]) == -1);
        assert(!buf->count && !memcmp(s, before, sizeof before));
        assert(bender_vm.quantum_remaining == budget && bender_vm.native_continuations == edges);
        assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO && cells[4].u64 == bender_wrap_integer(42).u64);
        --thresholds->count;
#endif
        /* The fallback also accepts some out-of-range integers. Call the
         * batch directly to distinguish refusal from successful replay. */
        Bender saved[5];
        memcpy(saved, cells, sizeof saved);
        for (int i = 0; i < 5; ++i) {
            if (i == 0) cells[4] = bender_wrap_number(-0.0);
            if (i == 1) cells[4] = bender_wrap_number(0.5);
            if (i == 2) cells[4].u64 = UINT64_C(0x7ff0000000000001);
            if (i == 3) cells[1] = bender_wrap_integer(0);
#if TEST_CARRY == 1
            if (i == 4) cells[4] = bender_wrap_integer(139968);
#else
            /* First product fits; the next must fail after a division. */
            if (i == 4) {
                cells[2] = bender_wrap_integer(1000000);
                assert((42029573u % 139968u) > UINT32_MAX / 1000000u);
            }
#endif
            Bender live[5];
            memcpy(live, cells, sizeof live);
            assert(STATE_REPEAT(f, d, s, all[1]) == -1);
            assert(!memcmp(live, cells, sizeof live) && !memcmp(s, before, sizeof before));
            assert(buf->count == 0 && buf->data[0] == 0xab && f->stacktop == f->stackstart + 2);
            assert(bender_vm.quantum_remaining == budget && bender_vm.native_continuations == edges);
            assert(bender_fiber_frame(f)->pc == d->bytecode + 10);
            assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
            memcpy(cells, saved, sizeof saved);
        }
        /* Every residue, including +0 and the inclusive upper bound, must
         * reach the commit with the same three-step result as binary64. */
        for (int i = 0; i < 139968; ++i) {
            double x = (double)i;
            cells[4] = bender_wrap_number(x);
            assert(STATE_REPEAT(f, d, s, all[1]) == 31);
            for (int j = 0; j < 3; ++j) x = fmod(x * 3877 + 29573, 139968);
            assert(cells[4].u64 == bender_wrap_number(x).u64 && buf->count == 3);
            assert(bender_vm.quantum_remaining == 1 && bender_vm.native_continuations == edges + 6);
            edges += 6;
            bender_vm.quantum_remaining = budget;
            bender_fiber_frame(f)->pc = d->bytecode + 10;
            memcpy(s, before, sizeof before);
            buf->count = 0;
            memset(buf->data, 0xab, 3);
        }
        memcpy(cells, saved, sizeof saved);
        assert(!fesetenv(FE_DFL_ENV) && !feraiseexcept(FE_DIVBYZERO));
        puts("PASS carried state: 139968 three-step batches and five transactional refusals");
    }
#endif
    if (count) {
        Bender append = d->constants[1];
        for (int i = 0; i < 2; i++) {
            if (i) d->constants[1] = bender_wrap_cfunction(replacement_append);
            else bender_vm.auto_suspend = 1;
            assert(STATE_REPEAT(f, d, s, all[1]) == -1);
            assert(!replacement_calls && !buf->count && buf->data[0] == 0xab);
            assert(!memcmp(s, before, sizeof before));
            assert(cells[4].u64 == bender_wrap_integer(42).u64);
            assert(bender_fiber_frame(f)->pc == d->bytecode + 10);
            assert(bender_vm.quantum_remaining == budget && bender_vm.native_continuations == edges);
            assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
            bender_vm.auto_suspend = 0;
            d->constants[1] = append;
        }
    }
    int next = STATE_REPEAT(f, d, s, all[1]);
    assert(next == pc && bender_vm.quantum_remaining == budget - cost);
    assert(bender_fiber_frame(f)->pc == d->bytecode + (count ? 13 : 10));
    assert(bender_vm.native_continuations == edges + 2 * count);
    assert(f->stacktop == f->stackstart + 2);
    assert(!memcmp(args, f->data + f->stackstart, 2 * sizeof(Bender)));
    assert(buf->count == count);
    for (int i = 0; i < 128; ++i) assert(buf->data[i] == (i < count ? 'a' : 0xab));
    if (!count) assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    unsigned seed = 42;
    for (int i = 0; i < count; ++i) seed = (seed * 3877u + 29573u) % 139968u;
    assert(cells[4].u64 == bender_wrap_integer(seed).u64);
    if (count) {
        before[4] = bender_wrap_integer(count - (pc == 14));
        before[5] = bender_wrap_integer(count - (pc != 31));
        before[6] = bender_wrap_boolean(pc != 31);
        before[7] = pc == 14 ? before[3] : cells[0];
        before[8] = pc == 14 ? bender_wrap_integer('a') : bender_wrap_boolean(pc == 18);
        before[9] = d->constants[1];
        f->stacktop = f->stackstart;
        bender_fiber_frame(f)->pc = d->bytecode + pc;
    }
    assert(!memcmp(s, before, sizeof before));
    buf->capacity = capacity;
    f->native_stack = f->native_stack_base = NULL;
    f->native_stack_size = 0;
    bender_vm.fiber = NULL;
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    d->native_code = producer->def->native_code = consumer->def->native_code = NULL;
    Bender result;
    BenderSignal signal = bender_continue(f, bender_wrap_nil(), &result);
    assert(signal == (late ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
    for (int i = count; i < n; ++i) seed = (seed * 3877u + 29573u) % 139968u;
    assert(cells[4].u64 == bender_wrap_integer(seed).u64);
    if (late) {
        assert(buf->count == 1 && buf->data[0] == 'a');
        assert(bender_fiber_frame(f)->func == consumer);
        assert(bender_fiber_frame(f)->pc == consumer->def->bytecode + 19);
    } else {
        assert(output->count == n + (n + width - 1) / width);
        for (int i = 0; i < output->count; ++i)
            assert(output->data[i] == (i == output->count - 1 || i % (width + 1) == width ? '\n' : 'a'));
    }
    bender_gcunroot(bender_wrap_fiber(f));
}

static void repeat_tests(BenderTable *env) {
    Bender objects;
    static const char fixture[] =
#include "repeat.inc"
    ;
    assert(!bender_dostring(env, fixture, "repeat-fixture", &objects));
    bender_gcroot(objects);
    BenderTuple all = bender_unwrap_tuple(objects);
    /* Each first-element selection and append costs six polls. The path
     * to loop exit (PC 31) takes a backedge even after the last append. */
    for (int i = 0; i <= 21; ++i) repeat_case(all, 3, 60, 64, i, 0, 0, 0, -1, 0);
    repeat_case(all, 3, 60, 64, 22, 0, 0, 3, 31, 21);
    repeat_case(all, 4, 3, 64, 21, 0, 0, 3, 18, 20);
    repeat_case(all, 4, 3, 2, 14, 0, 0, 2, 14, 13);
    repeat_case(all, 65, 99, 128, 448, 0, 0, 64, 14, 447);
    repeat_case(all, 1, 60, 64, 392, 128, 0, 1, 31, 391);
    repeat_case(all, 1, 60, 64, 999, 129, 0, 0, -1, 0);
    repeat_case(all, 2, 60, 64, 999, 0, 1, 0, -1, 0);
    bender_gcunroot(objects);
    puts("PASS staged pairs: slots, poll limits, bounded exits and late-failure VM replay");
}
