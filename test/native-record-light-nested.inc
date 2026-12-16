/* AI-authored: exercise real generated light-to-light calls. The writer
 * enters via XEP and calls the stock helper descriptor's IEP; the probe
 * is inserted in that emitted body, not in the VM executor wrapper. */
typedef enum { NESTED_GROWTH, ARRAY_TAIL, RECORD_TAIL } NestedKind;

typedef struct {
    const char *name, *writer, *helper, *leaf;
    const BenderNativeCode *writer_code, *helper_code, *leaf_code;
    NestedKind kind;
    int result;
} NestedCase;

static struct {
    const NestedCase *test;
    BenderFiber *fiber;
    BenderFunction *writer, *helper, *leaf;
    Bender record, key, small, fill;
    int writer_pc, helper_pc, writer_base, helper_base, capacity, budget;
    int native, collections, helper_entries, leaf_entries, vm_exits;
} nested;

static BenderStackFrame *nested_frame(BenderFiber *fiber, int32_t base) {
    return bender_stack_frame(fiber->data + base);
}

/* Each of the two non-tail calls is the fixture's first operation after
 * loading its callee, so the result slot is still nil or the callee itself. */
static void nested_unreturned(BenderFiber *fiber, int32_t base, BenderFunction *callee,
                              uint32_t word) {
    int dst = (word >> 8) & 0xFFu;
    int callee_slot = (word >> 16) & 0xFFu;
    Bender expected = dst == callee_slot ? bender_wrap_function(callee) : bender_wrap_nil();
    assert(bender_equals(fiber->data[base + dst], expected));
}

static void nested_iep_enter(NfCtx *cx, BenderFuncDef *d) {
    BenderFiber *fiber = cx->f;
    assert(fiber == nested.fiber);
    if (d == nested.helper->def) {
        nested.helper_entries++;
        BenderStackFrame *frame = bender_fiber_frame(fiber);
        assert(cx->depth > 0 && fiber->frame == nested.helper_base);
        assert(frame->func == nested.helper && frame->pc == d->bytecode);
        assert(frame->prevframe == nested.writer_base);
        assert(fiber->capacity == nested.capacity);
        assert(bender_vm.quantum_remaining == nested.budget - 1);
    }
    if (nested.leaf && d == nested.leaf->def) {
        nested.leaf_entries++;
        if (nested.test->kind != NESTED_GROWTH) {
            /* A real light tail hop replaces the helper in place. It
             * must retain the writer as the constructor's caller. */
            BenderStackFrame *frame = bender_fiber_frame(fiber);
            assert(nested.helper_entries == 1 && fiber->frame == nested.helper_base);
            assert(frame->func == nested.leaf && frame->pc == d->bytecode);
            assert(frame->prevframe == nested.writer_base);
            assert(frame->flags & BENDER_STACKFRAME_TAILCALL);
            assert(fiber->capacity == nested.capacity);
            assert(bender_vm.quantum_remaining == nested.budget - 2);
        }
    }
}

static int nested_collect(void *data, size_t size) {
    (void)data;
    (void)size;
    if (!nested.fiber) return 0;
    BenderFiber *fiber = bender_vm.fiber;
    assert(fiber == nested.fiber);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    const int growth = nested.test->kind == NESTED_GROWTH;
    const int tail_hop = !growth && nested.leaf != NULL;
    BenderFunction *expected = growth ? nested.leaf : nested.writer;
    if (frame->func != expected)
        fprintf(stderr, "%s (%s): collector saw %s with %d polls left and %d helper IEP entries; expected %s\n",
                nested.test->name, nested.native ? "XEP/IEP" : "VM",
                frame->func ? (const char *)frame->func->def->name : "<C frame>",
                bender_vm.quantum_remaining, nested.helper_entries,
                (const char *)expected->def->name);
    assert(frame->func == expected);
    assert(bender_vm.quantum_remaining == nested.budget - 2 - tail_hop);
    assert(fiber->stacktop == fiber->stackstart);
    Bender value;
    assert(bender_record_native_get(nested.record, nested.key, &value));
    assert(bender_equals(value, bender_wrap_integer(0)));

    uint32_t *writer_call = nested.writer->def->bytecode + nested.writer_pc;
    BenderStackFrame *writer = nested_frame(fiber, nested.writer_base);
    assert(writer->func == nested.writer && writer->pc == writer_call);
    if (growth) {
        BenderStackFrame *helper = nested_frame(fiber, nested.helper_base);
        uint32_t *helper_call = nested.helper->def->bytecode + nested.helper_pc;
        assert(helper->func == nested.helper && helper->pc == helper_call);
        assert(helper->prevframe == nested.writer_base && frame->prevframe == nested.helper_base);
        assert(frame->pc == nested.leaf->def->bytecode);
        /* The first frame fits exactly. The second call can grow the
         * allocation while staging its fused argument, before installing
         * the leaf frame. Neither CALL result has been written. */
        assert(fiber->frame == nested.capacity && fiber->capacity > nested.capacity);
        assert(bender_equals(fiber->data[fiber->frame], nested.record));
        nested_unreturned(fiber, nested.writer_base, nested.helper, *writer_call);
        nested_unreturned(fiber, nested.helper_base, nested.leaf, *helper_call);
    } else {
        assert(fiber->frame == nested.writer_base && fiber->capacity == nested.capacity);
        int dst = (*writer_call >> 8) & 0xFFu;
        Bender result = fiber->data[fiber->frame + dst];
        if (nested.test->kind == ARRAY_TAIL) {
            assert(bender_checktype(result, BENDER_ARRAY));
            BenderArray *items = bender_unwrap_array(result);
            assert(items->count == FILLED_COUNT);
            for (int i = 0; i < items->count; i++) assert(bender_equals(items->data[i], nested.fill));
        } else {
            assert(bender_record_native_get(result, nested.key, &value));
            assert(bender_equals(value, nested.fill));
            assert(bender_record_native_get(result, nested.small, &value));
            assert(bender_equals(value, bender_wrap_integer(0)));
        }
    }
    if (nested.native) {
        assert(nested.helper_entries == 1);
        /* A VM tail fallback would collect in the right frame by itself.
         * Require the pressured tail constructor to stay on its IEP path. */
        if (!growth) {
            assert(nested.vm_exits == 0);
            assert(nested.leaf_entries == (nested.leaf != NULL));
        }
    }
    nested.collections++;
    return 0;
}

