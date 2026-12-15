/* AI-authored light-frame GC differential against the same bytecode in the VM. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>

#include NATIVE_EXECUTOR_C

#ifndef BENDER_NO_INTERPRETER_INTERRUPT
typedef enum { VM, XEP, IEP } Entry;

typedef struct {
    const char *name;
    const BenderNativeCode *code;
    Bender (*inline_body)(NfCtx *, BenderFuncDef *);
    int checkpoint, argc, pending;
    double record_at_gc, result;
} TestCase;

static struct {
    const TestCase *test;
    Entry entry;
    BenderFiber *fiber;
    BenderFunction *fn, *leaf;
    Bender record, key, value;
    BenderArray *array;
    int expected_pc, budget;
    int collections, first_after, exits_before, inline_entries;
} witness;

static BenderFunction *lookup(Bender bindings, const char *name) {
    Bender value = bender_get(bindings, bender_ckeywordv(name));
    assert(bender_checktype(value, BENDER_FUNCTION));
    return bender_unwrap_function(value);
}

static Bender load_fixture(BenderTable *env, const char *name) {
    /* Compile one unit like callgraph does. Separate REPL forms would load
     * known callees from constants instead of the unit thunk's upvalues. */
    FILE *file = fopen(name, "rb");
    assert(file);
    BenderParser parser;
    bender_parser_init(&parser);
    BenderArray *forms = bender_array(16);
    bender_gcroot(bender_wrap_array(forms));
    bender_array_push(forms, bender_csymbolv("do"));
    int c;
    while ((c = fgetc(file)) != EOF) {
        bender_parser_consume(&parser, (uint8_t)c);
        assert(bender_parser_status(&parser) != BENDER_PARSE_ERROR);
        while (bender_parser_has_more(&parser)) bender_array_push(forms, bender_parser_produce(&parser));
    }
    assert(!ferror(file));
    fclose(file);
    bender_parser_eof(&parser);
    assert(bender_parser_status(&parser) != BENDER_PARSE_ERROR);
    while (bender_parser_has_more(&parser)) bender_array_push(forms, bender_parser_produce(&parser));
    bender_parser_deinit(&parser);
    Bender input = bender_wrap_tuple(bender_tuple_n(forms->data, forms->count));
    bender_gcroot(input);
    BenderCompileResult compiled = bender_compile(input, env, bender_cstring(name));
    assert(compiled.status == BENDER_COMPILE_OK);
    Bender bindings;
    assert(bender_pcall(bender_thunk(compiled.funcdef), 0, NULL, &bindings, NULL) == BENDER_SIGNAL_OK);
    bender_gcroot(bindings);
    bender_gcunroot(input);
    bender_gcunroot(bender_wrap_array(forms));
    return bindings;
}

static double real_field(void) {
    Bender value;
    assert(bender_record_native_get(witness.record, witness.key, &value));
    return bender_unwrap_number(value);
}

static int observe_collection(void *data, size_t size) {
    (void)data;
    (void)size;
    if (!witness.fiber) return 0;
    BenderFiber *fiber = bender_vm.fiber;
    assert(fiber == witness.fiber);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    const int call = witness.test->checkpoint == JOP_CALL_1;
    const int push = witness.test->checkpoint == JOP_PUSH_2;
    assert(frame->func == (call ? witness.leaf : witness.fn));
    /* A plain VM push does not commit its own PC. */
    int saved_pc = call || push ? 0 : witness.expected_pc;
    assert(frame->pc == frame->func->def->bytecode + saved_pc);
    assert(bender_vm.quantum_remaining == witness.budget - call);
    assert(real_field() == witness.test->record_at_gc);
    assert(fiber->stacktop - fiber->stackstart == witness.test->pending);
    for (int32_t i = fiber->stackstart; i < fiber->stacktop; i++) {
        Bender expected = witness.test->code == &PUSH_INTO_CODE && i == fiber->stackstart
            ? witness.record : witness.value;
        assert(bender_equals(fiber->data[i], expected));
    }
    if (witness.array) assert(bender_equals(witness.array->data[0], witness.value));
    witness.collections++;
    return 0;
}

