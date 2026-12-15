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
        equal_value(f->data[f->stackstart + i], bender_wrap_integer(i & 1));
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

static Bender store_gc_run(BenderTable *env, const StoreGcCase *c, StoreGcNative *native, int grow) {
    BenderFunction *fn = lookup(env, c->name);
    fn->def->native_code = NULL;
    Bender record = make(env, c->code == &CHANGED_KEY_CODE ? "make-same" : "make-numeric");
    Bender args[] = {record, record, bender_wrap_integer(1)};
    BenderArray *array = NULL;
    if (c->code == &REJECT_CODE) args[1] = bender_wrap_integer(-1);
    if (c->code == &CHANGED_KEY_CODE) args[1] = bender_ckeywordv("real");
    if (c->code == &VECTOR_CODE) args[1] = make(env, "make-vector");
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
    int capacity = fiber->stackstart + (c->code != &VECTOR_CODE);
    if (grow) bender_fiber_setcapacity(fiber, capacity);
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
        /* Enter after the initial load: a native entry is not a bytecode
         * commit. The growth arm instead enters at the push itself. */
        if (c->code == &PUSH2_CODE)
            native->mask &= UINT64_MAX << (grow ? pc : 1);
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
    int owned = c->code == &STRIP_PUSH_CODE && c->budget == 2;
    bender_vm.quantum = 1;
#if BENDER_QUANTUM_AUTO
    BenderLaneProbe *probe = bender_lane_probe_self();
    double refills = probe->quantum_refills, expiries = probe->quantum_expiries;
    const char *setting = getenv("BENDER_QUANTUM_REFILL");
    int refill = !setting || strcmp(setting, "0");
    if (owned) {
        bender_quantum_auto_io(1);
        bender_schedule(fiber, bender_wrap_nil());
    }
#endif
    (void)bender_abstract(&store_gc_observer, 1);
    size_t limit = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
    assert(bender_vm.next_collection < limit);
    bender_gcpressure(limit - bender_vm.next_collection - grow);
    if (grow) assert(!bender_native_gc_due());
    bender_vm.quantum_inherit = c->budget;
    Bender out;
#if BENDER_QUANTUM_AUTO
    if (owned) {
        bender_loop();
        bender_quantum_auto_io(-1);
        assert(bender_fiber_status(fiber) == BENDER_STATUS_DEAD);
        assert(probe->quantum_expiries == expiries + 1 && probe->quantum_refills == refills + refill);
        out = fiber->last_value;
    } else
#endif
    {
        assert(bender_continue(fiber, bender_wrap_nil(), &out) == c->signal);
    }
    if (grow && fiber->capacity <= capacity) {
        fprintf(stderr, "%s (%s): missing VM growth at capacity %d; collections=%d\n",
                c->name, native ? "native" : "VM", capacity, store_gc.count);
        assert(fiber->capacity > capacity);
    }
    if (native) assert(store_gc_entries > 0);

    if (c->signal == BENDER_SIGNAL_ERROR) {
        assert(store_gc.count == 0);
        assert(bender_fiber_frame(fiber)->pc == fn->def->bytecode + pc);
        assert(bender_vm.quantum_remaining == c->budget);
        equal_value(bender_get(record, bender_ckeywordv("small")), bender_wrap_integer(0));
    } else {
        int pending = c->store_op == JOP_PUSH ? 1 : c->store_op == JOP_PUSH_2 ? 2 :
                      c->store_op == JOP_PUSH_3 ? 3 : 0;
        /* Push checks GC without vm_commit(). Locate the last VM commit
         * independently of where native execution entered or exited. */
        int saved = pending ? 0 : pc;
        if (c->code == &READ_PUSH_CODE || c->code == &FMA_PUSH_CODE ||
            c->code == &NEXT_PUSH_CODE || c->code == &STRIP_PUSH_CODE) {
            uint32_t op = c->code == &READ_PUSH_CODE || c->code == &FMA_PUSH_CODE ? JOP_CALL_K :
                          c->code == &NEXT_PUSH_CODE ? JOP_NEXT : owned ? JOP_JUMP : JOP_PUT;
            saved = pc;
            while (saved > 0 && (fn->def->bytecode[saved] & 0x7F) != op) --saved;
            assert(saved > 0 && saved < pc);
        }
        if (store_gc.count != 1 || store_gc.pc != saved || store_gc.pending != pending)
            fprintf(stderr, "%s (%s, budget %d): collections=%d, first PC=%d, wanted PC=%d\n",
                    c->name, native ? "native" : "VM", c->budget, store_gc.count,
                    store_gc.pc, saved);
        assert(store_gc.count == 1 && store_gc.pc == saved);
        assert(store_gc.pending == pending);
        assert(store_gc.budget == (owned ? BENDER_QUANTUM_BUDGET - 1 : c->budget - c->polls_before_store));
        assert(store_gc.real == c->record_at_collection);
        assert(store_gc.array_overwritten == (array != NULL));
        if (native) {
            assert(store_gc_exit == (pending && !grow ? pc + 1 : -1));
            assert(store_gc_after_collection == pc + (pending && !grow ? 2 : 1));
        }
    }
    store_gc.fiber = NULL;
    store_gc_resume(fiber, c, &out);
    fn->def->native_code = NULL;
    bender_vm.quantum = bender_vm.quantum_inherit = 0;
    bender_gcunroot(bender_wrap_fiber(fiber));
    if (!array) bender_gcunroot(record);
    if (c->code == &VECTOR_CODE) bender_gcunroot(args[1]);
    return out;
}

