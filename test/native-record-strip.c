/* AI-authored C6 differential gate. Include the emitted image to verify
 * the exact strip entries, independently of the boxed executor ladder. */
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include "quantum_auto.h"
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include NATIVE_EXECUTOR_C

#if defined(__aarch64__) && (defined(__clang__) || defined(__GNUC__)) && \
    !defined(__NVCOMPILER) && !defined(__INTEL_COMPILER) && !defined(__INTEL_LLVM_COMPILER) && \
    defined(BENDER_NANBOX_64) && FLT_EVAL_METHOD == 0 && !defined(BENDER_NO_INTERPRETER_INTERRUPT)
#define RECORD_STRIP_SUPPORTED 1
static BenderFunction *lookup(BenderTable *env, const char *name) {
    Bender out;
    assert(bender_resolve(env, bender_csymbol(name), &out));
    return bender_unwrap_function(out);
}

static Bender make(BenderTable *env, const char *name) {
    Bender out;
    assert(bender_pcall(lookup(env, name), 0, NULL, &out, NULL) == BENDER_SIGNAL_OK);
    bender_gcroot(out);
    return out;
}

static void equal_value(Bender actual, Bender expected) {
    assert(bender_type(actual) == bender_type(expected));
    if (bender_checktype(expected, BENDER_NUMBER)) {
        if (actual.u64 != expected.u64)
            fprintf(stderr, "native number %016" PRIx64 " differs from VM number %016" PRIx64 "\n",
                    actual.u64, expected.u64);
        assert(actual.u64 == expected.u64);
    } else {
        assert(bender_equals(actual, expected));
    }
}

static Bender check_pair(BenderTable *env, const char *name, const BenderNativeCode *code,
                         int argc, const Bender *vm_args, const Bender *native_args,
                         int budget, BenderSignal wanted, int resume_at) {
    BenderFunction *fn = lookup(env, name);
    BenderFiber *vm = bender_fiber(fn, 64, argc, vm_args);
    bender_gcroot(bender_wrap_fiber(vm));
    BenderFiber *native = bender_fiber(fn, 64, argc, native_args);
    bender_gcroot(bender_wrap_fiber(native));

    Bender actual = bender_wrap_nil();
    for (int turn = 0; turn < (resume_at ? 2 : 1); ++turn) {
        Bender expected;
        fn->def->native_code = NULL;
        bender_vm.quantum = budget != 0;
        bender_vm.quantum_inherit = turn ? 128 : budget;
        BenderSignal signal = bender_continue(vm, bender_wrap_nil(), &expected);
        if (signal != wanted)
            fprintf(stderr, "%s VM turn %d: expected signal %d, got %d\n", name, turn, wanted, signal);
        assert(signal == wanted);
        int remaining = bender_vm.quantum_remaining;

        assert(bender_native_register(fn, code));
        bender_vm.quantum = budget != 0;
        bender_vm.quantum_inherit = turn ? 128 : budget;
        assert(bender_continue(native, bender_wrap_nil(), &actual) == wanted);
        assert(bender_vm.quantum_remaining == remaining);
        if (wanted != BENDER_SIGNAL_OK) {
            assert(bender_fiber_frame(native)->pc == bender_fiber_frame(vm)->pc);
            assert(bender_fiber_frame(vm)->pc >= fn->def->bytecode);
            if (wanted == BENDER_SIGNAL_INTERRUPT)
                assert((int)(*bender_fiber_frame(vm)->pc & 0x7F) == resume_at);
        }
        equal_value(actual, expected);
        if (wanted == BENDER_SIGNAL_INTERRUPT) bender_collect();
        wanted = BENDER_SIGNAL_OK;
    }
    fn->def->native_code = NULL;
    bender_vm.quantum = bender_vm.quantum_inherit = 0;
    bender_gcunroot(bender_wrap_fiber(native));
    bender_gcunroot(bender_wrap_fiber(vm));
    return actual;
}

