/* AI-authored corrected-path ordinary callback/state regression fixture.
 * Include only a source-order-verified CORRECTED amalgamation. No forced stack
 * relocation, stale storage access, baseline crash mode or exploit witness.
 * Source-order companion checks the refresh before post-callback stack use.
 */
#ifndef CALLBACK_REFRESH_AMALGAMATION
#error corrected source-verified amalgamation required
#endif
#include CALLBACK_REFRESH_AMALGAMATION
#include <assert.h>
#include <stdio.h>

static BenderTable *env;
static Bender payload, resolved_method;
static BenderFunction *nested, *expected_caller;
static int direct_calls, direct_gets, resolutions, cfun_calls, error_mode, cases;
static Bender keep(Bender x) { bender_gcroot(x); return x; }
static Bender eval_keep(const char *text) {
    Bender out;
    assert(!bender_dostring(env, text, "callback-refresh-fixture", &out));
    return keep(out);
}

/* Assert state only via authoritative current backing. Never retain/dereference
 * an old stack/frame pointer across a nested call or collection. */
static void nested_state_checks(void) {
    BenderFiber *f = bender_vm.fiber;
    assert(f);
    int32_t frame_index = f->frame;
    BenderFunction *fun = bender_stack_frame(f->data + frame_index)->func;
    const uint32_t *pc = bender_stack_frame(f->data + frame_index)->pc;
    assert(fun == expected_caller && pc == fun->def->bytecode + 1);
    Bender first = bender_call(nested, 0, NULL);
    assert(bender_equals(first, payload));
    assert(bender_vm.fiber == f && f->frame == frame_index);
    assert(bender_stack_frame(f->data + f->frame)->func == fun);
    assert(bender_stack_frame(f->data + f->frame)->pc == pc);
    Bender second;
    assert(bender_pcall(nested, 0, NULL, &second, NULL) == BENDER_SIGNAL_OK);
    assert(bender_equals(second, payload));
    bender_collect();
    assert(bender_vm.fiber == f && f->frame == frame_index);
    assert(bender_stack_frame(f->data + f->frame)->func == fun);
    assert(bender_stack_frame(f->data + f->frame)->pc == pc);
}
static Bender direct_call(void *data, int32_t argc, Bender *argv) {
    (void)data; (void)argv;
    assert(argc == 1);
    direct_calls++;
    nested_state_checks();
    if (error_mode) bender_panic("callback-refresh deliberate language error");
    return payload;
}
static int direct_get(void *data, Bender key, Bender *out) {
    (void)data;
    assert(bender_checkint(key) && bender_unwrap_integer(key) == 0);
    direct_gets++;
    nested_state_checks();
    if (error_mode) bender_panic("callback-refresh deliberate language error");
    *out = payload;
    return 1;
}
static int method_get(void *data, Bender key, Bender *out) {
    (void)data;
    assert(bender_equals(key, bender_ckeywordv("run")));
    resolutions++;
    nested_state_checks();
    if (error_mode == 1) bender_panic("callback-refresh deliberate language error");
    if (error_mode == 2) return 0;
    *out = resolved_method;
    return 1;
}
static Bender resolved_cfun(int32_t argc, Bender *argv) {
    (void)argv;
    bender_fixarity(argc, 1);
    cfun_calls++;
    /* C-function frame routing is intentionally distinct from getter state. */
    bender_collect();
    return payload;
}
static const BenderAbstractType call_type = {.name = "test/refresh-call", .call = direct_call};
static const BenderAbstractType get_type = {.name = "test/refresh-get", .get = direct_get};
static const BenderAbstractType resolver_type = {.name = "test/refresh-resolver", .get = method_get};
static Bender object(const BenderAbstractType *type) {
    return keep(bender_wrap_abstract(bender_abstract(type, 1)));
}

static BenderFunction *finish(BenderFuncDef *d) {
    assert(!bender_verify(d));
    BenderFunction *fn = bender_thunk(d); keep(bender_wrap_function(fn)); return fn;
}
/* slot0 callee; slot1 argument. PUSH then CALL or TAILCALL ensures committed PC1.
 * For CALL, dest0/1 test callee/argument aliases; dest2 is independent. */