/* A scoped minor leaves global pressure outstanding. Root a fresh marker
 * across both collections; verifier revisits are not additional cycles. */
static struct {
    BenderFiber *fiber;
    uint32_t cycle;
    int count, pc[2], pending[2];
} push_trace;

static int observe_push_minor(void *data, size_t size) {
    (void)data;
    (void)size;
    if (!push_trace.fiber || !bender_vm.gc_mark_phase ||
            bender_vm.gc_visit_cycle == push_trace.cycle) return 0;
    BenderFiber *f = push_trace.fiber;
    assert(bender_vm.gc_minor_phase && bender_vm.fiber == f);
    assert(bender_vm.quantum_remaining == 1);
    int n = push_trace.count++;
    assert(n < 2);
    push_trace.cycle = bender_vm.gc_visit_cycle;
    BenderStackFrame *frame = bender_fiber_frame(f);
    push_trace.pc[n] = (int)(frame->pc - frame->func->def->bytecode);
    push_trace.pending[n] = f->stacktop - f->stackstart;
    for (int i = 0; i < push_trace.pending[n]; i++)
        equal_value(f->data[f->stackstart + i], bender_wrap_integer(i & 1));
    return 0;
}

static void consecutive_push(BenderTable *env, int native) {
    static const BenderAbstractType marker = {
        .name = "test/push-minor", .gcmark = observe_push_minor,
    };
    static StoreGcNative desc;
    BenderFunction *fn = lookup(env, "consecutive-push");
    fn->def->native_code = NULL;
    Bender r = make(env, "make-numeric");
    Bender args[] = {r, bender_wrap_integer(1)};
    BenderFiber *fiber = bender_fiber(fn, 64, 2, args);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));
    bender_collect();
    Bender observer = bender_wrap_abstract(bender_abstract(&marker, 1));
    bender_gcroot(observer);
    if (native) {
        desc.code = CONSECUTIVE_CODE;
        assert(desc.code.length > 0 && desc.code.length < 64);
        desc.mask = (UINT64_C(1) << desc.code.length) - 1;
        desc.code.region_mask = &desc.mask;
        store_gc_execute = desc.code.execute;
        store_gc.count = store_gc_entries = 0;
        desc.code.execute = store_gc_entry;
        assert(bender_native_register(fn, &desc.code));
    }
    push_trace.fiber = fiber;
    push_trace.count = 0;
    push_trace.cycle = bender_vm.gc_visit_cycle;
    fiber->gc_nursery_bytes = bender_vm.gc_minor_threshold + (8u << 20) + fiber->gc_minor_blocks * 96u;
    bender_vm.gc_young_bytes = bender_vm.gc_minor_threshold + (bender_vm.block_count + 1) * 256u;
    bender_vm.quantum = bender_vm.quantum_inherit = 1;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
    push_trace.fiber = NULL;
    assert(!native || store_gc_entries);
    assert((*bender_fiber_frame(fiber)->pc & 0x7F) == JOP_CALL);
    assert(fiber->stacktop - fiber->stackstart == 5 && !bender_vm.quantum_remaining);
    fprintf(stderr, "consecutive-push %s: %d minors, saved PC %d/%d, pending %d/%d\n",
            native ? "native" : "VM", push_trace.count, push_trace.pc[0], push_trace.pc[1],
            push_trace.pending[0], push_trace.pending[1]);
    assert(push_trace.count == 2 && push_trace.pending[0] == 3 && push_trace.pending[1] == 5);
    assert(!push_trace.pc[0] && !push_trace.pc[1]);
    bender_vm.quantum_inherit = 16;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    equal_value(out, bender_wrap_integer(5));
    bender_vm.quantum = bender_vm.quantum_inherit = 0;
    fn->def->native_code = NULL;
    bender_gcunroot(observer);
    bender_gcunroot(bender_wrap_fiber(fiber));
    bender_gcunroot(r);
}