static void field_value(Bender actual, Bender expected, const char *field) {
    Bender key = bender_ckeywordv(field);
    equal_value(bender_get(actual, key), bender_get(expected, key));
}

#include "native-record-store-gc.inc"
#include "native-record-tail-pc.inc"

static void poll_cases(BenderTable *env) {
    Bender a = make(env, "make-numeric"), b = make(env, "make-numeric");
    Bender one[] = {a, bender_wrap_integer(2)};
    unsigned long interrupts = ONE_PROBE[2];
    check_pair(env, "one-call", &ONE_CODE, 2, one, one, 2, BENDER_SIGNAL_INTERRUPT, JOP_JUMP);
    assert(ONE_PROBE[2] == interrupts + 1);

    Bender vm[] = {a, a, bender_wrap_integer(3)};
    Bender native[] = {b, b, vm[2]};
    interrupts = TWO_PROBE[2];
    check_pair(env, "two-calls", &TWO_CODE, 3, vm, native, 3, BENDER_SIGNAL_INTERRUPT, JOP_JUMP);
    assert(TWO_PROBE[2] == interrupts + 1);
    field_value(b, a, "real");
    assert(bender_unwrap_number(bender_get(b, bender_ckeywordv("real"))) == 3.0);

    Bender vm_array = bender_wrap_array(bender_array_n(&b, 1));
    bender_gcroot(vm_array);
    Bender native_array = bender_wrap_array(bender_array_n(&b, 1));
    bender_gcroot(native_array);
    bender_gcunroot(b);
    Bender vm_retained[] = {vm_array, a, bender_wrap_integer(1)};
    Bender native_retained[] = {native_array, a, bender_wrap_integer(1)};
    interrupts = RETAINED_PROBE[2];
    /* Both arrays drop b before the latch. At collection the parked
     * fibers' published record slots are its remaining roots. */
    check_pair(env, "retained", &RETAINED_CODE, 3, vm_retained, native_retained, 3, BENDER_SIGNAL_INTERRUPT, JOP_JUMP);
    assert(RETAINED_PROBE[2] == interrupts + 1);

    /* Budget 2 cannot reserve both calls. The first call and record store
     * run once, then the second body CALL_K interrupts at its original PC. */
    Bender body_a = make(env, "make-numeric"), body_b = make(env, "make-numeric");
    Bender vm_body[] = {body_a, body_a, bender_wrap_integer(1)};
    Bender native_body[] = {body_b, body_b, vm_body[2]};
    unsigned long refused = TWO_PROBE[0];
    Bender result = check_pair(env, "two-calls", &TWO_CODE, 3, vm_body, native_body,
                               2, BENDER_SIGNAL_INTERRUPT, JOP_CALL_K);
    assert(TWO_PROBE[0] > refused);
    equal_value(result, bender_wrap_integer(1));
    field_value(body_b, body_a, "real");
}

static void mixed_exit_case(BenderTable *env) {
    Bender initial = make(env, "make-numeric"), selected = make(env, "make-numeric");
    Bender key = bender_ckeywordv("real");
    bender_put(initial, key, bender_wrap_integer(17));
    bender_put(selected, key, bender_wrap_integer(42));
    Bender array = bender_wrap_array(bender_array_n(&selected, 1));
    bender_gcroot(array);
    Bender args[] = {array, initial, bender_wrap_true(), bender_wrap_true(), bender_wrap_true()};
    Bender result = check_pair(env, "mixed-exit", &MIXED_EXIT_CODE, 5, args, args, 16, BENDER_SIGNAL_OK, 0);
    equal_value(result, bender_wrap_integer(42));
}

