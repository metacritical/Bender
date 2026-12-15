/* AI-authored: substitute an already evaluated inline tail result at child
 * entry. Let the VM enter and resume the real caller, with argument staging
 * immediately after the return. */
static uint32_t *tail_pc_call;
static int tail_pc_deferred, tail_pc_finalized;

static int tail_pc_finalize(void *data, size_t size) {
    (void)data;
    (void)size;
    BenderFiber *f = bender_vm.fiber;
    assert(f && bender_fiber_frame(f)->pc == tail_pc_call);
    assert(f->stacktop == f->stackstart);
    equal_value(f->data[f->frame + ((*tail_pc_call >> 8) & 255)], bender_wrap_integer(73));
    tail_pc_finalized++;
    return 0;
}

static const BenderAbstractType tail_pc_observer = {
    .name = "test/native-tail-pc",
    .gc = tail_pc_finalize,
};

static BenderNativeStep tail_pc_child(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    assert(*pc == d->bytecode && bender_native_tail_return_ok(f));
    assert(tail_pc_finalized == 0);
    /* Arm major collection here so the preceding CALL cannot collect it. */
    (void)bender_abstract(&tail_pc_observer, 1);
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
    bender_native_tail_return(f, bender_wrap_integer(73), pc);
    assert(tail_pc_finalized == 1 && *pc == tail_pc_call + 1);
    assert(bender_fiber_frame(f)->pc == tail_pc_call + !tail_pc_deferred);
    return BENDER_NATIVE_FRAME;
}

static void tail_pc_cases(BenderTable *env) {
    static BenderNativeCode caller, child;
    static uint64_t caller_mask, child_mask = 1;
    BenderFunction *fn = lookup(env, "return-then-push");
    BenderFunction *leaf = lookup(env, "push-child");
    BenderFuncDef *d = fn->def;
    assert(d->bytecode_length < 64 && leaf->def->bytecode_length < 64);
    int call = 0;
    while (call < d->bytecode_length && (d->bytecode[call] & 255) != JOP_CALL) call++;
    assert(call + 1 < d->bytecode_length);
    tail_pc_call = d->bytecode + call;
    caller = RETURN_PUSH_CODE;
    assert(caller.frame_contract & BENDER_NATIVE_DEFER_PC);
    uint32_t deferred_contract = caller.frame_contract;
    caller_mask = ((UINT64_C(1) << d->bytecode_length) - 1) & (UINT64_MAX << (call + 1));
    caller.region_mask = &caller_mask;
    child = PUSH_CHILD_CODE;
    child.region_mask = &child_mask;
    child.execute = tail_pc_child;

    int saved_continuation = bender_vm.native_continuation;
    bender_vm.native_continuation = 1;
    for (int deferred = 0; deferred <= 1; deferred++) {
        caller.frame_contract = deferred ? deferred_contract : deferred_contract & ~BENDER_NATIVE_DEFER_PC;
        Bender r = make(env, "make-numeric");
        Bender args[] = {r, bender_wrap_function(leaf), bender_wrap_integer(1)};
        BenderFiber *f = bender_fiber(fn, 64, 3, args);
        assert(f);
        bender_gcroot(bender_wrap_fiber(f));
        int room = leaf->def->slotcount + BENDER_FRAME_SIZE;
        assert(room < 15);
        /* Fits the child, but not all 15 arguments staged after it returns. */
        int capacity = f->stackstart + room;
        bender_fiber_setcapacity(f, capacity);
        assert(bender_native_register(fn, &caller));
        assert(bender_native_register(leaf, &child));
        tail_pc_deferred = deferred;
        tail_pc_finalized = 0;
        Bender out;
        assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
        assert(tail_pc_finalized == 1 && f->capacity > capacity);
        equal_value(out, bender_wrap_integer(16));
        d->native_code = leaf->def->native_code = NULL;
        bender_gcunroot(bender_wrap_fiber(f));
        bender_gcunroot(r);
    }
    bender_vm.native_continuation = saved_continuation;
}
