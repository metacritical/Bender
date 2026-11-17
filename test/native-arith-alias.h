/* AI-authored guarded arithmetic descriptor/execution checks. Included by
 * native-executor.c after assembled(), attach() and pc_of(). */
static int alias_overloads;
static Bender alias_overload_once(int32_t argc, Bender *argv) {
    assert(argc == 2);
    alias_overloads++;
    double n = bender_getnumber(argv, 1);
    bender_collect();
    return bender_wrap_number(100 + n);
}
static BenderSignal alias_run(BenderFunction *fn, const BenderNativeCode *code,
                              int native, const Bender *args, Bender *out, int *pc) {
    BenderFiber *f = bender_fiber(fn, 64, 2, args);
    bender_gcroot(bender_wrap_fiber(f));
    if (native) attach(fn, code); else fn->def->native_code = NULL;
    BenderSignal sig = bender_continue(f, bender_wrap_nil(), out);
    *pc = sig == BENDER_SIGNAL_ERROR ? pc_of(f) : -1;
    bender_gcunroot(bender_wrap_fiber(f));
    return sig;
}
static void arithmetic_alias_fixture(void) {
    const BenderNativeCode *codes[] = {&nx_130_code, &nx_131_code, &nx_132_code, &nx_133_code};
    uint64_t *entries[] = {&nx_130_entries, &nx_131_entries, &nx_132_entries, &nx_133_entries};
    const uint32_t generic[] = {JOP_ADD, JOP_SUBTRACT, JOP_MULTIPLY, JOP_DIVIDE};
    const char *methods[] = {"+", "-", "*", "/"};
    const double expected[] = {9.5, 5.5, 15, 3.75};
    int s4 = bender_native_s4;
    bender_vm.quantum = 0;
    for (int op = 0; op < 4; op++) {
        BenderFunction *fn = assembled(codes[op]);
        assert(bender_native_matches(fn->def, codes[op]));
        uint32_t word = fn->def->bytecode[0];
        fn->def->bytecode[0] = (word & ~0xFFu) | generic[op];
        assert(!bender_native_matches(fn->def, codes[op])); /* no normalized linkage */
        fn->def->bytecode[0] = word | 0x80u;
        assert(!bender_native_matches(fn->def, codes[op])); /* breakpoints still refuse */
        fn->def->bytecode[0] = word;
        for (int gate = 0; gate < 2; gate++) {
            bender_native_s4 = gate ? (s4 | 4) : (s4 & ~4);
            Bender args[2] = {bender_wrap_number(7.5), bender_wrap_number(2)};
            Bender vm, nat;
            int pv, pn;
            assert(alias_run(fn, codes[op], 0, args, &vm, &pv) == BENDER_SIGNAL_OK);
            uint64_t e = *entries[op];
            assert(alias_run(fn, codes[op], 1, args, &nat, &pn) == BENDER_SIGNAL_OK);
            assert(*entries[op] > e && bender_unwrap_number(nat) == expected[op]);
            assert(bender_equals(vm, nat));
            /* Both operand guards must deopt before the operation's effects. */
            for (int bad = 0; bad < 2; bad++) {
                Bender good = args[bad];
                args[bad] = bender_cstringv("not numeric");
                bender_gcroot(args[bad]);
                assert(alias_run(fn, codes[op], 0, args, &vm, &pv) == BENDER_SIGNAL_ERROR);
                bender_gcroot(vm);
                assert(alias_run(fn, codes[op], 1, args, &nat, &pn) == BENDER_SIGNAL_ERROR);
                assert(pv == 0 && pn == pv && bender_equals(vm, nat));
                bender_gcunroot(vm);
                bender_gcunroot(args[bad]);
                args[bad] = good;
            }
            BenderTable *t = bender_table(1);
            args[0] = bender_wrap_table(t);
            bender_gcroot(args[0]);
            bender_table_put(t, bender_ckeywordv(methods[op]), bender_wrap_cfunction(alias_overload_once));
            for (int native = 0; native < 2; native++) {
                alias_overloads = 0;
                assert(alias_run(fn, codes[op], native, args, &nat, &pn) == BENDER_SIGNAL_OK);
                assert(alias_overloads == 1 && bender_unwrap_number(nat) == 102);
            }
            bender_gcunroot(args[0]);
        }
        bender_gcunroot(bender_wrap_function(fn));
    }
    bender_native_s4 = s4;
    puts("guarded arithmetic native descriptors: exact words, both guards, bit4, overload-once passed");
}
