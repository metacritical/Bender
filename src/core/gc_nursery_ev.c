/* AI-authored independent scheduler inventory; included by ev.c. */
#if BENDER_NURSERY_COUNT
static void bn_ev_value(BenderNurseryEmit emit, void *ctx, Bender v) {
    BenderNurseryEdge e = {BN_VALUE, v, NULL}; emit(&e, ctx);
}
void bender_nursery_ev_roots(BenderNurseryEmit emit, void *ctx, int shallow) {
    for (int32_t i = bender_vm.spawn.head; i != bender_vm.spawn.tail;
         i = (i + 1) % bender_vm.spawn.capacity) {
        BenderTask *task = &((BenderTask *)bender_vm.spawn.data)[i];
        BenderNurseryEdge e = {shallow ? BN_SHALLOW : BN_VALUE,
            bender_wrap_fiber(task->fiber), task->fiber};
        emit(&e, ctx); bn_ev_value(emit, ctx, task->value);
    }
    for (size_t i = 0; i < bender_vm.tq_count; i++) {
        BenderFiber *fs[2] = {bender_vm.tq[i].fiber, bender_vm.tq[i].curr_fiber};
        for (int j = 0; j < 2; j++) if (fs[j]) {
            BenderNurseryEdge e = {shallow ? BN_SHALLOW : BN_VALUE,
                bender_wrap_fiber(fs[j]), fs[j]}; emit(&e, ctx);
        }
    }
}
void bender_nursery_ev_edges(BenderFiber *f, BenderNurseryEmit emit, void *ctx) {
    for (BenderChanPendReg *r = f->chan_pends; r; r = r->next)
        if (r->in_queue && !r->chan_dead && !r->dead)
            bn_ev_value(emit, ctx, bender_wrap_abstract(r->chan));
}
#endif
