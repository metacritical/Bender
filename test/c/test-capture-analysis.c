/* AI-authored C1 finite contracts. Exact full amalgamation or matching static ABI.
 * No malformed object is executed. Cycle controls restored before any GC.
 * Source/config-qualified results are recorded separately for each build. */
#ifdef C1_AMALGAMATION
#include C1_AMALGAMATION
#else
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "bytecode_capture_model.h"
#endif
#ifdef NDEBUG
#error "C1 contracts require active assertions"
#endif
#include <assert.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>

static BenderTable *c1_env;
static int64_t c1_checks;
#define CHECK(x) do { assert(x); c1_checks++; } while (0)
static BenderFunction *c1_source(const char *text) {
    Bender out = bender_wrap_nil();
    CHECK(!bender_dostring(c1_env, text, "C1-valid-fixture", &out));
    CHECK(bender_checktype(out, BENDER_FUNCTION));
    bender_gcroot(out);
    return bender_unwrap_function(out);
}
typedef struct {
    unsigned char fields[sizeof(BenderFuncDef)];
    uint32_t words[1024], bitset[8];
    Bender constants[256];
    int32_t envs[1];
} C1Snapshot;
static void c1_take(BenderFuncDef *d, C1Snapshot *s) {
    memset(s, 0, sizeof(*s));
    memcpy(s->fields, (char *)d + offsetof(BenderFuncDef, environments),
           sizeof(*d) - offsetof(BenderFuncDef, environments));
    CHECK(d->bytecode_length <= 1024 && d->constants_length <= 256 && d->environments_length <= 1);
    memcpy(s->words, d->bytecode, d->bytecode_length * sizeof(uint32_t));
    if (d->constants_length) memcpy(s->constants, d->constants, d->constants_length * sizeof(Bender));
    if (d->environments_length) memcpy(s->envs, d->environments, d->environments_length * sizeof(int32_t));
    if (d->closure_bitset) memcpy(s->bitset, d->closure_bitset, ((d->slotcount + 31) / 32) * sizeof(uint32_t));
}
static BenderCaptureResult c1_analyze(BenderFunction *f, const BenderCaptureLimits *cap) {
    BenderCaptureResult r;
    size_t roots = bender_vm.root_count, shadows = bender_vm.shadow_count;
    uint64_t epoch = bender_vm.native_epoch, code_epoch = bender_vm.native_code_epoch;
    uint32_t generation = bender_native_registry_generation();
    C1Snapshot before[2], after;
    BenderFuncDef *defs[2] = {f->def, f->def->defs_length == 1 ? f->def->defs[0] : NULL};
    for (int i = 0; i < 2; i++) if (defs[i]) c1_take(defs[i], before + i);
    bender_capture_analyze(f, cap, &r);
    CHECK(roots == bender_vm.root_count && shadows == bender_vm.shadow_count);
    CHECK(epoch == bender_vm.native_epoch && code_epoch == bender_vm.native_code_epoch);
    CHECK(generation == bender_native_registry_generation());
    for (int i = 0; i < 2; i++) if (defs[i]) {
        c1_take(defs[i], &after); CHECK(!memcmp(before + i, &after, sizeof(after)));
    }
    CHECK(!r.lowering_authority);
    if (r.status == C1_DECLINED) {
        CHECK(!r.may_return && r.cell_count == 0 && r.use_count == 0);
        for (size_t i = 0; i < sizeof(r.cells); i++) CHECK(!((unsigned char *)r.cells)[i]);
        for (size_t i = 0; i < sizeof(r.uses); i++) CHECK(!((unsigned char *)r.uses)[i]);
    }
    return r;
}
static void c1_decline(const char *source) {
    BenderCaptureResult r = c1_analyze(c1_source(source), NULL);
    CHECK(r.status == C1_DECLINED);
}
static Bender c1_call(BenderFunction *f, int argc, Bender *argv) {
    Bender out;
    CHECK(bender_pcall(f, argc, argv, &out, NULL) == BENDER_SIGNAL_OK);
    bender_gcroot(out);
    return out;
}
static void c1_positive(void) {
    BenderFunction *factory = c1_source("(fn [a] (fn [] a))");
    CHECK(factory->def->defs_length == 1); /* non-vacuous actual compiled graph */
    BenderCaptureResult r = c1_analyze(factory, NULL), repeated = c1_analyze(factory, NULL);
    CHECK(r.status == C1_STABLE_BINDING && r.cell_count == 1 && r.use_count > 0);
    CHECK(r.closure_pc >= 0 && r.cells[0].entry_parameter);
    CHECK(r.cells[0].value_kind == C1_VALUE_UNKNOWN && !r.cells[0].deep_scalar);
    CHECK(r.cells[0].definition_pc == -1 && r.may_return);
    CHECK(!memcmp(&r, &repeated, sizeof(r)));
    Bender values[] = {bender_wrap_integer(42), bender_wrap_true(), bender_wrap_nil()};
    for (int i = 0; i < 3; i++) {
        Bender closure = c1_call(factory, 1, values + i);
        CHECK(bender_checktype(closure, BENDER_FUNCTION));
        Bender value = c1_call(bender_unwrap_function(closure), 0, NULL);
        CHECK(bender_equals(value, values[i]));
        repeated = c1_analyze(factory, NULL);
        CHECK(repeated.cells[0].value_kind == C1_VALUE_UNKNOWN);
    }
    BenderArray *array = bender_array(1);
    bender_gcroot(bender_wrap_array(array)); bender_array_push(array, bender_wrap_integer(1));
    Bender argument = bender_wrap_array(array), closure = c1_call(factory, 1, &argument);
    array->data[0] = bender_wrap_integer(9);
    Bender alias = c1_call(bender_unwrap_function(closure), 0, NULL);
    CHECK(bender_unwrap_array(alias) == array && bender_unwrap_integer(array->data[0]) == 9);
    bender_collect();
    repeated = c1_analyze(factory, NULL); CHECK(repeated.status == C1_STABLE_BINDING);
    /* Post-report host code edit is not authorized by the old snapshot. */
    uint32_t saved = factory->def->bytecode[0];
    factory->def->bytecode[0] |= 128;
    repeated = c1_analyze(factory, NULL); CHECK(repeated.status == C1_DECLINED);
    factory->def->bytecode[0] = saved; /* before GC / execution */
    CHECK(r.status == C1_STABLE_BINDING && !r.lowering_authority);
    BenderFunction *instance = bender_unwrap_function(closure);
    repeated = c1_analyze(instance, NULL); CHECK(repeated.status == C1_DECLINED);
}
static const char *c1_asm_parent =
    "(asm '{:arity 1 :defs [{:arity 0 :environments [-1] :bytecode [(ldu 0 0 0) (ret 0)]}] "
    ":bytecode [(clo 1 0) (ret 1)]})";