static const BenderAbstractType observer = {
    .name = "test/record-light-gc", .gc = observe_collection,
};

static BenderNativeStep enter(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    const int incoming = (int)(*pc - d->bytecode);
    if (witness.collections && witness.first_after < 0) witness.first_after = incoming;
    BenderNativeStep step;
    if (witness.entry == IEP && incoming == 0) {
        /* Drive the emitted IEP on the actual, already-installed frame
         * without introducing a VM call-entry collection before the test. */
        NfCtx cx;
        assert(bender_native_frame_enter(&cx, f, BENDER_NATIVE_FRAME_VERSION, sizeof(cx)));
        witness.inline_entries++;
        (void)witness.test->inline_body(&cx, d);
        assert(cx.status && cx.exitpc);
        if (witness.test->checkpoint != JOP_PUSH_2)
            assert(cx.exitpc == bender_fiber_frame(f)->pc);
        *pc = cx.exitpc;
        step = cx.status == NF_UNWIND_VM ? BENDER_NATIVE_VM : BENDER_NATIVE_INTERRUPT;
    } else {
        step = witness.test->code->execute(f, d, pc);
    }
    if (step == BENDER_NATIVE_VM && *pc == d->bytecode + witness.expected_pc &&
            !witness.collections) {
        /* The VM hasn't stepped yet. Neither the store nor an earlier push
         * can have mutated the state handed back at the checkpoint. */
        assert(bender_fiber_frame(f)->pc ==
               (witness.test->checkpoint == JOP_PUSH_2 ? d->bytecode : *pc));
        assert(real_field() == 0);
        assert(f->stacktop == f->stackstart);
        if (witness.array) assert(bender_unwrap_number(witness.array->data[0]) == 0);
        assert(bender_vm.quantum_remaining == witness.budget);
        witness.exits_before++;
    }
    return step;
}

static Bender run(Bender bindings, const TestCase *test, Entry entry, int pressure,
                  int reject, BenderNativeCode *descriptor) {
    BenderFunction *fn = lookup(bindings, test->name);
    fn->def->native_code = NULL;
    Bender record;
    assert(bender_pcall(lookup(bindings, "make-record"), 0, NULL, &record, NULL) == BENDER_SIGNAL_OK);
    bender_gcroot(record);
    Bender value = bender_wrap_integer(reject ? -1 : 7);
    Bender args[] = {record, value, value};
    if (test->code == &GENERIC_CODE) args[1] = bender_ckeywordv(reject ? "small" : "real");
    BenderArray *array = NULL;
    if (test->code == &INDEX_CODE) {
        Bender zero = bender_wrap_integer(0);
        array = bender_array_n(&zero, 1);
        args[1] = bender_wrap_array(array);
    }
    BenderFiber *fiber = bender_fiber(fn, 64, test->argc, args);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));
    bender_collect();
    const BenderFuncDef *def = fn->def;
    int pc = 0;
    while (pc < def->bytecode_length && (def->bytecode[pc] & 0x7Fu) != (uint32_t)test->checkpoint) pc++;
    assert(pc < def->bytecode_length);

    witness.test = test;
    witness.entry = entry;
    witness.fiber = fiber;
    witness.fn = fn;
    witness.leaf = lookup(bindings, "next-field-value");
    witness.record = record;
    witness.key = bender_ckeywordv("real");
    witness.array = array;
    witness.value = value;
    witness.expected_pc = pc;
    /* The final record read trips; the earlier Bender call and its own
     * record read (CALL case only) each spend one poll first. */
    witness.budget = test->checkpoint == JOP_CALL_1 || test->code == &PUSH_INTO_CODE ? 3 : 1;
    witness.collections = witness.exits_before = witness.inline_entries = 0;
    witness.first_after = -1;
    witness.leaf->def->native_code = NULL;
    BenderFunction *sst = lookup(bindings, "sst-store");
    if (entry != VM) {
        assert(bender_native_register(witness.leaf, &LEAF_CODE));
        if (test->code == &PUSH_INTO_CODE) assert(bender_native_register(sst, &SST_CODE));
        assert(test->code->frame_contract & BENDER_NATIVE_LIGHT_FRAME);
        if (test->checkpoint == JOP_PUSH_2)
            assert(test->code->frame_contract & BENDER_NATIVE_DEFER_PC);
        *descriptor = *test->code;
        descriptor->execute = enter;
        if (!bender_native_register(fn, descriptor)) {
            fprintf(stderr, "%s: light descriptor did not match the live bytecode\n", test->name);
            abort();
        }
    }
    if (pressure) {
        (void)bender_abstract(&observer, 1);
        size_t limit = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
        assert(bender_vm.next_collection < limit);
        bender_gcpressure(limit - bender_vm.next_collection);
    }

    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = witness.budget;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) ==
        (reject ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_INTERRUPT));
    if (witness.collections != (pressure && !reject))
        fprintf(stderr, "%s (%s): saw %d collections before exit, expected %d\n",
                test->name, entry == VM ? "VM" : entry == XEP ? "XEP" : "IEP",
                witness.collections, pressure && !reject);
    assert(witness.collections == (pressure && !reject));
    assert(witness.inline_entries == (entry == IEP));
    assert(witness.exits_before == (pressure && entry != VM));
    if (pressure && !reject && entry != VM) assert(witness.first_after == pc + 1);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    assert(frame->func == fn);
    witness.fiber = NULL;
    if (reject) {
        assert(frame->pc == def->bytecode + pc);
        assert(bender_vm.quantum_remaining == witness.budget);
        assert(bender_unwrap_number(bender_get(record, args[1])) == 0);
    } else {
        assert((*frame->pc & 0x7Fu) == JOP_CALL_K && bender_vm.quantum_remaining == 0);
        bender_vm.quantum_inherit = 8;
        assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
        assert(bender_unwrap_number(out) == test->result);
    }
    fn->def->native_code = NULL;
    witness.leaf->def->native_code = NULL;
    sst->def->native_code = NULL;
    bender_vm.quantum = bender_vm.quantum_inherit = 0;
    bender_gcunroot(bender_wrap_fiber(fiber));
    bender_gcunroot(record);
    return out;
}

