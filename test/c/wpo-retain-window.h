/* Enter the last pass at PUSH2. The writer takes nine polls, the caller
 * takes three before shifting, then two per cell and one final backedge.
 * Check every interruption point, including a refused shift when only its
 * unpaid prefix would exceed the available quantum.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void check_windows(BenderTuple pair) {
    BenderFunction *caller = bender_unwrap_function(pair[0]);
    BenderFunction *leaf = bender_unwrap_function(pair[1]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(caller, &CALLER));
    assert(bender_native_register(leaf, &LEAF));
    const uint32_t layout[] = {
        1323, 1579, 132907, 117835811, 1837086, 65586, 2349, 592437, 168101126,
        50465364, 17434887, 151192124, 50465364, 657698, 133406, 17106181, 68179,
        168101126, 2859, 67832355, 395806, 17500421, 151063636, 202047804,
        17500933, 4294965788u, 264740, 199198, 67883, 151257404, 17171973,
        4294960156u, 1283
    };
    assert(d->slotcount == 13 && d->bytecode_length == 33);
    assert(!memcmp(d->bytecode, layout, sizeof layout));
    const int limits[] = {30, 31, 32, 33, 64, 127};
    for (size_t k = 0; k < sizeof limits / sizeof *limits; ++k) {
        int n = limits[k];
        for (int paid = 0; paid <= 2 * n + 1; ++paid) {
            int budget = 13 + paid;
            int at = paid > 2 * n ? 32 : paid == 2 * n ? 31 : paid & 1 ? 25 : 22;
            int stores = paid > 2 * n ? n : (paid + 1) / 2;
            BenderArray *dst = bender_array(3), *src = bender_array(128), *aux = bender_array(1);
            for (int i = 0; i < 3; ++i) bender_array_push(dst, bender_wrap_nil());
            for (int i = 0; i <= n; ++i) bender_array_push(src, bender_wrap_integer(9 + i));
            bender_array_push(aux, bender_wrap_integer(3));
            Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src), bender_wrap_array(aux),
                             bender_wrap_integer(0), bender_wrap_integer(n)};
            BenderFiber *f = bender_fiber(caller, 256, 5, args);
            bender_gcroot(bender_wrap_fiber(f));
            for (int i = 0; i < 3; ++i) bender_gcroot(args[i]);
            Bender *s = f->data + f->frame;
            s[5] = bender_wrap_integer(0);
            s[6] = bender_wrap_integer(1);
            s[7] = bender_wrap_integer(2);
            s[8] = bender_wrap_true();
            for (int i = 9; i < 13; ++i) s[i] = bender_wrap_integer(-77);
            Bender expected[13];
            memcpy(expected, s, sizeof expected);
            expected[5] = bender_wrap_integer(20);
            expected[6] = bender_wrap_integer(at >= 31 ? 2 : 1);
            expected[8] = bender_wrap_boolean(at != 32);
            expected[9] = bender_wrap_integer(stores + (at == 22));
            expected[10] = bender_wrap_boolean(at < 31);
            expected[11] = bender_wrap_integer(stores);
            if (stores) expected[12] = bender_wrap_integer(9 + stores);
            uint32_t *pc = bender_fiber_frame(f)->pc = d->bytecode + 5;
            attach(f);
            bender_vm.quantum = 1;
            bender_vm.quantum_dormant = 0;
            bender_vm.quantum_remaining = budget;
            uint64_t windows = nx_retained_windows, shifts = nx_retained_shifts;
            assert(CALLER.execute(f, d, &pc) == BENDER_NATIVE_VM);
#ifdef BENDER_RETAIN_NO_WINDOW
            assert(nx_retained_windows == windows);
#else
            assert(nx_retained_windows == windows + (budget > 73));
#endif
            assert(nx_retained_shifts == shifts + (paid >= 2 * n));
            assert(bender_vm.quantum_remaining == 1 && pc == d->bytecode + at);
            assert(f->stackstart == f->stacktop && !memcmp(s, expected, sizeof expected));
            assert(aux->data[0].u64 == bender_wrap_integer(2).u64);
            for (int i = 0; i <= n; ++i)
                assert(src->data[i].u64 == bender_wrap_integer(9 + i + (i < stores)).u64);
            f->native_stack = f->native_stack_base = NULL;
            f->native_stack_size = 0;
            bender_vm.fiber = NULL;
            bender_fiber_frame(f)->pc = pc;
            d->native_code = leaf->def->native_code = NULL;
            Bender result;
            if (at != 32) {
                bender_vm.quantum_inherit = 1;
                assert(bender_continue(f, bender_wrap_nil(), &result) == BENDER_SIGNAL_INTERRUPT);
                assert(bender_fiber_frame(f)->pc == pc && !memcmp(f->data + f->frame, expected, sizeof expected));
                bender_putindex(args[2], 0, bender_wrap_integer(-71));
                if (stores < n) bender_putindex(args[1], stores + 1, bender_wrap_integer(-42));
                bender_collect();
            }
            bender_vm.quantum = bender_vm.quantum_remaining = 0;
            assert(bender_continue(f, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
            assert(result.u64 == bender_wrap_integer(20).u64);
            assert(aux->data[0].u64 == bender_wrap_integer(at == 32 ? 2 : -71).u64);
            for (int i = 0; i < n; ++i)
                assert(src->data[i].u64 == bender_wrap_integer(i == stores ? -42 : 10 + i).u64);
            d->native_code = &CALLER;
            leaf->def->native_code = &LEAF;
            for (int i = 0; i < 3; ++i) bender_gcunroot(args[i]);
            bender_gcunroot(bender_wrap_fiber(f));
        }
    }
#if defined(REFUSE_VIEW) && defined(BENDER_NATIVE_POLL_CACHE_INLINE)
    assert(refused_views > 0);
#endif
    puts("PASS retained windows: all shift budgets, publication, VM replay, mutation and GC");
}