static BenderFunction *c1_asm(const char *parent_code, const char *child_code) {
    char text[2048];
    int n = snprintf(text, sizeof(text),
        "(asm '{:arity 1 :defs [{:arity 0 :environments [-1] :bytecode [%s]}] :bytecode [%s]})",
        child_code, parent_code);
    CHECK(n > 0 && (size_t)n < sizeof(text));
    return c1_source(text);
}
static void c1_literals_and_writes(void) {
    BenderFunction *f = c1_asm("(ldi 2 42) (clo 1 0) (ret 1)", "(ldu 0 0 2) (ret 0)");
    BenderCaptureResult r = c1_analyze(f, NULL);
    CHECK(r.status == C1_STABLE_BINDING && r.cells[0].value_kind == C1_VALUE_NUMBER);
    CHECK(r.cells[0].deep_scalar && !r.cells[0].entry_parameter);
    double number; memcpy(&number, &r.cells[0].primitive_bits, sizeof(number)); CHECK(number == 42);
    const char *ops[] = {"(ldt 2)", "(ldf 2)", "(ldn 2)"};
    for (int i = 0; i < 3; i++) {
        char code[128]; snprintf(code, sizeof(code), "%s (clo 1 0) (ret 1)", ops[i]);
        r = c1_analyze(c1_asm(code, "(ldu 0 0 2) (ret 0)"), NULL);
        CHECK(r.status == C1_STABLE_BINDING && r.cells[0].deep_scalar);
        CHECK(r.cells[0].value_kind == (i == 2 ? C1_VALUE_NIL : C1_VALUE_BOOLEAN));
    }
    /* Same-value write after CLO is still a write to the shared cell. */
    r = c1_analyze(c1_asm("(ldi 2 42) (clo 1 0) (ldi 2 42) (ret 1)", "(ldu 0 0 2) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED);
    r = c1_analyze(c1_asm("(clo 1 0) (ldi 0 42) (ret 1)", "(ldu 0 0 0) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED);
    r = c1_analyze(c1_asm("(movn 2 0) (clo 1 0) (ret 1)", "(ldu 0 0 2) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED);
    r = c1_analyze(c1_asm("(clo 0 0) (ret 0)", "(ldu 0 0 0) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED);
    r = c1_analyze(c1_asm("(clo 1 0) (ldi 1 7) (ret 1)", "(ldu 0 0 0) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED); /* RETURN no longer returns the closure */
    r = c1_analyze(c1_asm("(ret 0) (clo 1 0) (ret 1)", "(ldu 0 0 0) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED); /* earlier terminal / dead trailing code */
    /* Duplicate uses count once; an unused parent literal is not captured. */
    r = c1_analyze(c1_asm("(ldi 2 7) (clo 1 0) (ret 1)", "(ldu 0 0 0) (ldu 1 0 0) (ret 1)"), NULL);
    CHECK(r.status == C1_STABLE_BINDING && r.cell_count == 1 && r.use_count == 2);
    /* Later child write must clear an earlier collected positive cell. */
    r = c1_analyze(c1_asm("(clo 1 0) (ret 1)", "(ldu 0 0 0) (setu 0 0 0) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED);
    /* Literal folding is explicitly distinct from the non-vacuous proof. */
    r = c1_analyze(c1_source("(fn [] (fn [] 42))"), NULL);
    CHECK(r.status == C1_DECLINED);
}
static void c1_review_regressions(void) {
    BenderCaptureResult r;
    r = c1_analyze(c1_asm("(noop) (clo 1 0) (ret 1)", "(ldu 0 0 1) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_ALIAS);
    r = c1_analyze(c1_asm("(ldi 2 7) (clo 1 0) (ret 1)", "(ldu 0 0 1) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_ALIAS);
    r = c1_analyze(c1_asm("(clo 1 0) (ret 1)", "(ldu 0 0 0) (ret 1)"), NULL);
    CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_RETURN);
    r = c1_analyze(c1_asm("(ldi 2 42) (clo 1 0) (ldi 2 42) (ret 1)", "(ldu 0 0 2) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_WRITE);
    r = c1_analyze(c1_asm("(movn 2 0) (clo 1 0) (ret 1)", "(ldu 0 0 2) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_ALIAS);
    r = c1_analyze(c1_asm("(jmp 1) (clo 1 0) (ret 1)", "(ldu 0 0 0) (ret 0)"), NULL);
    CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_SHAPE);
    r = c1_analyze(c1_source("(fn [] 42)"), NULL);
    CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_NO_CAPTURE);
    BenderFunction *f = c1_asm("(ldi 2 42) (clo 1 0) (ret 1)", "(ldu 0 0 2) (ret 0)");
    uint32_t *old = f->def->closure_bitset;
    int32_t flags = f->def->flags;
    uint32_t *map = bender_malloc(sizeof(uint32_t)); CHECK(map);
    f->def->closure_bitset = map; f->def->flags |= BENDER_FUNCDEF_FLAG_HASCLOBITSET;
    *map = 0;
    r = c1_analyze(f, NULL); CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_ENV);
    *map = UINT32_C(1) << 2;
    r = c1_analyze(f, NULL); CHECK(r.status == C1_STABLE_BINDING);
    f->def->closure_bitset = old; f->def->flags = flags; bender_free(map);
    /* All following structures are valid assembler output; exact pool payload
     * substitution is trusted analysis-only and never executed or folded. */
    const uint64_t patterns[] = {UINT64_C(0), UINT64_C(0x8000000000000000), UINT64_C(0x7ff8000000000123)};
    for (int i = 0; i < 5; i++) {
        f = c1_source("(asm '{:arity 1 :constants [0.5] :defs [{:arity 0 :environments [-1] "
                      ":bytecode [(ldu 0 0 2) (ret 0)]}] :bytecode [(ldc 2 0) (clo 1 0) (ret 1)]})");
        if (i < 3) {
            double number; memcpy(&number, patterns + i, sizeof(number));
            f->def->constants[0] = bender_wrap_number(number);
        } else f->def->constants[0] = i == 3 ? bender_wrap_true() : bender_wrap_nil();
        r = c1_analyze(f, NULL); CHECK(r.status == C1_STABLE_BINDING);
        CHECK(r.cells[0].value_kind == (i < 3 ? C1_VALUE_NUMBER : i == 3 ? C1_VALUE_BOOLEAN : C1_VALUE_NIL));
        CHECK(r.cells[0].primitive_bits == (i < 3 ? patterns[i] : i == 3 ? 1 : 0));
    }
    f = c1_source(c1_asm_parent);
    static BenderNativeCode native;
    f->def->defs[0]->native_verified = &native;
    r = c1_analyze(f, NULL); CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_CONTEXT);
    f->def->defs[0]->native_verified = NULL;
    f->def->native_verified = &native;
    r = c1_analyze(f, NULL); CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_CONTEXT);
    f->def->native_verified = NULL;
    /* Oversized memory-valid metadata is rejected before verifier or walks.
     * Call the analyzer directly: the snapshot helper intentionally has small
     * real-content bounds. Restore metadata before any GC or execution. */
    int32_t saved = f->def->slotcount;
    f->def->slotcount = 257;
    bender_capture_analyze(f, NULL, &r); CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_LIMIT);
    f->def->slotcount = saved;
    saved = f->def->bytecode_length; f->def->bytecode_length = 1025;
    bender_capture_analyze(f, NULL, &r); CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_LIMIT);
    f->def->bytecode_length = saved;
}
static void c1_negative_sources(void) {
    c1_decline("(fn [a] (var x a) (def f (fn [] x)) (set x a) f)");
    c1_decline("(fn [a p] (var x a) (def f (fn [] x)) (if p (set x 1)) f)");
    c1_decline("(fn [a n] (var f nil) (var remaining n) (while (> remaining 0) (set f (fn [] a)) (-- remaining)) f)");
    c1_decline("(fn [a] (var x a) [(fn [] x) (fn [y] (set x y))])");
    c1_decline("(fn [a] (var x a) (fn [] (set x 1) x))");
    c1_decline("(fn [a] (print a) (fn [] a))");
    c1_decline("(fn [a] (fn [] (print a) a))");
    c1_decline("(fn [a] (yield a) (fn [] a))");
    c1_decline("(fn [a] (debug/stack (fiber/current)) (fn [] a))");
    c1_decline("(fn [a] (fiber/setenv (fiber/current) @{}) (fn [] a))");
    c1_decline("(fn [a] (fn [] (fn [] a)))");
}
static void c1_used_cell_boundaries(void) {
    for (int count = 8; count <= 9; count++) {
        char code[1024] = {0}, text[1800];
        size_t at = 0;
        for (int i = 0; i < count; i++) {
            int n = snprintf(code + at, sizeof(code) - at, "(ldu 0 0 %d) ", i);
            CHECK(n > 0 && (size_t)n < sizeof(code) - at); at += (size_t)n;
        }
        int n = snprintf(text, sizeof(text),
            "(asm '{:arity %d :defs [{:arity 0 :environments [-1] :bytecode [%s (ret 0)]}] "
            ":bytecode [(clo %d 0) (ret %d)]})", count, code, count, count);
        CHECK(n > 0 && (size_t)n < sizeof(text));
        BenderCaptureResult r = c1_analyze(c1_source(text), NULL);
        CHECK(count == 8 ? (r.status == C1_STABLE_BINDING && r.cell_count == 8) :
                          (r.status == C1_DECLINED && r.reason == C1_REASON_LIMIT));
    }
}
static void c1_limits_and_context(void) {
    BenderFunction *f = c1_source(c1_asm_parent);
    BenderCaptureResult base = c1_analyze(f, NULL), r;
    CHECK(base.status == C1_STABLE_BINDING);
    BenderCaptureLimits cap = {base.scanned_words, 256, 1, base.work, base.accounted_bytes};
    r = c1_analyze(f, &cap); CHECK(r.status == C1_STABLE_BINDING);
    cap.max_work--; r = c1_analyze(f, &cap); CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_LIMIT);
    cap.max_work = base.work; cap.max_bytes--; r = c1_analyze(f, &cap); CHECK(r.status == C1_DECLINED);
    cap.max_bytes = base.accounted_bytes; cap.max_words--; r = c1_analyze(f, &cap); CHECK(r.status == C1_DECLINED);
    cap.max_words = base.scanned_words; cap.max_cells = 0; r = c1_analyze(f, &cap); CHECK(r.status == C1_DECLINED);
    cap.max_cells = 1; cap.max_slots = f->def->slotcount > f->def->defs[0]->slotcount ?
        f->def->slotcount : f->def->defs[0]->slotcount;
    r = c1_analyze(f, &cap); CHECK(r.status == C1_STABLE_BINDING);
    cap.max_slots--; r = c1_analyze(f, &cap); CHECK(r.status == C1_DECLINED);
    BenderFuncDef *d = f->def, *child = d->defs[0];
    static BenderNativeCode sentinel;
    d->native_code = &sentinel; r = c1_analyze(f, NULL); CHECK(r.status == C1_DECLINED); d->native_code = NULL;
    d->defs[0] = d; r = c1_analyze(f, NULL); CHECK(r.status == C1_DECLINED); d->defs[0] = child;
    /* Valid storage, trusted graph cycle: analysis only; restored before GC. */
    int32_t env = child->environments[0]; child->environments[0] = 0;
    r = c1_analyze(f, NULL); CHECK(r.status == C1_DECLINED && r.reason == C1_REASON_ENV); child->environments[0] = env;
    bender_collect(); r = c1_analyze(f, NULL); CHECK(r.status == C1_STABLE_BINDING);
}
int main(void) {
    CHECK(!bender_init());
    c1_env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(c1_env));
    c1_positive(); c1_literals_and_writes(); c1_negative_sources();
    c1_used_cell_boundaries(); c1_limits_and_context(); c1_review_regressions();
    bender_deinit();
    printf("AI-authored C1 capture diagnostic checks=%lld passed\n", (long long)c1_checks);
    return 0;
}