#include "native-record-return-push.inc"

#if BENDER_QUANTUM_AUTO
/* A real scheduler turn: collect at the first store, expire at the
 * latch, then execute a second iteration with a fresh budget. */
static void owned_store(BenderTable *env, int native) {
    static StoreGcNative desc;
    BenderFunction *fn = lookup(env, "two-calls");
    fn->def->native_code = NULL;
    Bender r = make(env, "make-numeric");
    Bender args[] = {r, r, bender_wrap_integer(2)};
    BenderFiber *f = bender_fiber(fn, 64, 3, args);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    bender_collect();
    if (native) {
        desc.code = TWO_CODE;
        assert(desc.code.length > 0 && desc.code.length < 64);
        desc.mask = (UINT64_C(1) << desc.code.length) - 1;
        desc.code.region_mask = &desc.mask;
        store_gc_execute = desc.code.execute;
        desc.code.execute = store_gc_entry;
        store_gc_entries = 0;
        store_gc_after_collection = -1;
        assert(bender_native_register(fn, &desc.code));
    }
    BenderLaneProbe *probe = bender_lane_probe_self();
    double expiries = probe->quantum_expiries, refills = probe->quantum_refills;
    double tasks = probe->tasks_run, wakes = probe->wakes;
    const char *setting = getenv("BENDER_QUANTUM_REFILL");
    int enabled = !setting || strcmp(setting, "0");
    bender_vm.quantum = 1;
    bender_quantum_auto_io(1);
    bender_schedule(f, bender_wrap_nil());
    store_gc.fiber = f;
    store_gc.caller = fn;
    store_gc.record = r;
    store_gc.key = bender_ckeywordv("real");
    store_gc.array = NULL;
    store_gc.count = 0;
    (void)bender_abstract(&store_gc_observer, 1);
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
    bender_vm.quantum_inherit = 3;
    bender_loop();
    store_gc.fiber = NULL;
    bender_quantum_auto_io(-1);
    assert(bender_fiber_status(f) == BENDER_STATUS_DEAD);
    equal_value(f->last_value, bender_wrap_integer(2));
    assert(store_gc.count == 1 && store_gc.budget == 2 && store_gc.real == 1);
    assert((fn->def->bytecode[store_gc.pc] & 255) == JOP_PUT);
    if (native) assert(store_gc_entries && store_gc_after_collection == store_gc.pc + 1);
    assert(probe->quantum_expiries == expiries + 1 && probe->quantum_refills == refills + enabled);
    assert(probe->tasks_run == tasks + 2 && probe->wakes == wakes + 2);
    assert(bender_vm.quantum_remaining == BENDER_QUANTUM_BUDGET - 4);
    printf("owned store %s: refill=%d PC=%d credit=%d resumed polls=4\n",
           native ? "native" : "VM", enabled, store_gc.pc, store_gc.budget);
    fn->def->native_code = NULL;
    bender_vm.quantum = bender_vm.quantum_inherit = 0;
    bender_gcunroot(bender_wrap_fiber(f));
    bender_gcunroot(r);
}
#endif

