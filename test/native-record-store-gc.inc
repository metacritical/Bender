/* AI-authored differential: observe the first collection in the running
 * fiber, before any explicit collection or resumption in the test driver. */
typedef struct {
    const char *name;
    const BenderNativeCode *code;
    int argc, budget, store_op, polls_before_store, interrupt_op;
    BenderSignal signal;
    double record_at_collection, result;
} StoreGcCase;

static struct {
    BenderFiber *fiber;
    BenderFunction *caller;
    Bender record, key;
    BenderArray *array;
    int count, pc, budget, pending;
    double real;
    int array_overwritten;
} store_gc;

static int store_gc_finalize(void *data, size_t size) {
    (void)data;
    (void)size;
    if (!store_gc.fiber) return 0;
    BenderFiber *f = bender_vm.fiber;
    assert(f == store_gc.fiber);
    BenderStackFrame *frame = bender_fiber_frame(f);
    Bender real;
    assert(frame->func == store_gc.caller);
    store_gc.pending = f->stacktop - f->stackstart;
    for (int i = 0; i < store_gc.pending; ++i)
        equal_value(f->data[f->stackstart + i], bender_wrap_integer(i == 1));
    assert(bender_record_native_get(store_gc.record, store_gc.key, &real));
    store_gc.count++;
    store_gc.pc = (int)(frame->pc - frame->func->def->bytecode);
    store_gc.budget = bender_vm.quantum_remaining;
    store_gc.real = bender_unwrap_number(real);
    store_gc.array_overwritten = store_gc.array &&
        bender_checktype(store_gc.array->data[0], BENDER_NUMBER);
    return 0;
}

static const BenderAbstractType store_gc_observer = {
    .name = "test/record-store-gc",
    .gc = store_gc_finalize,
};

typedef struct {
    BenderNativeCode code;
    uint64_t mask;
} StoreGcNative;

static BenderNativeExecutor store_gc_execute;
static int store_gc_entries, store_gc_after_collection, store_gc_exit;

static BenderNativeStep store_gc_entry(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    store_gc_entries++;
    if (store_gc.count && store_gc_after_collection < 0)
        store_gc_after_collection = (int)(*pc - d->bytecode);
    int before = store_gc.count;
    BenderNativeStep step = store_gc_execute(f, d, pc);
    if (!before && store_gc.count) {
        assert(step == BENDER_NATIVE_VM);
        store_gc_exit = (int)(*pc - d->bytecode);
    }
    return step;
}

static void store_gc_resume(BenderFiber *fiber, const StoreGcCase *c, Bender *out) {
    if (c->signal == BENDER_SIGNAL_INTERRUPT) {
        BenderStackFrame *frame = bender_fiber_frame(fiber);
        assert((*frame->pc & 0x7F) == (uint32_t)c->interrupt_op);
        assert(bender_vm.quantum_remaining == 0);
        bender_vm.quantum_inherit = 16;
        assert(bender_continue(fiber, bender_wrap_nil(), out) == BENDER_SIGNAL_OK);
    }
    if (c->signal != BENDER_SIGNAL_ERROR)
        equal_value(*out, bender_wrap_number(c->result));
}

