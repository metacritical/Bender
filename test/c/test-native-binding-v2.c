/* AI-authored dormant binding/reservation driver; never calls an executor. */
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../../src/core/bender-features.h"
#include "../../src/core/state.h"
#include "../../src/core/native_activation_v2.h"
static uint32_t execute(BenderNativeInvocationV2 *i, BenderNativeExitV2 *e) {
    (void)i; (void)e; assert(0); return 1;
}
int main(void) {
    uint32_t word = JOP_RETURN_NIL;
    uint64_t region = 1, capture = 0, id, other;
    BenderFuncDef d = {0}; BenderFunction f = {0};
    BenderNativeCodeV2 n = {0}; BenderNativeObservationV2 o = {0};
    BenderNativeInvocationV2 i, j; BenderNativeExitV2 e;
    BenderNativeActivationV2 *a, *child;
    bender_init();
    d.bytecode = &word; d.bytecode_length = 1; d.slotcount = 2; f.def = &d;
    n.abi = 2; n.size = sizeof(n); n.capabilities = 5; n.execute = execute;
    n.words = &word; n.length = 1; n.slotcount = 2;
    n.region_mask = &region; n.known_capture_mask = &capture; n.region_mask_words = 1;
    assert(!bender_native_register_v2(&f, &n, &id));
    o.definition = &d; o.vm = bender_native_activation_v2_vm();
    o.owner = 2; o.stack = 3; o.frame = 4; o.generation = 5; o.descriptor = id;
    bender_native_activation_v2_test_allocation_fail(1);
    assert(!bender_native_activation_v2_reserve(&i, &o));
    assert(!bender_vm.native_v2_activations);
    bender_native_activation_v2_test_allocation_fail(0);
    bender_native_activation_v2_test_exhaust(1);
    assert(!bender_native_activation_v2_reserve(&i, &o));
    assert(!bender_vm.native_v2_activations);
    bender_native_activation_v2_test_exhaust(0);
    a = bender_native_activation_v2_reserve(&i, &o); assert(a && a->owned);
    assert(a->execute == execute && a->code->capabilities == 5);
    assert(a->origin.frame == o.frame && a->origin.frame_offset == o.frame_offset);
    assert(!bender_native_registry_add_v2(&n, &other) && other != id);
    bender_native_v2_test_hot(1);
    assert(bender_native_v2_binding_matches(a->binding, &d));
    d.slotcount++; assert(!bender_native_v2_binding_matches(a->binding, &d)); d.slotcount--;
    word = JOP_NOOP; assert(!bender_native_v2_binding_matches(a->binding, &d)); word = JOP_RETURN_NIL;
    d.environments_length++; assert(!bender_native_v2_binding_matches(a->binding, &d)); d.environments_length--;
    bender_native_v2_test_hot(0);
    BenderNativeCookieV2 cookie = bender_native_activation_v2_suspend(&i, &o);
    child = bender_native_activation_v2_reserve(&j, &o); assert(child);
    bender_native_activation_v2_abandon(child);
    assert(a->phase == NV2_SUSPENDED && child->phase == NV2_ABANDONED);
    bender_native_activation_v2_discard(child);
    bender_native_activation_v2_switch(NULL, 0);
    assert(a->parked);
    bender_native_activation_v2_switch(NULL, 1);
    bender_native_v2_test_hot(1);
    assert(bender_native_activation_v2_resume(cookie, &i, &o));
    bender_native_activation_v2_emit(&i, 0, &o, NULL, &e);
    bender_native_activation_v2_finish(a, 0, &o, &e);
    bender_native_v2_test_hot(0);
    bender_native_activation_v2_discard(a);
    a = bender_native_activation_v2_reserve(&i, &o); assert(a);
    cookie = bender_native_activation_v2_suspend(&i, &o);
    BenderNativeObservationV2 changed = o; changed.epoch++;
    bender_native_v2_test_hot(1);
    assert(!bender_native_activation_v2_resume(cookie, &i, &changed));
    bender_native_activation_v2_emit(&i, 0, &changed, NULL, &e);
    bender_native_activation_v2_finish(a, 0, &changed, &e);
    bender_native_v2_test_hot(0);
    bender_native_activation_v2_discard(a);
    /* An actual crossing loses the executor's automatic facade, not its
     * heap record. Teardown reclaims the abandoned record without a dead
     * C-frame cleanup call. */
    {
        BenderTryState outer;
        if (bender_try(&outer) == BENDER_SIGNAL_OK) {
            a = bender_native_activation_v2_reserve(&i, &o); assert(a);
            (void)bender_native_activation_v2_suspend(&i, &o);
            child = bender_native_activation_v2_reserve(&j, &o); assert(child);
            bender_panic("binding unwind");
        }
        bender_restore(&outer);
        assert(!bender_vm.native_v2_activations);
    }
    bender_native_v2_def_freed(&d);
    bender_deinit(); puts("native v2 immutable binding passed");
    return 0;
}
