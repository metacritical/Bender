/* AI-authored: ordinary compiler output, ordinary CALL/TAILCALL poll. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void reject(const uint8_t *bytes, size_t len, const char *message);

static Bender eval(BenderTable *env, const char *source) {
    Bender out;
    assert(!bender_dostring(env, source, "pending-marshal", &out));
    return out;
}

static void check(BenderTable *env, const char *source, int polls, int tail) {
    Bender function = eval(env, source);
    bender_gcroot(function);
    BenderFiber *f = bender_fiber(bender_unwrap_function(function), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = polls;
    Bender result;
    assert(bender_continue(f, bender_wrap_nil(), &result) == BENDER_SIGNAL_INTERRUPT);
    BenderStackFrame *frame = bender_fiber_frame(f);
    assert((*frame->pc & 127) == (tail ? JOP_TAILCALL : JOP_CALL));
    assert(f->stacktop - f->stackstart == 2);
    assert(bender_equals(f->data[f->stackstart], bender_wrap_integer(123)));
    assert(bender_equals(f->data[f->stackstart + 1], bender_wrap_integer(456)));
    if (polls == 2) assert(frame->prevframe != 0);
    BenderBuffer *buffer = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(buffer));
    bender_marshal(buffer, bender_wrap_fiber(f), NULL, 0);
    assert(buffer->data[0] == 235);
    reject(buffer->data, (size_t)buffer->count - 1, "unexpected end of source");
    Bender copy = bender_unmarshal(buffer->data, buffer->count, 0, NULL, NULL);
    bender_gcroot(copy);
    BenderFiber *g = bender_unwrap_fiber(copy);
    assert(g->stacktop - g->stackstart == 2);
    assert(bender_equals(g->data[g->stackstart], bender_wrap_integer(123)));
    assert(bender_equals(g->data[g->stackstart + 1], bender_wrap_integer(456)));
    bender_collect();
    bender_vm.quantum = 0;
    assert(bender_continue(f, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    assert(bender_equals(result, bender_wrap_integer(123)));
    assert(bender_continue(g, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    assert(bender_equals(result, bender_wrap_integer(123)));
    bender_gcunroot(copy);
    bender_gcunroot(bender_wrap_buffer(buffer));
    bender_gcunroot(bender_wrap_fiber(f));
    bender_gcunroot(function);
}

static void check_alias(BenderTable *env) {
    Bender function = eval(env, "(fn [] (def a @[123]) (def f (fn [x y] x)) (def r (f a a)) r)");
    bender_gcroot(function);
    BenderFiber *f = bender_fiber(bender_unwrap_function(function), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    bender_vm.quantum = 1; bender_vm.quantum_inherit = 1;
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
    assert(f->stacktop - f->stackstart == 2);
    BenderBuffer *buffer = bender_buffer(0); bender_gcroot(bender_wrap_buffer(buffer));
    bender_marshal(buffer, bender_wrap_fiber(f), NULL, 0);
    Bender copy = bender_unmarshal(buffer->data, buffer->count, 0, NULL, NULL);
    bender_gcroot(copy);
    BenderFiber *g = bender_unwrap_fiber(copy);
    Bender a = g->data[g->stackstart], b = g->data[g->stackstart + 1];
    assert(bender_checktype(a, BENDER_ARRAY));
    assert(bender_unwrap_array(a) == bender_unwrap_array(b));
    assert(bender_unwrap_array(a) != bender_unwrap_array(f->data[f->stackstart]));
    bender_collect(); bender_vm.quantum = 0;
    assert(bender_continue(g, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_unwrap_array(out) == bender_unwrap_array(a));
    assert(bender_equals(bender_unwrap_array(out)->data[0], bender_wrap_integer(123)));
    bender_gcunroot(copy); bender_gcunroot(bender_wrap_buffer(buffer));
    bender_gcunroot(bender_wrap_fiber(f)); bender_gcunroot(function);
}

static void reject(const uint8_t *bytes, size_t len, const char *message) {
    BenderTryState state;
    BenderSignal signal = bender_try(&state);
    if (!signal) (void)bender_unmarshal(bytes, len, 0, NULL, NULL);
    bender_restore(&state);
    assert(signal == BENDER_SIGNAL_ERROR);
    assert(bender_checktype(state.payload, BENDER_STRING));
    assert(strstr((const char *)bender_unwrap_string(state.payload), message));
}

static void malformed(void) {
    /* Tags, flags, frame, start, top, max; integer 205 introduces int32. */
    const uint8_t overflow_frame[] = {235, 0, 205,127,255,255,255, 4, 4, 4};
    const uint8_t huge_pending[] = {235, 0, 4, 8, 205,127,255,255,255, 205,127,255,255,255};
    const uint8_t overflow_prev[] = {235, 0, 4, 8, 9, 9, 0, 205,127,255,255,255, 0, 201,201,201,201};
    const uint8_t truncated[] = {235, 0, 0, 4, 5, 5};
    const uint8_t gap_without_frame[] = {235, 0, 0, 8, 9, 9, 201,201,201,201,201};
    reject(overflow_frame, sizeof overflow_frame, "incorrect stack setup");
    reject(huge_pending, sizeof huge_pending, "stack exceeds remaining source");
    reject(overflow_prev, sizeof overflow_prev, "does not align");
    reject(truncated, sizeof truncated, "stack exceeds remaining source");
    reject(gap_without_frame, sizeof gap_without_frame, "stack exceeds remaining source");
}

int main(void) {
    bender_init();
    bender_vm.quantum = 0;
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    check(env, "(fn [] (def f (fn [x y] x)) (def r (f 123 456)) r)", 1, 0);
    check(env, "(fn [] (def f (fn [x y] x)) (f 123 456))", 1, 1);
    check(env, "(fn [] (def g (fn [] (def f (fn [x y] x)) (def r (f 123 456)) r)) (def r (g)) r)", 2, 0);
    check_alias(env);
    malformed();
    puts("fiber pending marshal CALL, TAILCALL, multi-frame and alias passed");
    bender_deinit();
    return 0;
}