static Bender store_gc_run(BenderTable *env, const StoreGcCase *c, StoreGcNative *native) {
    BenderFunction *fn = lookup(env, c->name);
    fn->def->native_code = NULL;
    Bender record = make(env, c->code == &CHANGED_KEY_CODE ? "make-same" : "make-numeric");
    Bender args[] = {record, record, bender_wrap_integer(1)};
    BenderArray *array = NULL;
    if (c->code == &REJECT_CODE) args[1] = bender_wrap_integer(-1);
    if (c->code == &CHANGED_KEY_CODE) args[1] = bender_ckeywordv("real");
    if (c->argc == 2) args[1] = args[2];
    if (c->code == &INDEX_CODE) {
        array = bender_array_n(&record, 1);
        args[0] = bender_wrap_array(array);
        args[1] = args[2];
    }
    BenderFiber *fiber = bender_fiber(fn, 64, c->argc, args);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));
    if (array) bender_gcunroot(record); /* the reloaded frame slot must root it */
    bender_collect();

    int pc = 0;
    while (pc < fn->def->bytecode_length && (fn->def->bytecode[pc] & 0x7F) != (uint32_t)c->store_op)
        pc++;
    assert(pc < fn->def->bytecode_length);
    if (native) {
        /* Force immediate re-entry at the instruction after VM dispatch. */
        native->code = *c->code;
        assert(native->code.length > 0 && native->code.length < 64);
        native->mask = (UINT64_C(1) << native->code.length) - 1;
        store_gc_execute = native->code.execute;
        native->code.execute = store_gc_entry;
        native->code.region_mask = &native->mask;
        store_gc_entries = 0;
        store_gc_after_collection = -1;
        store_gc_exit = -1;
        assert(bender_native_register(fn, &native->code));
    }
    store_gc.fiber = fiber;
    store_gc.caller = fn;
    store_gc.record = record;
    store_gc.key = bender_ckeywordv("real");
    store_gc.array = array;
    store_gc.count = 0;
    store_gc.pc = -1;
    (void)bender_abstract(&store_gc_observer, 1);
    size_t limit = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
    assert(bender_vm.next_collection < limit);
    bender_gcpressure(limit - bender_vm.next_collection);
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = c->budget;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == c->signal);
    if (native) assert(store_gc_entries > 0);

    if (c->signal == BENDER_SIGNAL_ERROR) {
        assert(store_gc.count == 0);
        assert(bender_fiber_frame(fiber)->pc == fn->def->bytecode + pc);
        assert(bender_vm.quantum_remaining == c->budget);
        equal_value(bender_get(record, bender_ckeywordv("small")), bender_wrap_integer(0));
    } else {
        int pending = c->store_op == JOP_PUSH ? 1 : c->store_op == JOP_PUSH_2 ? 2 :
                      c->store_op == JOP_PUSH_3 ? 3 : 0;
        /* Push checks GC without vm_commit(). These fixtures have not
         * committed a word yet. The pending arguments distinguish the
         * checkpoint; the next executor entry proves the dispatch PC. */
        int saved = pending ? 0 : pc;
        if (store_gc.count != 1 || store_gc.pc != saved || store_gc.pending != pending)
            fprintf(stderr, "%s (%s, budget %d): collections=%d, first PC=%d, wanted PC=%d\n",
                    c->name, native ? "native" : "VM", c->budget, store_gc.count,
                    store_gc.pc, saved);
        assert(store_gc.count == 1 && store_gc.pc == saved);
        assert(store_gc.pending == pending);
        assert(store_gc.budget == c->budget - c->polls_before_store);
        assert(store_gc.real == c->record_at_collection);
        assert(store_gc.array_overwritten == (array != NULL));
        if (native) {
            assert(store_gc_exit == (pending ? pc + 1 : -1));
            assert(store_gc_after_collection == pc + (pending ? 2 : 1));
        }
    }
    store_gc.fiber = NULL;
    store_gc_resume(fiber, c, &out);
    fn->def->native_code = NULL;
    bender_vm.quantum = bender_vm.quantum_inherit = 0;
    bender_gcunroot(bender_wrap_fiber(fiber));
    return out;
}

static void record_store_gc_cases(BenderTable *env) {
    const StoreGcCase cases[] = {
        {"two-calls", &TWO_CODE, 3, 3, JOP_PUT, 1, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 1, 1},
        {"two-calls", &TWO_CODE, 3, 2, JOP_PUT, 1, JOP_CALL_K, BENDER_SIGNAL_INTERRUPT, 1, 1},
        {"early-index-store", &INDEX_CODE, 2, 4, JOP_PUT_INDEX, 1, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 0, 1},
        {"early-call", &CALL_CODE, 2, 2, JOP_CALL_1, 1, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 0, 1},
        {"early-push2", &PUSH2_CODE, 2, 1, JOP_PUSH_2, 0, JOP_CALL, BENDER_SIGNAL_INTERRUPT, 0, 2},
        {"early-push3", &PUSH3_CODE, 2, 1, JOP_PUSH_3, 0, JOP_CALL, BENDER_SIGNAL_INTERRUPT, 0, 3},
        {"early-push", &PUSH_CODE, 2, 1, JOP_PUSH, 0, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 0, 1},
        {"changed-key", &CHANGED_KEY_CODE, 3, 8, JOP_PUT, 0, 0, BENDER_SIGNAL_OK, 0, 0},
        {"reject-first", &REJECT_CODE, 3, 3, JOP_PUT, 0, 0, BENDER_SIGNAL_ERROR, 0, 0},
    };
    static StoreGcNative descriptors[sizeof cases / sizeof *cases];
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        Bender expected = store_gc_run(env, &cases[i], NULL);
        bender_gcroot(expected);
        Bender actual = store_gc_run(env, &cases[i], &descriptors[i]);
        equal_value(actual, expected);
        bender_gcunroot(expected);
    }
    puts("record store GC: original PC, effect, roots, polls and next-PC re-entry passed");
}