static BenderFunction *caller(int tail, unsigned dest) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->slotcount = 3; d->arity = d->min_arity = d->max_arity = 2;
    d->bytecode_length = tail ? 2 : 3;
    d->bytecode = bender_malloc((size_t)d->bytecode_length * sizeof(uint32_t)); assert(d->bytecode);
    d->bytecode[0] = JOP_PUSH | (1u << 8);
    d->bytecode[1] = tail ? JOP_TAILCALL : JOP_CALL | (dest << 8);
    if (!tail) d->bytecode[2] = JOP_RETURN | (dest << 8);
    return finish(d);
}
/* Outer always makes a real non-tail call to inner so its tailcall exercises
 * the nonentrance pop/restore/result-write path. No source optimizer ambiguity. */
static BenderFunction *outer_caller(void) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->slotcount = 4; d->arity = d->min_arity = d->max_arity = 3;
    d->bytecode_length = 4;
    d->bytecode = bender_malloc(4 * sizeof(uint32_t)); assert(d->bytecode);
    d->bytecode[0] = JOP_PUSH | (1u << 8);
    d->bytecode[1] = JOP_PUSH | (2u << 8);
    d->bytecode[2] = JOP_CALL | (3u << 8);
    d->bytecode[3] = JOP_RETURN | (3u << 8);
    return finish(d);
}
static void exercise(Bender callee, Bender argument, int expect_error) {
    for (int tail = 0; tail <= 1; tail++) {
        for (int outer = 0; outer <= 1; outer++) {
            for (unsigned dest = 0; dest < (tail ? 1u : 3u); dest++) {
                BenderFunction *inner = caller(tail, dest);
                expected_caller = inner;
                Bender args[3] = {bender_wrap_function(inner), callee, argument};
                BenderFunction *entry = outer ? outer_caller() : inner;
                BenderFiber *f = bender_fiber(entry, 64, outer ? 3 : 2, outer ? args : args + 1);
                assert(f); keep(bender_wrap_fiber(f));
                Bender out;
                BenderSignal sig = bender_continue(f, bender_wrap_nil(), &out); keep(out);
                assert(sig == (expect_error ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
                if (!expect_error) {
                    assert(bender_checktype(out, BENDER_TABLE));
                    assert(bender_unwrap_table(out) == bender_unwrap_table(payload));
                } else {
                    BenderStackFrame *frame = bender_stack_frame(f->data + f->frame);
                    assert(frame->func == inner && frame->pc == inner->def->bytecode + 1);
                    assert(bender_checktype(out, BENDER_STRING));
                    const char *text = (const char *)bender_unwrap_string(out);
                    assert(strstr(text, error_mode == 2 ? "unknown method" : "callback-refresh deliberate language error"));
                }
                cases++;
            }
        }
    }
}
int main(void) {
    assert(!bender_init());
    env = bender_core_env(NULL); keep(bender_wrap_table(env));
    payload = eval_keep("@{:identity @[1 2 3]}");
    bender_def(env, "refresh-payload", payload, "rooted fixture payload");
    nested = bender_unwrap_function(eval_keep("(fn [] (gccollect) refresh-payload)"));
    Bender own = object(&call_type), get = object(&get_type), resolver = object(&resolver_type);
    Bender key = keep(bender_ckeywordv("run"));
    Bender zero = bender_wrap_integer(0);
    error_mode = 0;
    int before = direct_calls; exercise(own, zero, 0); assert(direct_calls == before + 8);
    before = direct_gets; exercise(get, zero, 0); assert(direct_gets == before + 8);
    Bender function = eval_keep("(fn [self] refresh-payload)");
    Bender methods[3] = {function, bender_wrap_cfunction(resolved_cfun), own};
    for (int i = 0; i < 3; i++) {
        resolved_method = methods[i];
        before = resolutions; int calls_before = direct_calls, c_before = cfun_calls;
        exercise(key, resolver, 0);
        assert(resolutions == before + 8);
        assert(direct_calls == calls_before + (i == 2 ? 8 : 0));
        assert(cfun_calls == c_before + (i == 1 ? 8 : 0));
    }
    error_mode = 1;
    exercise(own, zero, 1); exercise(get, zero, 1); exercise(key, resolver, 1);
    error_mode = 2;
    exercise(key, resolver, 1);
    bender_deinit();
    printf("AI-authored corrected callback refresh ordinary contracts passed cases=%d\n", cases);
    return 0;
}
