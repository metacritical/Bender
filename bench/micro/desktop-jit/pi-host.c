/* AI-authored J3.1 offline differential; no DSO or timing in this host. */
#include "state.h"
#include "fiber.h"
#include "fixture.h"
#include <bender-native-poll.h>
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

#ifdef PI_EXECUTOR_C
static uint64_t strip_batches, strip_credits;
static void witness_charge(const BenderNativePollView *view, int32_t n) {
    assert(n >= 0 && *view->quantum);
    ++strip_batches;
    strip_credits += (uint32_t)n;
    bender_native_poll_consume_visible(view, n);
}
#define bender_native_poll_consume_visible witness_charge
#include PI_EXECUTOR_C
#undef bender_native_poll_consume_visible
#endif

static uint64_t mix(uint64_t digest, uint64_t word) {
    return (digest ^ word) * UINT64_C(1099511628211);
}

int main(void) {
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(!bender_dostring(env, fixture_source, FIXTURE_NAME, &value));
    assert(bender_checktype(value, BENDER_FUNCTION));
    bender_gcroot(value);
    BenderFunction *fn = bender_unwrap_function(value);
    assert(!fn->def->native_code && !bender_native_registry_count());
#ifdef PI_EXECUTOR_C
    const BenderNativeCode *code = PI_DESCRIPTOR;
    assert(code->length == 23 && code->slotcount == 10 && code->region_mask[0] == UINT64_C(0xff1ff));
    bender_debug_break(fn->def, 0);
    assert(!bender_native_matches(fn->def, code) && !fn->def->native_code);
    bender_debug_unbreak(fn->def, 0);
    assert(bender_native_matches(fn->def, code) && bender_native_register(fn, code));
#endif
    BenderFiber *fiber = bender_fiber(fn, 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(fiber));
    uint64_t parks = 0, digest = UINT64_C(14695981039346656037);
    Bender out;
    BenderSignal sig;
    bender_vm.quantum = 1;
    while ((sig = bender_continue(fiber, bender_wrap_nil(), &out)) == BENDER_SIGNAL_INTERRUPT) {
        assert(++parks < 100000 && !bender_vm.quantum_remaining);
        digest = mix(digest, (uint32_t)(bender_fiber_frame(fiber)->pc - fn->def->bytecode));
        digest = mix(digest, (uint32_t)bender_vm.quantum_remaining);
        for (int i = 0; i < fn->def->slotcount; i++) {
            Bender x = fiber->data[fiber->frame + i];
            digest = mix(digest, bender_type(x));
            if (bender_checktype(x, BENDER_NUMBER)) {
                union { double number; uint64_t bits; } n = { .number = bender_unwrap_number(x) };
                digest = mix(digest, n.bits);
            }
        }
    }
    assert(sig == BENDER_SIGNAL_OK && bender_checktype(out, BENDER_NUMBER));
    assert(bender_unwrap_number(out) == 1.6448340718480652 && parks > 0);
    printf("{\"result\":%.17g,\"parks\":%" PRIu64 ",\"park_digest\":\"%" PRIx64 "\"",
           bender_unwrap_number(out), parks, digest);
#ifdef PI_EXECUTOR_C
    assert(strip_batches > 0 && strip_credits > strip_batches);
    printf(",\"strip_batches\":%" PRIu64 ",\"strip_credits\":%" PRIu64,
           strip_batches, strip_credits);
#endif
    puts("}");
    bender_gcunroot(bender_wrap_fiber(fiber));
    bender_gcunroot(value);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}