static const BenderAbstractType nested_observer = {
    .name = "test/record-light-nested", .gc = nested_collect,
};

static BenderNativeStep nested_writer_xep(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    BenderNativeStep step = nested.test->writer_code->execute(f, d, pc);
    if (step == BENDER_NATIVE_VM && !nested.collections) nested.vm_exits++;
    return step;
}

static int first_nested_call(BenderFuncDef *d, int opcode) {
    for (int pc = 0; pc < d->bytecode_length; pc++)
        if ((d->bytecode[pc] & 0x7Fu) == (uint32_t)opcode) return pc;
    assert(0 && "required call opcode not present");
    return -1;
}

static Bender run_nested(Bender bindings, const NestedCase *test, BenderNativeCode *descriptor,
                         int pressured) {
    nested.test = test;
    nested.native = descriptor != NULL;
    nested.writer = lookup(bindings, test->writer);
    nested.helper = lookup(bindings, test->helper);
    nested.leaf = test->leaf ? lookup(bindings, test->leaf) : NULL;
    nested.writer->def->native_code = nested.helper->def->native_code = NULL;
    if (nested.leaf) nested.leaf->def->native_code = NULL;
    const int growth = test->kind == NESTED_GROWTH;
    const int tail_hop = !growth && nested.leaf != NULL;
    nested.writer_pc = first_nested_call(nested.writer->def, JOP_CALL_1);
    nested.helper_pc = first_nested_call(nested.helper->def, growth ? JOP_CALL_1 : JOP_TAILCALL);
    if (growth) {
        assert(nested.writer_pc == 1 && nested.helper_pc == 1);
        assert((nested.writer->def->bytecode[0] & 0x7Fu) == JOP_LOAD_UPVALUE);
        assert((nested.helper->def->bytecode[0] & 0x7Fu) == JOP_LOAD_UPVALUE);
    } else if (tail_hop) {
        (void)first_nested_call(nested.leaf->def, JOP_TAILCALL);
    }

    assert(bender_pcall(lookup(bindings, "make-record"), 0, NULL, &nested.record, NULL) == BENDER_SIGNAL_OK);
    bender_gcroot(nested.record);
    nested.key = bender_ckeywordv("real");
    nested.small = bender_ckeywordv("small");
    nested.fill = bender_wrap_integer(7);
    Bender args[] = {nested.record, nested.fill};
    BenderFiber *fiber = bender_fiber(nested.writer, 64, growth ? 1 : 2, args);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));
    nested.writer_base = fiber->frame;
    nested.helper_base = fiber->stackstart;
    nested.capacity = nested.helper_base + nested.helper->def->slotcount + BENDER_FRAME_SIZE;
    if (!growth) {
        const BenderFunction *ctor = tail_hop ? nested.leaf : nested.helper;
        /* Both the outgoing hop argument and the constructor's two
         * arguments fit. For arrays, leave room for the C header too. */
        int ctor_top = nested.helper_base + ctor->def->slotcount + BENDER_FRAME_SIZE;
        ctor_top += 2 + (test->kind == ARRAY_TAIL ? BENDER_FRAME_SIZE : 0);
        if (tail_hop) nested.capacity++;
        if (nested.capacity < ctor_top) nested.capacity = ctor_top;
    } else if (!pressured) {
        /* A roomy control witnesses both genuine internal entries. */
        nested.capacity += nested.leaf->def->slotcount + BENDER_FRAME_SIZE;
    }
    bender_fiber_setcapacity(fiber, nested.capacity);
    bender_collect();
    assert(fiber->capacity == nested.capacity);

    if (descriptor) {
        assert(test->writer_code->frame_contract & BENDER_NATIVE_LIGHT_FRAME);
        assert(test->helper_code->frame_contract & BENDER_NATIVE_LIGHT_FRAME);
        *descriptor = *test->writer_code;
        descriptor->execute = nested_writer_xep;
        assert(bender_native_register(nested.writer, descriptor));
        assert(bender_native_register(nested.helper, test->helper_code));
        if (nested.leaf) assert(bender_native_register(nested.leaf, test->leaf_code));
    }
    if (pressured) {
        (void)bender_abstract(&nested_observer, 1);
        size_t limit = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
        size_t shortfall = test->kind == ARRAY_TAIL
            ? sizeof(BenderArray) + FILLED_COUNT * sizeof(Bender) : 1;
        assert(bender_vm.next_collection < limit - shortfall);
        bender_gcpressure(limit - shortfall - bender_vm.next_collection);
    }

    nested.fiber = fiber;
    nested.collections = nested.helper_entries = nested.leaf_entries = nested.vm_exits = 0;
    nested.budget = growth || nested.leaf ? 4 : 3;
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = nested.budget;
    if (descriptor) record_light_iep_probe = nested_iep_enter;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
    record_light_iep_probe = NULL;
    assert(nested.collections == pressured);
    assert(nested.helper_entries == (descriptor != NULL));
    if (descriptor && !pressured) {
        assert(nested.leaf_entries == (nested.leaf != NULL));
        assert(nested.vm_exits == 0);
    }
    assert(bender_vm.quantum_remaining == 0);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    assert(frame->func == nested.writer && (*frame->pc & 0x7Fu) == JOP_CALL_K);
    if (pressured) {
        const char *witness = "";
        if (descriptor) witness = tail_hop ? "; both helper IEPs entered" : "; helper IEP entered";
        printf("%s (%s): collected at %s PC %d with %d polls left%s\n", test->name,
               descriptor ? "XEP/IEP" : "VM",
               growth ? test->leaf : test->writer,
               growth ? 0 : nested.writer_pc, nested.budget - 2 - tail_hop, witness);
    }
    nested.fiber = NULL;
    bender_vm.quantum_inherit = 8;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_equals(out, bender_wrap_integer(test->result)));
    nested.writer->def->native_code = nested.helper->def->native_code = NULL;
    if (nested.leaf) nested.leaf->def->native_code = NULL;
    bender_vm.quantum = bender_vm.quantum_inherit = 0;
    bender_gcunroot(bender_wrap_fiber(fiber));
    bender_gcunroot(nested.record);
    return out;
}

