/* AI-authored embedding check for the public single-turn API. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Bender request_interrupt(int32_t argc, Bender *argv) {
    (void)argv;
    bender_fixarity(argc, 0);
    bender_loop1_interrupt(NULL); /* from inside the active task */
    return bender_wrap_nil();
}

static int acknowledged;
static BenderFiber *driven;
static void acknowledge(BenderEVGenericMessage msg) {
    (void)msg;
    assert(!bender_vm.fiber && bender_atomic_load_relaxed(&bender_vm.auto_suspend));
    assert(bender_fiber_status(driven) == BENDER_STATUS_USER8); /* INTERRUPT */
    ++acknowledged;
    bender_interpreter_interrupt_handled(NULL);
}

static Bender post_ack(int32_t argc, Bender *argv) {
    (void)argv;
    bender_fixarity(argc, 0);
    BenderEVGenericMessage msg = {0};
    bender_interpreter_interrupt(NULL);
    bender_ev_post_event(&bender_vm, acknowledge, msg);
    return bender_wrap_nil();
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env, "request-interrupt", bender_wrap_cfunction(request_interrupt), NULL);
    Bender value;
    assert(!bender_dostring(env, "(fn [] (var i 0) (while (< i 1700) (++ i)) i)", "host", &value));
    BenderFunction *fn = bender_unwrap_function(value);
    BenderFiber *ref = bender_fiber(fn, 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(ref));
    BenderFiber *f = bender_fiber(fn, 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    bender_vm.quantum = 1;
    bender_schedule(f, bender_wrap_nil());
    unsigned parked = 0;
    for (;;) {
        Bender answer;
        BenderSignal sig = bender_continue(ref, bender_wrap_nil(), &answer);
        int32_t left = bender_vm.quantum_remaining;
        assert(!bender_loop1());
        assert(left == bender_vm.quantum_remaining);
        if (sig == BENDER_SIGNAL_OK) {
            assert(bender_fiber_status(f) == BENDER_STATUS_DEAD && bender_loop_done());
            assert(bender_equals(answer, f->last_value) && bender_unwrap_number(answer) == 1700);
            break;
        }
        assert(sig == BENDER_SIGNAL_INTERRUPT && !bender_loop_done());
        assert(bender_fiber_frame(ref)->pc == bender_fiber_frame(f)->pc);
        assert(!memcmp(ref->data + ref->frame, f->data + f->frame, sizeof(Bender) * fn->def->slotcount));
        ++parked;
        /* While queued, the scheduler must hold its own root. */
        bender_gcunroot(bender_wrap_fiber(f));
        bender_collect();
        bender_gcroot(bender_wrap_fiber(f));
    }
    assert(parked >= 8);
    assert(!bender_dostring(env, "(fn [] (request-interrupt) (var i 0) (while (< i 1000) (++ i)) i)",
                            "interrupt", &value));
    BenderFiber *external = bender_fiber(bender_unwrap_function(value), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(external));
    bender_schedule(external, bender_wrap_nil());
    assert(bender_loop1() == external);
    assert(bender_atomic_load_relaxed(&bender_vm.auto_suspend));
    bender_interpreter_interrupt_handled(NULL);
    bender_schedule(external, bender_wrap_nil());
    bender_loop();
    assert(bender_loop_done() && bender_fiber_status(external) == BENDER_STATUS_DEAD);
    assert(bender_unwrap_number(external->last_value) == 1000);
    bender_def(env, "post-ack", bender_wrap_cfunction(post_ack), NULL);
    assert(!bender_dostring(env, "(fn [] (var i 0) (while (< i 3000) (++ i)"
                            " (when (= i 1300) (post-ack))) i)", "driven", &value));
    driven = bender_fiber(bender_unwrap_function(value), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(driven));
    assert(bender_loop_fiber(driven) == BENDER_STATUS_DEAD);
    assert(acknowledged == 1 && bender_unwrap_number(driven->last_value) == 3000);
    printf("host checks: %u parked turns, queued GC, direct and driven interrupt/ack/resume passed\n", parked);
    bender_deinit();
    return 0;
}
