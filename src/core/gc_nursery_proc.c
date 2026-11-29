/* AI-authored independent private process-root inventory; included by proc.c. */
#if BENDER_NURSERY_COUNT
static void bn_proc_value(BenderNurseryEmit emit, void *ctx, Bender v) {
    BenderNurseryEdge e = {BN_VALUE, v, NULL}; emit(&e, ctx);
}
void bender_nursery_proc_roots(BenderNurseryEmit emit, void *ctx, int cache, int parked, int batch) {
    if (cache) {
        for (int32_t k = 0; k < bender_cc_nproducers; k++) {
            BenderCodeCache *cc = bender_cc_producers[k];
            if (!cc || !cc->pdefs || !bender_cc_is_producer(cc)) continue;
            for (int32_t i = 0; i < cc->pcount; i++) if (cc->pdefs[i]) {
                BenderNurseryEdge e = {BN_FUNCDEF, bender_wrap_nil(), cc->pdefs[i]}; emit(&e, ctx);
            }
        }
        if (bender_cc_cdefs) for (int32_t i = 0; i < bender_cc_ccount; i++) if (bender_cc_cdefs[i]) {
            BenderNurseryEdge e = {BN_FUNCDEF, bender_wrap_nil(), bender_cc_cdefs[i]}; emit(&e, ctx);
        }
    }
    if (parked) for (BenderProcess *p = bender_parked_head; p; p = p->mailbox->park_next)
        bn_proc_value(emit, ctx, bender_wrap_abstract(p));
    if (batch && bender_spawn_batch) bn_proc_value(emit, ctx, bender_wrap_array(bender_spawn_batch));
}
void bender_nursery_proc_mailbox(BenderProcess *p, BenderNurseryEmit emit, void *ctx) {
    BenderMailbox *mb = p->mailbox;
    if (!mb) return;
    for (int32_t i = 0; i < mb->count; i++) {
        BenderMailItem *item = &mb->items[(mb->head + i) % mb->cap];
        if (!item->packed) bn_proc_value(emit, ctx, item->value);
    }
}
#endif
