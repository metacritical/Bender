/* AI-authored test host for the trusted vendored suite. Reuse the desktop
 * owner's install protocol; never add a general file loader to bender-jit. */
#define main desktop_cli_main
#include "../../../../tools/desktop-jit/host.c"
#undef main
#include <assert.h>

#ifdef SUITE_LINKED
extern const Unit *suite_unit_0(void);
#endif

int main(int argc, char **argv) {
    assert(argc == 4 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender targets, emit, res;
    assert(!bender_dostring(env, "(dofile \"tools/desktop-jit/front.ben\" :env (curenv))",
                            "<desktop-suite>", NULL));
    assert(bender_resolve(env, bender_csymbol("jit-unit"), &emit));
    assert(!bender_dostring(env, "(eval-string (slurp (os/getenv \"SUITE_FIXTURE\")))", "<fixture>", &targets));
    assert(bender_checktype(targets, BENDER_TUPLE));
    bender_gcroot(targets);
    const Bender *fns = bender_unwrap_tuple(targets);
    assert(bender_tuple_length(fns) == 3);
    BenderFunction *suite = bender_unwrap_function(fns[2]);
    const Unit *units[2] = {NULL, NULL};
    /* All eight workloads finish their original warm and measured calls in
     * the VM before we attempt compilation. No attachment to a parked frame. */
    assert(apply(env, suite, 0, NULL, &res));
    puts("completed_interpreted_suite");
    for (int i = 0; i < 2; ++i) {
        BenderFunction *fn = bender_unwrap_function(fns[i]);
        assert(unclaimed(fn));
        if (!strcmp(argv[1], "live")) {
            const char *reason;
            Timings times = {0};
            units[i] = prepare(env, bender_unwrap_function(emit), fns[i], 1, argv[i + 2], &reason, &times);
            if (!units[i]) {
                /* pisum captures its result array. Although the offline
                 * adapter can emit it, the live owner requires no captures. */
                if (i != 1 || !fn->def->environments_length || strcmp(reason, "shape")) return fail(reason);
                fprintf(stderr, "pisum refused: %s (captures)\n", reason);
            }
        } else if (!strcmp(argv[1], "linked")) {
#ifdef SUITE_LINKED
            if (!i) {
                units[i] = suite_unit_0();
                assert(units[i] && bender_native_matches(fn->def, units[i]->code));
                assert(bender_native_register(fn, units[i]->code));
            }
#else
            return fail("no prelinked units");
#endif
        } else assert(!strcmp(argv[1], "vm"));
        assert(!units[i] || !units[i]->entries());
    }
    puts("measured_suite");
    assert(apply(env, suite, 0, NULL, &res));
    for (int i = 0; i < 2; ++i) {
        if (!units[i]) continue;
        assert(units[i]->entries() && units[i]->ops());
        printf("work,%d,%" PRIu64 ",%" PRIu64 "\n", i, units[i]->entries(), units[i]->ops());
    }
    bender_gcunroot(targets);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}
