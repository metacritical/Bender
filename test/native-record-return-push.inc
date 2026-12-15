/* AI-authored: a real child return followed by growth during argument
 * staging. No other checkpoint may commit CALL+1 to the caller frame. */
extern int bender_native_direct_edges;
extern int bender_native_edge_call(BenderFiber *, Bender, int32_t, uint32_t *,
                                   uint32_t **, BenderNativeStep *);
static int return_push_call, return_push_edge;

static BenderNativeStep return_push_entry(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    if (*pc == d->bytecode + return_push_call) {
        BenderNativeStep step;
        uint32_t *next = NULL;
        assert(f->stacktop - f->stackstart == 2);
        Bender callee = f->data[f->frame + (**pc >> 16)];
        return_push_edge = bender_native_edge_call(f, callee, 2, *pc, &next, &step);
        assert(return_push_edge == 1 || return_push_edge == 3);
        *pc = next;
        if (return_push_edge == 3) return step;
    }
    return RETURN_PUSH_CODE.execute(f, d, pc);
}

static void return_push_cases(BenderTable *env) {
    static StoreGcNative caller, child;
    BenderFunction *fn = lookup(env, "return-then-push");
    BenderFunction *leaf = lookup(env, "push-child");
    BenderFuncDef *d = fn->def;
    assert(d->bytecode_length < 64 && leaf->def->bytecode_length < 64);
    return_push_call = 0;
    while (return_push_call < d->bytecode_length && (d->bytecode[return_push_call] & 255) != JOP_CALL)
        return_push_call++;
    assert(return_push_call < d->bytecode_length);
    caller.code = RETURN_PUSH_CODE;
    assert(caller.code.frame_contract == BENDER_NATIVE_DEFER_PC);
    caller.mask = ((UINT64_C(1) << d->bytecode_length) - 1) & (UINT64_MAX << return_push_call);
    caller.code.region_mask = &caller.mask;
    caller.code.execute = return_push_entry;
    child.code = PUSH_CHILD_CODE;
    child.mask = (UINT64_C(1) << leaf->def->bytecode_length) - 1;
    child.code.region_mask = &child.mask;
    BenderNativeCode invalid = caller.code;
    invalid.frame_contract |= 4u;
    assert(!bender_native_matches(d, &invalid));
    int saved_edges = bender_native_direct_edges;
    for (int mode = 0; mode < 3; mode++) {
        d->native_code = leaf->def->native_code = NULL;
        Bender r = make(env, "make-numeric");
        Bender args[] = {r, bender_wrap_function(leaf), bender_wrap_integer(1)};
        BenderFiber *f = bender_fiber(fn, 64, 3, args);
        assert(f);
        bender_gcroot(bender_wrap_fiber(f));
        int room = leaf->def->slotcount + BENDER_FRAME_SIZE;
        assert(room < 15);
        bender_fiber_setcapacity(f, f->stackstart + room);
        bender_collect();
        if (mode) {
            assert(bender_native_register(fn, &caller.code));
            assert(bender_native_register(leaf, &child.code));
        }
        bender_native_direct_edges = mode == 2;
        return_push_edge = 0;
        store_gc.fiber = f;
        store_gc.caller = fn;
        store_gc.record = r;
        store_gc.key = bender_ckeywordv("real");
        store_gc.array = NULL;
        store_gc.count = 0;
        (void)bender_abstract(&store_gc_observer, 1);
        bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024 - 1;
        bender_vm.quantum = 1;
        bender_vm.quantum_inherit = 3;
        Bender out;
        assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
        store_gc.fiber = NULL;
        fprintf(stderr, "return-push mode=%d edge=%d collections=%d PC=%d pending=%d budget=%d\n",
                mode, return_push_edge, store_gc.count, store_gc.pc, store_gc.pending, store_gc.budget);
        assert(return_push_edge == (mode == 0 ? 0 : mode == 1 ? 3 : 1));
        assert(store_gc.count == 1 && store_gc.pc == return_push_call);
        assert(store_gc.pending == (room / 3 + 1) * 3 && store_gc.budget == 1);
        assert(f->stacktop - f->stackstart == 15 && (*bender_fiber_frame(f)->pc & 255) == JOP_CALL);
        bender_vm.quantum_inherit = 16;
        assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
        equal_value(out, bender_wrap_integer(15));
        bender_vm.quantum = bender_vm.quantum_inherit = 0;
        bender_gcunroot(bender_wrap_fiber(f));
        bender_gcunroot(r);
    }
    bender_native_direct_edges = saved_edges;
    d->native_code = leaf->def->native_code = NULL;
}