static void nested_record_light_gc(Bender bindings, const char *selected) {
    static const NestedCase cases[] = {
        {"nested-growth", "nested-growth-writer", "nested-growth-middle", "nested-growth-leaf",
         &GROW_WRITER_CODE, &GROW_MIDDLE_CODE, &GROW_LEAF_CODE, NESTED_GROWTH, 4},
        {"array-tail", "nested-array-writer", "nested-array-tail", NULL,
         &ARRAY_WRITER_CODE, &ARRAY_TAIL_CODE, NULL, ARRAY_TAIL, 3},
        {"array-tail-hop", "nested-array-hop-writer", "nested-array-hop", "nested-array-tail",
         &HOP_WRITER_CODE, &ARRAY_HOP_CODE, &ARRAY_TAIL_CODE, ARRAY_TAIL, 3},
        {"record-tail", "nested-record-writer", "nested-record-tail", NULL,
         &RECORD_WRITER_CODE, &RECORD_TAIL_CODE, NULL, RECORD_TAIL, 7},
    };
    static BenderNativeCode descriptors[sizeof cases / sizeof *cases][2];
    int ran = 0;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        const NestedCase *test = &cases[i];
        if (selected && strcmp(selected, test->name)) continue;
        Bender expected = run_nested(bindings, test, NULL, 1);
        assert(bender_equals(run_nested(bindings, test, &descriptors[i][0], 0), expected));
        printf("%s: unpressured native control used internal entries without fallback\n", test->name);
        assert(bender_equals(run_nested(bindings, test, &descriptors[i][1], 1), expected));
        ran++;
    }
    assert(ran && "unknown BENDER_RECORD_LIGHT_GC_CASE");
}
