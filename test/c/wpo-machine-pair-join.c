/* AI-authored standalone differential included in the machine C harness.
 * Only the truthy arm performs an inexact division. */
static void check_pair_join(Bender root, Bender other) {
    const BenderFunction *functions[] = {bender_unwrap_function(root)};
    BenderSsaMachineContext context = {functions, 1, NULL, NULL};
    Bender inputs[] = {bender_wrap_true(), bender_wrap_false(), bender_wrap_nil(),
                       bender_wrap_number(0), other};
    fenv_t saved;
    assert(!fegetenv(&saved));
    for (unsigned i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
        Bender *arg = inputs + i;
        const int truth = bender_truthy(*arg);
        const double expected = vm(root, 1, arg);
        assert(bits(expected) == bits(truth ? -0.0 : 0.0));
        assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
        double actual = 42;
        int32_t polls = -1;
        assert(bender_ssa_machine_pair_join(&context, root, 1, arg, &actual, &polls));
        assert(bits(actual) == bits(expected) && polls == 0);
        assert(fetestexcept(FE_ALL_EXCEPT) == (FE_DIVBYZERO | (truth ? FE_INEXACT : 0)));
    }
    miss(bender_ssa_machine_pair_join, &context, other, 1, inputs);
    miss(bender_ssa_machine_pair_join, &context, root, 0, NULL);
    assert(!fesetround(FE_DOWNWARD));
    miss(bender_ssa_machine_pair_join, &context, root, 1, inputs);
    assert(!fesetenv(&saved));
}
