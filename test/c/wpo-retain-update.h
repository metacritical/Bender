/* Stop on either side of the boxed update. Partial poll room must preserve
 * the store and let the VM reload a changed cell after suspension.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void update_cell(BenderTuple pair, double value, int budget, int at, int fast) {
    BenderFunction *caller = bender_unwrap_function(pair[0]);
    BenderFunction *leaf = bender_unwrap_function(pair[1]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(caller, &CALLER));
    assert(bender_native_register(leaf, &LEAF));
    const uint32_t layout[] = {
        1067, 1323, 198187, 100992803, 919326, 65586, 2093, 526645, 151258118,
        50465108, 17369095, 134414908, 50465108, 591906, 133150, 17040389,
        17106181, 4294963740u, 1027
    };
    assert(d->slotcount == 10 && d->bytecode_length == 19);
    assert(!memcmp(d->bytecode, layout, sizeof layout));
    /* A large budget exercises all three passes, including settlement
     * at writer reentry and at RET. A second cell can force boxed fallback
     * without changing the active counter. AI-authored by OpenAI GPT-6.3 Astra. */
    int complete = at == 18;
    BenderArray *dst = bender_array(3), *src = bender_array(3), *aux = bender_array(2);
    for (int i = 0; i < 3; ++i) {
        bender_array_push(dst, bender_wrap_nil());
        bender_array_push(src, bender_wrap_integer(9 + i));
    }
    bender_array_push(aux, bender_wrap_number(value));
    Bender spare = bender_wrap_number(budget & 1 ? -0.0 : -7.0);
    bender_array_push(aux, spare);
    Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src),
                     bender_wrap_array(aux), bender_wrap_integer(0)};
    BenderFiber *f = bender_fiber(caller, 256, 4, args);
    bender_gcroot(bender_wrap_fiber(f));
    for (int i = 0; i < 3; ++i) bender_gcroot(args[i]);
    Bender *s = f->data + f->frame;
    s[4] = bender_wrap_integer(0);
    s[5] = bender_wrap_integer(complete ? 0 : 2);
    s[6] = bender_wrap_integer(3);
    s[7] = bender_wrap_true();
    Bender expected[10];
    memcpy(expected, s, sizeof expected);
    uint32_t *pc = bender_fiber_frame(f)->pc = d->bytecode + 5;
    attach(f);
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum_remaining = budget;
    uint64_t before = nx_retained_updates;
    uint64_t windows = nx_retained_windows;
    assert(!fesetenv(FE_DFL_ENV) && !feraiseexcept(FE_DIVBYZERO));
    assert(CALLER.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    assert(nx_retained_updates == before + fast && pc == d->bytecode + at);
    assert(aux->data[1].u64 == spare.u64);
    if (complete) {
        int reserved = (budget > 73) + (budget > 85) + (budget > 97);
        assert(nx_retained_windows == windows + reserved);
        assert(bender_vm.quantum_remaining == budget - 36);
        expected[4] = bender_wrap_integer(33);
        expected[5] = bender_wrap_integer(3);
        expected[7] = bender_wrap_false();
        expected[8] = bender_wrap_true();
        expected[9] = bender_wrap_integer(2);
        assert(!memcmp(s, expected, sizeof expected));
        assert(aux->data[0].u64 == bender_wrap_integer(2).u64);
        assert(dst->data[0].u64 == bender_wrap_integer(10).u64);
        assert(f->stacktop == f->stackstart && bender_fiber_frame(f)->pc == d->bytecode + 5);
        f->native_stack = f->native_stack_base = NULL;
        f->native_stack_size = 0;
        bender_vm.fiber = NULL;
        bender_vm.quantum = bender_vm.quantum_remaining = 0;
        for (int i = 0; i < 3; ++i) bender_gcunroot(args[i]);
        bender_gcunroot(bender_wrap_fiber(f));
        return;
    }
    assert(nx_retained_windows == windows);
    int reads = at == 9 ? 0 : at == 17 ? 2 : 1;
    assert(bender_vm.quantum_remaining == budget - 9 - reads);
    assert(f->stacktop == f->stackstart && bender_fiber_frame(f)->pc == d->bytecode + 5);
    expected[4] = bender_wrap_integer(10 + (reads == 2 && value > 1));
    expected[5] = bender_wrap_integer(2 + (reads == 2));
    expected[8] = !reads ? pair[1] : reads == 2 ? bender_wrap_boolean(value > 1)
                  : bender_wrap_number(value - 1);
    expected[9] = bender_wrap_number(!reads ? 10 : reads == 2 ? value - 1 : value);
    assert(!memcmp(s, expected, sizeof expected));
    assert(aux->data[0].u64 == bender_wrap_number(at >= 12 ? value - 1 : value).u64);
    f->native_stack = f->native_stack_base = NULL;
    f->native_stack_size = 0;
    bender_vm.fiber = NULL;
    bender_fiber_frame(f)->pc = pc;
    d->native_code = leaf->def->native_code = NULL;
    Bender out;
    if (at != 11) {
        bender_vm.quantum_inherit = 1;
        assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
        assert(bender_fiber_frame(f)->pc == pc && !memcmp(f->data + f->frame, expected, sizeof expected));
        bender_putindex(args[2], 0, bender_wrap_integer(-71));
        bender_collect();
    }
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(aux->data[0].u64 == bender_wrap_number(at == 11 ? value - 1 : at == 9 ? -72 : -71).u64);
    assert(out.u64 == bender_wrap_integer(10 + (at == 17 && value > 1)).u64);
    d->native_code = &CALLER;
    leaf->def->native_code = &LEAF;
    for (int i = 0; i < 3; ++i) bender_gcunroot(args[i]);
    bender_gcunroot(bender_wrap_fiber(f));
}