static void shape_cases(BenderTable *env) {
    Bender first = make(env, "make-numeric"), third = make(env, "make-same");
    Bender second = bender_wrap_table(bender_table(1));
    bender_gcroot(second);
    bender_put(second, bender_ckeywordv("real"), bender_wrap_integer(7));
    Bender elements[] = {first, second, third};
    Bender array = bender_wrap_array(bender_array_n(elements, 3));
    bender_gcroot(array);
    Bender args[] = {array, bender_wrap_integer(3)};
    unsigned long exits = ARRAY_PROBE[1];
    check_pair(env, "from-array", &ARRAY_CODE, 2, args, args, 0, BENDER_SIGNAL_OK, 0);
    assert(ARRAY_PROBE[1] > exits);

    Bender other = make(env, "make-other");
    Bender wrong[] = {other, bender_wrap_integer(1)};
    unsigned long refused = ONE_PROBE[0];
    check_pair(env, "one-call", &ONE_CODE, 2, wrong, wrong, 0, BENDER_SIGNAL_OK, 0);
    assert(ONE_PROBE[0] > refused);

    /* Same module and type name as the bound Numeric, but :real is now at
     * offset 8. Defining it at runtime keeps it out of the static table. */
    static const uint8_t changed_source[] = "((record/define \"Numeric\" '[padding :f64 real :f64]) 17 73)";
    Bender changed;
    assert(!bender_dobytes(env, changed_source, sizeof changed_source - 1, "<changed-layout>", &changed));
    bender_gcroot(changed);
    assert(bender_record_guard(bender_unwrap_abstract(changed)) !=
           bender_record_guard(bender_unwrap_abstract(first)));
    Bender changed_args[] = {changed, wrong[1]};
    refused = ONE_PROBE[0];
    Bender result = check_pair(env, "one-call", &ONE_CODE, 2, changed_args, changed_args, 0, BENDER_SIGNAL_OK, 0);
    equal_value(result, bender_wrap_integer(73));
    assert(ONE_PROBE[0] > refused);

    /* Simulate a key different from the one resolved at image init. The
     * caller still has a valid record and runs the original boxed lookup. */
    Bender bound = REAL_KEY;
    REAL_KEY = bender_ckeywordv("other");
    Bender valid[] = {first, wrong[1]};
    refused = ONE_PROBE[0];
    check_pair(env, "one-call", &ONE_CODE, 2, valid, valid, 0, BENDER_SIGNAL_OK, 0);
    assert(ONE_PROBE[0] > refused);
    REAL_KEY = bound;

    bender_put(array, bender_wrap_integer(1), other);
    exits = ARRAY_PROBE[1];
    check_pair(env, "from-array", &ARRAY_CODE, 2, args, args, 16, BENDER_SIGNAL_ERROR, 0);
    assert(ARRAY_PROBE[1] > exits);
}

static void fpcr_case(BenderTable *env) {
    Bender args[] = {make(env, "make-same"), bender_wrap_integer(1)};
    int original_round = fegetround();
    assert(original_round != -1 && fesetround(FE_UPWARD) == 0);
    unsigned long refused = ONE_PROBE[0], exits = ONE_PROBE[1];
    Bender result = check_pair(env, "one-call", &ONE_CODE, 2, args, args, 0, BENDER_SIGNAL_OK, 0);
    assert(fesetround(original_round) == 0);
    equal_value(result, bender_wrap_integer(8));
    assert(ONE_PROBE[0] > refused && ONE_PROBE[1] == exits);
}

