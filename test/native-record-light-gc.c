/* AI-authored light-frame GC differential against the same bytecode in the VM. */
#include "state.h"
#include "fiber.h"
#include <bender-native-frame.h>
#include <assert.h>
#include <stdio.h>

static void (*record_light_iep_probe)(NfCtx *, BenderFuncDef *);
#include NATIVE_EXECUTOR_C

#ifndef BENDER_NO_INTERPRETER_INTERRUPT
typedef enum { VM, XEP, IEP } Entry;

typedef struct {
    const char *name;
    const BenderNativeCode *code;
    Bender (*inline_body)(NfCtx *, BenderFuncDef *);
    int checkpoint, argc, pending;
    double record_at_gc, result;
    int tight_capacity;
} TestCase;

enum { FILLED_COUNT = 3 };

static struct {
    const TestCase *test;
    Entry entry;
    BenderFiber *fiber;
    BenderFunction *fn, *leaf;
    Bender record, key, value;
    BenderArray *array;
    int expected_pc, saved_pc, len_pc, budget;
    int boundary_pc, len_boundary_pc, len_exits;
    int collections, first_after, exits_before, inline_entries;
    int initial_capacity, capacity_at_gc;
    size_t major_limit;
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

static void check_mkarr_items(const Bender *items) {
    for (int i = 0; i < 8; i++) {
        double expected = i == 2 ? 0 : bender_unwrap_number(witness.value);
        if (witness.len_pc >= 0 && (i == 3 || i == 6)) expected = 3;
        assert(bender_checktype(items[i], BENDER_NUMBER));
        assert(bender_unwrap_number(items[i]) == expected);
    }
}

static const char *entry_name(Entry entry) {
    return entry == VM ? "VM" : entry == XEP ? "XEP" : "IEP";
}

static int observe_collection(void *data, size_t size) {
    (void)data;
    (void)size;
    if (!witness.fiber) return 0;
    BenderFiber *fiber = bender_vm.fiber;
    assert(fiber == witness.fiber);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    const int call = witness.test->checkpoint == JOP_CALL_1;
    const int mkarr = witness.test->checkpoint == JOP_MAKE_ARRAY;
    const int filled = witness.test->code == &FILLED_CODE;
    assert(frame->func == (call ? witness.leaf : witness.fn));
    int saved_pc = (int)(frame->pc - frame->func->def->bytecode);
    if (saved_pc != witness.saved_pc)
        fprintf(stderr, "%s (%s): collection saved PC %d, expected %d (dispatch PC %d)\n",
                witness.test->name, entry_name(witness.entry), saved_pc, witness.saved_pc,
                witness.expected_pc);
    assert(saved_pc == witness.saved_pc);
    assert(bender_vm.quantum_remaining == witness.budget - call - mkarr - filled);
    assert(real_field() == witness.test->record_at_gc);
    assert(fiber->stacktop - fiber->stackstart == witness.test->pending);
    for (int32_t i = fiber->stackstart; i < fiber->stacktop; i++) {
        Bender expected = witness.test->code == &PUSH_INTO_CODE && i == fiber->stackstart
            ? witness.record : witness.value;
        assert(bender_equals(fiber->data[i], expected));
    }
    if (witness.array) assert(bender_equals(witness.array->data[0], witness.value));
    if (mkarr) {
        uint32_t dst = frame->func->def->bytecode[witness.expected_pc] >> 8;
        Bender value = fiber->data[fiber->frame + dst];
        assert(bender_checktype(value, BENDER_ARRAY));
        BenderArray *items = bender_unwrap_array(value);
        assert(items->count == 8);
        check_mkarr_items(items->data);
    }
    if (filled) {
        /* JOP_CALL has popped the C frame, rooted the result and committed
         * its PC. Only the header-growth case increases stack capacity. */
        uint32_t dst = (frame->func->def->bytecode[witness.expected_pc] >> 8) & 0xFFu;
        Bender value = fiber->data[fiber->frame + dst];
        assert(bender_checktype(value, BENDER_ARRAY));
        BenderArray *items = bender_unwrap_array(value);
        assert(items->count == FILLED_COUNT);
        for (int i = 0; i < FILLED_COUNT; i++) assert(bender_equals(items->data[i], witness.value));
        witness.capacity_at_gc = fiber->capacity;
        int expected = witness.initial_capacity;
        size_t pressure = witness.major_limit;
        if (witness.test->tight_capacity) {
            expected = 2 * (expected + BENDER_FRAME_SIZE);
            pressure += (size_t)(expected - witness.initial_capacity) * sizeof(Bender) - 1;
        }
        assert(witness.capacity_at_gc == expected);
        assert(bender_vm.next_collection == pressure);
    }
    witness.collections++;
    return 0;
}

static const BenderAbstractType observer = {
    .name = "test/record-light-gc", .gc = observe_collection,
};

/* Read the same live fields again after changing each pressure/threshold.
 * Detached fixture fiber: only the pure view reads these synthetic values. */
static void check_live_gc_view(void) {
    NfCtx cx;
    BenderFiber f = {0};
    assert(!bender_native_frame_enter(&cx, &f, BENDER_NATIVE_FRAME_GC_VERSION, sizeof(cx) - 1));
    assert(bender_native_frame_enter(&cx, &f, BENDER_NATIVE_FRAME_VERSION, sizeof(cx)));
    assert(!cx.gc.next_collection);
    assert(bender_native_frame_enter(&cx, &f, BENDER_NATIVE_FRAME_GC_VERSION, sizeof(cx)));
#if BENDER_GC_PRESSURE_ORACLE
    assert(!cx.gc.next_collection); /* keep the legacy probes and their hooks */
    const char *oracle = getenv("BENDER_GC_PRESSURE_ORACLE");
    if (oracle && !strcmp(oracle, "1")) {
        const size_t interval = bender_vm.gc_interval;
        const size_t live = bender_vm.gc_major_live_blocks;
        bender_vm.gc_interval = 0;
        bender_vm.gc_major_live_blocks = 0;
        bender_vm.pressure_epoch_seen = 0;
        assert(nf_checkpoint_due(&cx));
        assert(bender_vm.pressure_epoch_seen); /* legacy "native" safe-point hook ran */
        bender_vm.gc_interval = interval;
        bender_vm.gc_major_live_blocks = live;
    }
#else
    const size_t major_limit = 32 + 1024;
    /* The detached fiber has one live block and no process. Test both
     * sides of the current plain-fiber threshold without calling the
     * predicate under test. AI-authored by OpenAI GPT-6.3 Astra. */
    const size_t scoped_limit = BENDER_PLAIN_FIBER_MINOR_BASE + 8 + BENDER_PLAIN_FIBER_MINOR_SCALE;
    const size_t global_limit = 8 + 2 * 256;
    assert(cx.gc.next_collection == &bender_vm.next_collection);
    const size_t pressure = bender_vm.next_collection;
    const size_t interval = bender_vm.gc_interval;
    const size_t major_blocks = bender_vm.gc_major_live_blocks;
    const size_t minor_threshold = bender_vm.gc_minor_threshold;
    const size_t young = bender_vm.gc_young_bytes;
    const size_t blocks = bender_vm.block_count;

    bender_vm.gc_interval = 32;
    bender_vm.gc_major_live_blocks = 1;
    bender_vm.gc_minor_threshold = 8;
    bender_vm.block_count = 2;
    bender_vm.next_collection = major_limit - 1;
    bender_vm.gc_young_bytes = global_limit - 1;
    f.gc_minor_blocks = 1;
    f.gc_nursery_bytes = scoped_limit - 1;
    assert(!nf_checkpoint_due(&cx));
    assert(!nf_return_checkpoint(&cx));

    ++bender_vm.next_collection;
    assert(nf_checkpoint_due(&cx)); /* 32 + 1024, inclusive */
    ++bender_vm.gc_interval;
    assert(!nf_checkpoint_due(&cx));

    ++f.gc_nursery_bytes;
    assert(nf_checkpoint_due(&cx)); /* Plain-fiber limit, inclusive. */
    ++f.gc_minor_blocks;
    assert(!nf_checkpoint_due(&cx));

    ++bender_vm.gc_young_bytes;
    assert(nf_checkpoint_due(&cx)); /* 8 + 2 * 256, inclusive */
    ++bender_vm.block_count;
    assert(!nf_checkpoint_due(&cx));

    bender_vm.next_collection = pressure;
    bender_vm.gc_interval = interval;
    bender_vm.gc_major_live_blocks = major_blocks;
    bender_vm.gc_minor_threshold = minor_threshold;
    bender_vm.gc_young_bytes = young;
    bender_vm.block_count = blocks;
#endif
}

static BenderNativeStep enter(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    const int incoming = (int)(*pc - d->bytecode);
    if (witness.collections && witness.first_after < 0) witness.first_after = incoming;
    BenderNativeStep step;
    if (witness.entry == IEP && incoming == 0) {
        /* Drive the emitted IEP on the actual, already-installed frame
         * without introducing a VM call-entry collection before the test. */
        NfCtx cx;
        assert(bender_native_frame_enter(&cx, f, BENDER_NATIVE_FRAME_GC_VERSION, sizeof(cx)));
        witness.inline_entries++;
        (void)witness.test->inline_body(&cx, d);
        assert(cx.status && cx.exitpc);
        if (cx.status == NF_UNWIND_INTERRUPT)
            assert(cx.exitpc == bender_fiber_frame(f)->pc);
        *pc = cx.exitpc;
        step = cx.status == NF_UNWIND_VM ? BENDER_NATIVE_VM : BENDER_NATIVE_INTERRUPT;
    } else {
        step = witness.test->code->execute(f, d, pc);
    }
    if (step == BENDER_NATIVE_VM && witness.len_pc >= 0 &&
            *pc == d->bytecode + witness.len_pc && !witness.collections) {
        witness.len_boundary_pc = (int)(bender_fiber_frame(f)->pc - d->bytecode);
        assert(f->stacktop == f->stackstart);
        assert(bender_vm.quantum_remaining == witness.budget - 1);
        witness.len_exits++;
    }
    if (step == BENDER_NATIVE_VM && *pc == d->bytecode + witness.expected_pc &&
            !witness.collections) {
        /* The VM hasn't stepped yet. Neither the store nor an earlier push
         * can have mutated the state handed back at the checkpoint. */
        witness.boundary_pc = (int)(bender_fiber_frame(f)->pc - d->bytecode);
        assert(real_field() == 0);
        if (witness.test->checkpoint == JOP_MAKE_ARRAY) {
            assert(f->stacktop - f->stackstart == 8);
            check_mkarr_items(f->data + f->stackstart);
            assert(bender_vm.quantum_remaining == witness.budget - 1);
        } else if (witness.test->code == &FILLED_CODE) {
            assert(witness.test->tight_capacity);
            assert(f->stacktop - f->stackstart == 2 && f->stacktop == f->capacity);
            assert(bender_equals(f->data[f->stackstart], bender_wrap_integer(FILLED_COUNT)));
            assert(bender_equals(f->data[f->stackstart + 1], witness.value));
            assert(f->capacity == witness.initial_capacity);
            assert(bender_vm.quantum_remaining == witness.budget);
            assert(bender_vm.next_collection == witness.major_limit -
                sizeof(BenderArray) - FILLED_COUNT * sizeof(Bender) - 1);
        } else {
            assert(f->stacktop == f->stackstart);
            assert(bender_vm.quantum_remaining == witness.budget);
        }
        if (witness.array) assert(bender_unwrap_number(witness.array->data[0]) == 0);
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
    const int mkarr = test->checkpoint == JOP_MAKE_ARRAY;
    const int filled = test->code == &FILLED_CODE;
    if (test->code == &GENERIC_CODE) args[1] = bender_ckeywordv(reject ? "small" : "real");
    BenderArray *array = NULL;
    if (test->code == &INDEX_CODE) {
        Bender zero = bender_wrap_integer(0);
        array = bender_array_n(&zero, 1);
        args[1] = bender_wrap_array(array);
    }
    if (test->code == &LEN_MKARR_CODE)
        assert(bender_pcall(lookup(bindings, "make-vector"), 0, NULL, &args[2], NULL) == BENDER_SIGNAL_OK);
    BenderFiber *fiber = bender_fiber(fn, 64, test->argc, args);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));
    if (filled) {
        int spare = test->tight_capacity ? 0 : BENDER_FRAME_SIZE;
        bender_fiber_setcapacity(fiber, fiber->stackstart + 2 + spare);
    }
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
    witness.saved_pc = test->checkpoint == JOP_PUSH_2 || test->checkpoint == JOP_CALL_1 ? 0 : pc;
    witness.len_pc = -1;
    if (mkarr) {
        for (int i = 0; i < pc; i++) {
            int op = def->bytecode[i] & 0x7Fu;
            if (op == JOP_CALL_K) witness.saved_pc = i;
            if (op == JOP_LENGTH) witness.len_pc = i;
        }
        assert(witness.saved_pc > 0 && witness.saved_pc < pc);
        assert((witness.len_pc > witness.saved_pc) == (test->code == &LEN_MKARR_CODE));
    }
    /* The final record read trips; the earlier Bender call and its own
     * record read (CALL case only) each spend one poll first. */
    witness.budget = test->checkpoint == JOP_CALL_1 || test->code == &PUSH_INTO_CODE ? 3 : 1 + mkarr + filled;
    witness.collections = witness.exits_before = witness.inline_entries = 0;
    witness.first_after = -1;
    witness.boundary_pc = witness.len_boundary_pc = -1;
    witness.len_exits = 0;
    witness.initial_capacity = fiber->capacity;
    witness.capacity_at_gc = 0;
    witness.leaf->def->native_code = NULL;
    BenderFunction *sst = lookup(bindings, "sst-store");
    if (entry != VM) {
        assert(bender_native_register(witness.leaf, &LEAF_CODE));
        if (test->code == &PUSH_INTO_CODE) assert(bender_native_register(sst, &SST_CODE));
        assert(test->code->frame_contract & BENDER_NATIVE_LIGHT_FRAME);
        if (test->checkpoint == JOP_PUSH_2 || mkarr || filled)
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
        witness.major_limit = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
        size_t shortfall = mkarr;
        if (filled) {
            assert(fiber->capacity - fiber->stackstart - 2 ==
                   (test->tight_capacity ? 0 : BENDER_FRAME_SIZE));
            /* Leave the tight case one byte short even after array allocation
             * alone. The roomy control crosses on the array charge alone. */
            shortfall = sizeof(BenderArray) + FILLED_COUNT * sizeof(Bender) + test->tight_capacity;
        }
        assert(bender_vm.next_collection < witness.major_limit - shortfall);
        bender_gcpressure(witness.major_limit - shortfall - bender_vm.next_collection);
    }

    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = witness.budget;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) ==
        (reject ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_INTERRUPT));
    if (witness.collections != (pressure && !reject))
        fprintf(stderr, "%s (%s): saw %d collections before exit, expected %d\n",
                test->name, entry_name(entry),
                witness.collections, pressure && !reject);
    if (filled && !witness.collections)
        fprintf(stderr, "capacity %d -> %d, pressure %zu / %zu\n", witness.initial_capacity,
                fiber->capacity, bender_vm.next_collection, witness.major_limit);
    assert(witness.collections == (pressure && !reject));
    assert(witness.inline_entries == (entry == IEP));
    int expected_exit = pressure && entry != VM && (!filled || test->tight_capacity);
    assert(witness.exits_before == expected_exit);
    if (witness.exits_before) {
        int saved = test->checkpoint == JOP_PUSH_2 || mkarr ? witness.saved_pc : pc;
        assert(witness.boundary_pc == saved);
    }
    assert(witness.len_exits == (witness.len_pc >= 0 && entry != VM));
    if (witness.len_exits) assert(witness.len_boundary_pc == witness.saved_pc);
    if (expected_exit && !reject) assert(witness.first_after == pc + 1);
    if (filled) {
        if (!expected_exit) assert(witness.first_after == -1);
        printf("%s (%s, %s): collected at CALL PC %d, capacity %d -> %d\n",
               test->name, entry_name(entry), test->tight_capacity ? "growth" : "exact fit", pc,
               witness.initial_capacity, witness.capacity_at_gc);
    }
    if (mkarr)
        printf("%s (%s): collected with saved PC %d, dispatched MKARR at PC %d\n",
               test->name, entry_name(entry), witness.saved_pc, pc);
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

