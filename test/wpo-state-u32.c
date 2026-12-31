/* Exercise the linked generator's descriptor with different live captures.
 * Check every exit before letting the interpreter finish the same frame.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#include "fiber.h"
#include "gc.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int wpo_state_test_pc;
#define BENDER_WPO_STATE_TEST 1
#define BENDER_NATIVE_TELEMETRY 1
#define BENDER_NATIVE_RETIRE_CENSUS 1
#include WPO_STATE_NATIVE_C

#define JOIN_(a,b) a ## b
#define JOIN(a,b) JOIN_(a,b)
#define EXEC(field) JOIN(WPO_STATE_EXECUTOR,field)

static BenderFunction *generator(BenderTable *env) {
    /* Same frame and bytecode as the benchmark, but fresh storage. */
    const char *source =
        "((fn [unused modulus factor bias]"
        "   (var seed 42)"
        "   (defn gen-random []"
        "     (set seed (% (+ (* seed factor) bias) modulus))"
        "     (/ (* 1.0 seed) modulus))"
        "   gen-random) nil 139968 3877 29573)";
    Bender value;
    assert(!bender_dostring(env, source, "generator", &value));
    assert(bender_checktype(value, BENDER_FUNCTION));
    bender_gcroot(value);
    BenderFunction *fn = bender_unwrap_function(value);
    assert(bender_native_matches(fn->def, &EXEC(_code)));
    assert(fn->def->bytecode_length == 14 && fn->def->slotcount == 4);
    assert(!fn->envs[0]->offset && fn->envs[0]->length >= 5);
    return fn;
}

static void same(Bender value, double expected) {
    assert(bender_checktype(value, BENDER_NUMBER));
    double actual = bender_unwrap_number(value);
    assert((isnan(actual) && isnan(expected)) || !memcmp(&actual, &expected, sizeof actual));
}

static void check(BenderFunction *fn, double seed, double factor, double bias,
                  double modulus, int seam, int stop) {
    BenderFuncDef *d = fn->def;
    Bender *v = fn->envs[0]->as.values;
    v[1] = bender_wrap_number(modulus);
    v[2] = bender_wrap_number(factor);
    v[3] = bender_wrap_number(bias);
    v[4] = bender_wrap_number(seed);
    BenderFiber *f = bender_fiber(fn, 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    Bender *s = f->data + f->frame;
    for (int i = 0; i < 4; ++i) s[i] = bender_wrap_integer(90 + i);
    uint64_t before[14], writes = EXEC(_commits);
    memcpy(before, EXEC(_retired), sizeof before);
    uint32_t *pc = d->bytecode;
    wpo_state_test_pc = seam;
    assert(WPO_STATE_EXECUTOR(f, d, &pc) == BENDER_NATIVE_VM);
    assert(pc == d->bytecode + stop);
    for (int i = 0; i < 14; ++i) assert(EXEC(_retired)[i] - before[i] == (uint64_t)(i < stop));
    assert(EXEC(_commits) - writes == (uint64_t)(stop >= 8));
    double product = seed * factor, sum = product + bias;
    double residue = fmod(sum, modulus), result = residue / modulus;
    same(v[4], stop >= 8 ? residue : seed);
    same(s[0], stop >= 11 ? residue : stop >= 5 ? sum : stop >= 1 ? seed : 90);
    same(s[1], stop >= 13 ? result : stop >= 9 ? 1 : stop >= 6 ? modulus :
               stop >= 4 ? bias : stop >= 2 ? factor : 91);
    same(s[2], stop >= 7 ? residue : stop >= 3 ? product : 92);
    same(s[3], stop >= 12 ? modulus : stop >= 10 ? residue : 93);
    bender_fiber_frame(f)->pc = pc;
    f->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    same(out, result);
    same(v[4], residue);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void full_period(BenderFunction *fn) {
    BenderFuncDef *d = fn->def;
    Bender *v = fn->envs[0]->as.values;
    BenderFiber *f = bender_fiber(fn, 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    uint64_t before = EXEC(_commits);
    wpo_state_test_pc = -1;
    for (uint32_t seed = 0; seed < 139968; ++seed) {
        v[4] = bender_wrap_number(seed);
        uint32_t *pc = d->bytecode;
        assert(WPO_STATE_EXECUTOR(f, d, &pc) == BENDER_NATIVE_VM);
        assert(pc == d->bytecode + 13);
        double expected = fmod((double)seed * 3877 + 29573, 139968);
        same(v[4], expected);
        same(f->data[f->frame + 1], expected / 139968);
    }
    assert(EXEC(_commits) - before == 139968);
    bender_gcunroot(bender_wrap_fiber(f));
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    BenderFunction *first = generator(env), *other = generator(env);
    full_period(first);
    for (int k = 0; k <= 13; ++k) check(first, 42, 3877, 29573, 139968, k, k);
    check(other, 0, 0, UINT32_MAX, UINT32_MAX, -1, 13);
    check(first, UINT32_MAX, 1, 0, 17, -1, 13);
    same(other->envs[0]->as.values[4], 0);
    check(first, 139967, 3877, 29573, 139968, -1, 13);
    check(first, 3, 5, 9, 1, -1, 13);
    check(first, UINT32_MAX, UINT32_MAX, 0, 7, -1, 2);
    check(first, UINT32_MAX, 1, 1, 7, -1, 4);
    check(first, -0.0, 1, -0.0, 7, -1, 2);
    check(first, -7, 2, 0, 7, -1, 2);
    check(first, 1.5, 2, 0, 7, -1, 2);
    check(first, 1, 1, 0.5, 7, -1, 4);
    check(first, 1, 1, 0, -3, -1, 6);
    check(first, 1, 1, 0, 0, -1, 6);
    check(first, 1, 1, 0, INFINITY, -1, 5);
    bender_deinit();
    puts("PASS captured uint32: 139968 seeds, 14 resume PCs, distinct state, live bounds and signed zero");
    return 0;
}
