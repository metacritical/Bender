/* AI-authored checks against actual poll state at the live SSA boundary. */
#include "fiber.h"
#include "state.h"
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include "early-loop.c"

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    Bender fn;
    assert(!bender_dostring(env, source_loop, "loop.ben", &fn));
    bender_gcroot(fn);
    Bender args[] = {fn, bender_wrap_integer(3), bender_wrap_integer(1)};
    BenderFiber *f = bender_fiber(bender_unwrap_function(fn), 8192, 2, args + 1);
    bender_gcroot(bender_wrap_fiber(f));
    bender_collect();
    bender_vm.fiber = f;
    bender_vm.quantum = 100;
    for (int budget = 1; budget <= 4; ++budget) {
        Bender out = bender_wrap_integer(99);
        bender_vm.quantum_remaining = budget;
        assert(!feclearexcept(FE_ALL_EXCEPT));
        assert(!feraiseexcept(FE_DIVBYZERO));
        int before = fetestexcept(FE_ALL_EXCEPT);
        int hit = leaf_loop(3, args, &out);
        assert(hit == (budget == 4));
        if (hit) {
            assert(bender_vm.quantum_remaining == 1);
            assert(bender_unwrap_number(out) == 1.0);
            assert(fetestexcept(FE_INEXACT));
        } else {
            assert(bender_vm.quantum_remaining == budget);
            assert(fetestexcept(FE_ALL_EXCEPT) == before);
            assert(bender_unwrap_number(out) == 99);
        }
    }
    Bender out = bender_wrap_nil();
    args[1] = bender_wrap_integer(0);
    assert(leaf_loop(3, args, &out) && bender_unwrap_number(out) == 0.0);
    assert(bender_vm.quantum_remaining == 1);
    args[1] = bender_wrap_number(NAN);
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!leaf_loop(3, args, &out));
    assert(!fetestexcept(FE_INVALID) && bender_vm.quantum_remaining == 1);
    args[1] = bender_wrap_integer(0);
    bender_native_force_deopt = 1;
    assert(!leaf_loop(3, args, &out));
    bender_native_force_deopt = 0;
    f->flags |= BENDER_FIBER_BREAKPOINT;
    assert(!leaf_loop(3, args, &out));
    bender_vm.fiber = NULL;
    bender_deinit();
    puts("SSA loop: 0–3 polls, interrupt restart, FP flags, debug and forced misses passed");
    return 0;
}
