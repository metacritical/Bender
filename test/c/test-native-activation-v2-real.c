/* AI-authored independent review probes */
#define main original_main
#include "test-native-activation-v2.c"
#undef main
static BenderFunction *yieldfn;
static BenderNativeActivationV2 active;
static Bender probe(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    BenderNativeInvocationV2 inv;
    BenderNativeObservationV2 o = observation();
    o.fiber = bender_vm.fiber;
    o.owner = bender_native_activation_v2_fiber_id(o.fiber);
    assert(bender_native_activation_v2_begin(&active, &inv, &o));
    (void)bender_native_activation_v2_suspend(&inv, &o);
    bender_call(yieldfn, 0, NULL);
    assert(!"cancel should cross this frame");
    return bender_wrap_nil();
}
int main(void) {
    Bender out;
    bender_init(); definition.bytecode_length = 3;
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    assert(!bender_dostring(env, "(fn [] (yield 17))", "probe", &out));
    yieldfn = bender_unwrap_function(out); bender_gcroot(out);
    BenderReg regs[] = {{"review-probe", probe, NULL}, {NULL, NULL, NULL}};
    bender_cfuns(env, NULL, regs);
    assert(!bender_dostring(env, "(fn [] (review-probe))", "probe", &out));
    BenderFunction *entry = bender_unwrap_function(out); bender_gcroot(out);
    BenderFiber *f = bender_fiber(entry, 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_YIELD);
    assert(active.parked && active.phase == NV2_SUSPENDED);
    assert(bender_continue_signal(f, bender_wrap_integer(42), &out, BENDER_SIGNAL_ERROR) == BENDER_SIGNAL_ERROR);
    assert(active.phase == NV2_ABANDONED && !bender_vm.native_v2_activations);
    puts("real continue_signal cancellation: PASS");
    BenderFiber *old = bender_fiber(entry, 64, 0, NULL);
    uint64_t before = bender_native_activation_v2_fiber_id(old);
    bender_collect();
    int reused = 0;
    for (int n = 0; n < 200000; n++) {
        BenderFiber *next = bender_fiber(entry, 64, 0, NULL);
        if (next == old) {
            assert(bender_native_activation_v2_fiber_id(next) != before);
            reused = 1; break;
        }
        if ((n & 127) == 127) bender_collect();
    }
    assert(reused);
    puts("real GC fiber address reuse identity: PASS");
    bender_deinit(); return 0;
}