static void compare(Bender bindings, const TestCase *test, int pressure, int reject) {
    /* Each registered descriptor and its metadata remain immutable/live. */
    static BenderNativeCode descriptors[32];
    static size_t used;
    Bender expected = run(bindings, test, VM, pressure, reject, NULL);
    bender_gcroot(expected);
    for (Entry mode = XEP; mode <= IEP; mode++) {
        assert(used < sizeof descriptors / sizeof *descriptors);
        Bender actual = run(bindings, test, mode, pressure, reject, &descriptors[used++]);
        assert(bender_equals(actual, expected));
    }
    bender_gcunroot(expected);
}
#endif

int main(int argc, char **argv) {
    assert(argc == 2);
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    (void)argv;
    puts("record light GC: skipped (requires interrupt polls)");
#else
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    nxr_bind_all();
    Bender bindings = load_fixture(env, argv[1]);

    const TestCase cases[] = {
        {"sst-store", &SST_CODE, SST_IEP, JOP_PUT, 2, 0, 7, 7},
        {"generic-store", &GENERIC_CODE, GENERIC_IEP, JOP_PUT, 3, 0, 7, 7},
        {"push-before-store", &PUSH_CODE, PUSH_IEP, JOP_PUSH_2, 2, 2, 0, 9},
        {"index-before-store", &INDEX_CODE, INDEX_IEP, JOP_PUT_INDEX, 3, 0, 0, 7},
        {"call-before-store", &CALL_CODE, CALL_IEP, JOP_CALL_1, 1, 0, 0, 3},
        {"call-into-store", &INTO_CODE, INTO_IEP, JOP_CALL_1, 1, 0, 0, 4},
        {"push-into-store", &PUSH_INTO_CODE, PUSH_INTO_IEP, JOP_PUSH_2, 2, 2, 0, 14},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) compare(bindings, &cases[i], 1, 0);
    compare(bindings, &cases[1], 1, 1);
    compare(bindings, &cases[0], 0, 0);
    compare(bindings, &cases[1], 0, 0);
    compare(bindings, &cases[4], 0, 0);
    bender_deinit();
    puts("record light GC: VM, inline entry and resume agree at the original checkpoints");
#endif
}