#include "native-record-light-nested.inc"
#endif

int main(int argc, char **argv) {
    assert(argc == 2);
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    (void)argv;
    puts("record light GC: skipped (requires interrupt polls)");
#else
    bender_init();
#if BENDER_GC_PRESSURE_ORACLE
    /* The forced-pressure differentials below adjust allocator counters
     * directly; with the oracle active, check its actual hook in isolation. */
    const char *oracle = getenv("BENDER_GC_PRESSURE_ORACLE");
    if (oracle && !strcmp(oracle, "1")) {
        check_live_gc_view();
        bender_deinit();
        puts("record light GC: runtime pressure-oracle hook preserved");
        return 0;
    }
#endif
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    nxr_bind_all();
    Bender bindings = load_fixture(env, argv[1]);

    const char *nested_case = getenv("BENDER_RECORD_LIGHT_GC_CASE");
    if (nested_case) {
        nested_record_light_gc(bindings, nested_case);
        bender_deinit();
        return 0;
    }
    check_live_gc_view();
    const TestCase cases[] = {
        {"sst-store", &SST_CODE, SST_IEP, JOP_PUT, 2, 0, 7, 7},
        {"generic-store", &GENERIC_CODE, GENERIC_IEP, JOP_PUT, 3, 0, 7, 7},
        {"push-before-store", &PUSH_CODE, PUSH_IEP, JOP_PUSH_2, 2, 2, 0, 9},
        {"index-before-store", &INDEX_CODE, INDEX_IEP, JOP_PUT_INDEX, 3, 0, 0, 7},
        {"call-before-store", &CALL_CODE, CALL_IEP, JOP_CALL_1, 1, 0, 0, 3},
        {"call-into-store", &INTO_CODE, INTO_IEP, JOP_CALL_1, 1, 0, 0, 4},
        {"push-into-store", &PUSH_INTO_CODE, PUSH_INTO_IEP, JOP_PUSH_2, 2, 2, 0, 14},
        {"mkarr-before-store", &MKARR_CODE, MKARR_IEP, JOP_MAKE_ARRAY, 2, 0, 0, 15},
        {"len-mkarr-before-store", &LEN_MKARR_CODE, LEN_MKARR_IEP, JOP_MAKE_ARRAY, 3, 0, 0, 15},
        {"filled-before-store", &FILLED_CODE, FILLED_IEP, JOP_CALL, 2, 0, 0, 10, 1},
        {"filled-before-store", &FILLED_CODE, FILLED_IEP, JOP_CALL, 2, 0, 0, 10, 0},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) compare(bindings, &cases[i], 1, 0);
    compare(bindings, &cases[1], 1, 1);
    compare(bindings, &cases[0], 0, 0);
    compare(bindings, &cases[1], 0, 0);
    compare(bindings, &cases[4], 0, 0);
    nested_record_light_gc(bindings, NULL);
    bender_deinit();
    puts("record light GC: VM, inline entry and resume agree at the original checkpoints");
#endif
}