static void record_store_gc_cases(BenderTable *env) {
    consecutive_push(env, 0);
    consecutive_push(env, 1);
    return_push_cases(env);
#if BENDER_QUANTUM_AUTO
    owned_store(env, 0);
    owned_store(env, 1);
#endif
    const StoreGcCase cases[] = {
        {"two-calls", &TWO_CODE, 3, 3, JOP_PUT, 1, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 1, 1},
        {"two-calls", &TWO_CODE, 3, 2, JOP_PUT, 1, JOP_CALL_K, BENDER_SIGNAL_INTERRUPT, 1, 1},
        {"early-index-store", &INDEX_CODE, 2, 4, JOP_PUT_INDEX, 1, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 0, 1},
        {"early-push2", &PUSH2_CODE, 2, 1, JOP_PUSH_2, 0, JOP_CALL, BENDER_SIGNAL_INTERRUPT, 0, 2},
        {"early-push3", &PUSH3_CODE, 2, 1, JOP_PUSH_3, 0, JOP_CALL, BENDER_SIGNAL_INTERRUPT, 0, 3},
        {"early-push", &PUSH_CODE, 2, 1, JOP_PUSH, 0, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 0, 1},
        {"read-before-push", &READ_PUSH_CODE, 2, 2, JOP_PUSH_2, 1, JOP_CALL, BENDER_SIGNAL_INTERRUPT, 0, 2},
        {"next-before-push", &NEXT_PUSH_CODE, 2, 1, JOP_PUSH_2, 0, JOP_CALL, BENDER_SIGNAL_INTERRUPT, 0, 2},
        {"strip-fma-push", &FMA_PUSH_CODE, 2, 6, JOP_PUSH_3, 1, 0, BENDER_SIGNAL_OK, 0, 0},
        {"early-call", &CALL_CODE, 2, 2, JOP_CALL_1, 1, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 0, 1},
        /* CALL_I on an abstract vector stages a real VM argument. With
         * no physical room it causes growth, observed at the next PUT. */
        {"early-vector", &VECTOR_CODE, 3, 2, JOP_PUT, 1, JOP_JUMP, BENDER_SIGNAL_INTERRUPT, 7, 7},
        /* Three credits force a header refusal after one completed
         * iteration; five reach the strip's ordinary forward exit. */
        {"strip-before-push", &STRIP_PUSH_CODE, 2, 3, JOP_PUSH_2, 2, JOP_CALL, BENDER_SIGNAL_INTERRUPT, 1, 2},
        {"strip-before-push", &STRIP_PUSH_CODE, 2, 5, JOP_PUSH_2, 2, 0, BENDER_SIGNAL_OK, 1, 2},
#if BENDER_QUANTUM_AUTO
        /* Expire at the final latch, then force growth before another commit. */
        {"strip-before-push", &STRIP_PUSH_CODE, 2, 2, JOP_PUSH_2, 2, 0, BENDER_SIGNAL_OK, 1, 2},
#endif
        {"changed-key", &CHANGED_KEY_CODE, 3, 8, JOP_PUT, 0, 0, BENDER_SIGNAL_OK, 0, 0},
        {"reject-first", &REJECT_CODE, 3, 3, JOP_PUT, 0, 0, BENDER_SIGNAL_ERROR, 0, 0},
    };
    static StoreGcNative descriptors[sizeof cases / sizeof *cases];
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        int strip = cases[i].code == &STRIP_PUSH_CODE;
        int probe = cases[i].budget != 3;
        unsigned long exits = STRIP_PUSH_PROBE[probe];
        int grow = strip || cases[i].code == &FMA_PUSH_CODE || cases[i].code == &VECTOR_CODE;
        Bender expected = store_gc_run(env, &cases[i], NULL, grow);
        bender_gcroot(expected);
        Bender actual = store_gc_run(env, &cases[i], &descriptors[i], grow);
        if (strip) assert(STRIP_PUSH_PROBE[probe] == exits + 1);
        equal_value(actual, expected);
        bender_gcunroot(expected);
        if (cases[i].code == &PUSH2_CODE || cases[i].code == &CALL_CODE) {
            /* One slot fits the fused argument, but not its VM C frame. */
            static StoreGcNative growth[2];
            expected = store_gc_run(env, &cases[i], NULL, 1);
            equal_value(store_gc_run(env, &cases[i], &growth[cases[i].code == &CALL_CODE], 1), expected);
        }
    }
    puts("record store GC: original PC, effect, roots, polls and next-PC re-entry passed");
}