static void number_cases(BenderTable *env) {
    Bender a = make(env, "make-numeric"), b = make(env, "make-numeric");
    Bender one[] = {a, bender_wrap_integer(1)};
    const uint64_t bits[] = {UINT64_C(0x8000000000000000), UINT64_C(0x7ff0000000000022),
                             UINT64_C(0xfff8000000000022), UINT64_C(0x7ff8800000000022)};
    for (size_t i = 0; i < sizeof bits / sizeof *bits; ++i) {
        /* The fixture declares real first at byte offset zero. Use a raw
         * payload so the box/store API cannot canonicalize it beforehand. */
        memcpy(bender_unwrap_abstract(a), &bits[i], sizeof bits[i]);
        unsigned long exits = ONE_PROBE[1];
        check_pair(env, "one-call", &ONE_CODE, 2, one, one, 0, BENDER_SIGNAL_OK, 0);
        assert(ONE_PROBE[1] > exits);
    }
    bender_put(a, bender_ckeywordv("real"), bender_wrap_integer(0));

    const double inputs[] = {-0.0, 0x1.000001p0, 0x1.0000010000001p0, -0x1.ffffffp127,
                             0x1.fffffe8p127, 0x1.ffffffp127, -0x1.fffffe8p127, INFINITY, NAN};
    Bender vm[] = {a, bender_wrap_nil(), one[1]}, native[] = {b, bender_wrap_nil(), one[1]};
    for (size_t i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
        vm[1] = native[1] = bender_wrap_number(inputs[i]);
        check_pair(env, "rounded", &ROUND_CODE, 3, vm, native, 0, BENDER_SIGNAL_OK, 0);
        field_value(b, a, "reduced");
    }
    vm[1] = native[1] = bender_wrap_integer(255);
    check_pair(env, "narrow-write", &NARROW_CODE, 3, vm, native, 0, BENDER_SIGNAL_OK, 0);
    for (int i = 0; i < 3; ++i) {
        const double rejected[] = {-1, 256, 0.5};
        vm[1] = native[1] = bender_wrap_number(rejected[i]);
        check_pair(env, "narrow-write", &NARROW_CODE, 3, vm, native, 16, BENDER_SIGNAL_ERROR, 0);
        field_value(b, a, "real");
        field_value(b, a, "small");
        assert(bender_unwrap_number(bender_get(b, bender_ckeywordv("small"))) == 255);
    }
    assert(bender_unwrap_number(bender_get(b, bender_ckeywordv("real"))) == 4);

    const char *names[] = {"wide-read", "unsigned-read"};
    const char *fields[] = {"wide", "unsigned"};
    const BenderNativeCode *codes[] = {&WIDE_CODE, &UNSIGNED_CODE};
#ifdef BENDER_INT_TYPES
    unsigned long *probes[] = {WIDE_PROBE, UNSIGNED_PROBE};
#endif
    for (int i = 0; i < 2; ++i) {
        bender_put(a, bender_ckeywordv(fields[i]), bender_wrap_number(0x1p53));
        check_pair(env, names[i], codes[i], 2, one, one, 0, BENDER_SIGNAL_OK, 0);
#ifdef BENDER_INT_TYPES
        int64_t wide = INT64_C(9007199254740993);
        Bender value = i ? bender_wrap_u64((uint64_t)wide) : bender_wrap_s64(-wide);
        bender_put(a, bender_ckeywordv(fields[i]), value);
        unsigned long exits = probes[i][1];
        check_pair(env, names[i], codes[i], 2, one, one, 16, BENDER_SIGNAL_ERROR, 0);
        assert(probes[i][1] > exits);
#endif
    }
}
#endif

int main(int argc, char **argv) {
    assert(argc == 2);
#ifdef RECORD_STRIP_SUPPORTED
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    FILE *fp = fopen(argv[1], "rb");
    assert(fp);
    uint8_t text[8192];
    size_t n = fread(text, 1, sizeof text, fp);
    assert(feof(fp) && !ferror(fp));
    fclose(fp);
    nxr_bind_all();
    assert(!bender_dobytes(env, text, (int32_t)n, argv[1], NULL));
    poll_cases(env);
    mixed_exit_case(env);
    shape_cases(env);
    fpcr_case(env);
    number_cases(env);
    record_store_gc_cases(env);
    tail_pc_cases(env);
    bender_deinit();
    puts("record strip: VM parity, guard misses, cold exits, and body/latch interrupts passed");
#else
    (void)argv;
    puts("record strip: runtime execution skipped (requires arm64 nanbox GCC/Clang with interrupt polls)");
#endif
    return 0;
}
