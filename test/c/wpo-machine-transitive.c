/* AI-authored private-ABI differential, included by suite-wpo-machine-emission.ben. */
static Bender rooted_closure(BenderFuncDef *def) {
    assert(def->environments_length == 0);
    Bender closure = bender_wrap_function(bender_thunk(def));
    bender_gcroot(closure);
    return closure;
}

/* AI-authored differential for the independently matched straight-line
 * chain. The provider is offline: the VM runs its own closure constructors. */
static void check_chain(Bender root) {
    BenderFunction *entry = bender_unwrap_function(root);
    assert(entry->def->defs_length == 1);
    BenderFuncDef *middle = entry->def->defs[0];
    assert(middle->defs_length == 1);
    Bender args[4];
    args[2] = rooted_closure(middle);
    args[3] = rooted_closure(middle->defs[0]);
    Bender other = rooted_closure(middle->defs[0]);
    bender_collect();
    const BenderFunction *verified[] = {
        entry, bender_unwrap_function(args[2]), bender_unwrap_function(args[3])
    };
    Budget budget = {2, 0};
    BenderSsaMachineContext context = {verified, 3, room, &budget};
    const double cases[][2] = {{-0.0, -2.0}, {0.0, -0.0}, {1.25, -7.25},
                               {-1.0, 0x1p-1074}, {DBL_MAX, 1.0}};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        args[0] = bender_wrap_number(cases[i][0]);
        args[1] = bender_wrap_number(cases[i][1]);
        double expected = vm(root, 2, args), out = 0;
        int32_t polls = -1;
        budget.last_request = 0;
        assert(bender_ssa_machine_chain(&context, root, 4, args, &out, &polls));
        assert(bits(expected) == bits(out) && polls == 2 && budget.last_request == 2);
    }
    /* DBL_MAX + 1 sets inexact before either call. A second-poll refusal
     * and a different closure with the same definition must undo it. */
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    budget.limit = 1;
    budget.last_request = 0;
    miss(bender_ssa_machine_chain, &context, root, 4, args);
    assert(budget.last_request == 2);
    budget.limit = 2;
    budget.last_request = 0;
    Bender leaf = args[3];
    args[3] = other;
    miss(bender_ssa_machine_chain, &context, root, 4, args);
    assert(budget.last_request == 1);
    bender_gcunroot(other);
    bender_gcunroot(leaf);
    bender_gcunroot(args[2]);
}

static void check_transitive(Bender root) {
    BenderFunction *entry = bender_unwrap_function(root);
    assert(entry->def->defs_length == 2);
    BenderFuncDef *middle = entry->def->defs[0];
    assert(middle->defs_length == 3);
    /* This offline provider allocates real closures from their actual
       lexical definitions, outside the FP/poll transaction. The oracle
       separately executes all original constructors inside the VM. */
    Bender args[7];
    args[2] = rooted_closure(middle);
    args[3] = rooted_closure(entry->def->defs[1]);
    for (size_t i = 0; i < 3; i++) args[4 + i] = rooted_closure(middle->defs[i]);
    const BenderFunction *verified[] = {
        entry, bender_unwrap_function(args[2]), bender_unwrap_function(args[4]),
        bender_unwrap_function(args[5]), bender_unwrap_function(args[6]),
        bender_unwrap_function(args[3])
    };
    Budget budget = {4, 0};
    BenderSsaMachineContext context = {verified, 6, room, &budget};
    const double cases[] = {-0.0, 0x1p-537, 1.25, -109.75, DBL_MAX, INFINITY};
    for (int flag = 0; flag < 2; flag++) {
        args[0] = bender_wrap_boolean(flag);
        for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
            args[1] = bender_wrap_number(cases[i]);
            double want = vm(root, 2, args), out = -1;
            int32_t polls = -1;
            budget.last_request = 0;
            assert(bender_ssa_machine_transitive(&context, root, 7, args, &out, &polls));
            assert(bits(out) == bits(want) && polls == 4 && budget.last_request == 4);
        }
    }

    /* Reach the branch after square raises overflow. Supply a different
       closure from the very same definition; only identity distinguishes
       it. Its call must refuse before reserving the third poll. */
    Bender alternate = rooted_closure(middle->defs[1]);
    args[0] = bender_wrap_true();
    args[1] = bender_wrap_number(DBL_MAX);
    Bender half = args[5];
    args[5] = alternate;
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    budget.last_request = 0;
    miss(bender_ssa_machine_transitive, &context, root, 7, args);
    assert(budget.last_request == 2);

    args[5] = half;
    budget.last_request = 0;
    budget.limit = 2;
    miss(bender_ssa_machine_transitive, &context, root, 7, args);
    assert(budget.last_request == 3);
    assert(budget.limit == 2);

    /* With both gates open the same overflow is published once. */
    budget.last_request = 0;
    budget.limit = 4;
    double out = -1;
    int32_t polls = -1;
    assert(bender_ssa_machine_transitive(&context, root, 7, args, &out, &polls));
    assert(isinf(out) && polls == 4 && budget.last_request == 4);
    assert((fetestexcept(FE_ALL_EXCEPT) & (FE_DIVBYZERO | FE_OVERFLOW)) ==
           (FE_DIVBYZERO | FE_OVERFLOW));
    bender_gcunroot(alternate);
    for (size_t i = 2; i < sizeof args / sizeof *args; i++) bender_gcunroot(args[i]);
}
