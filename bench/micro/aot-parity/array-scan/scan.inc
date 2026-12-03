/* AI-authored local C lowering; @parameters@ are compiler-proved operands. */
static inline int ascan_@id@(BenderVM *v, BenderFuncDef *d, Bender *s,
                            uint32_t **pc, uint32_t *h) {
    /* Certify only the default FP environment; preserve signaling/special
     * comparison behavior in the VM. No arithmetic conversion of payloads. */
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    if (fpcr || ((bender_u64(s[@pivot@]) >> 52) & 2047u) == 2047u ||
        ((bender_u64(s[@idx@]) >> 52) & 2047u) == 2047u ||
        !bender_checktype(s[@array@], BENDER_ARRAY) || !bender_checkint(s[@idx@]) ||
        !bender_checktype(s[@pivot@], BENDER_NUMBER)) return 0;
    const double limit = bender_unwrap_number(s[@pivot@]);
    BenderArray *a = bender_unwrap_array(s[@array@]);
    int64_t i = bender_unwrap_integer(s[@idx@]);
    for (;;) {
        /* Refuse BEFORE consuming the call poll. Slots are already current
         * even if this happens after a completed iteration of this scan. */
        if (i < 0 || i >= a->count) { AS_HIT(@id@, bounds); return 0; }
        if (vm_poll_at(v, 1)) { AS_HIT(@id@, park_read); *pc = h; return 2; }
        bender_stack_frame(s)->pc = h;
        Bender x = a->data[i];
        s[@elem@] = x;
        AS_HIT(@id@, reads);
        if (!bender_checktype(x, BENDER_NUMBER) || ((bender_u64(x) >> 52) & 2047u) == 2047u) {
            AS_HIT(@id@, slow_cmp); *pc = h + 1; return 1;
        }
        int keep = bender_unwrap_number(x) @cmp@ limit;
        s[@test@] = bender_wrap_boolean(keep);
        if (!keep) { *pc = h + 5; return 1; }
        i += @delta@;
        s[@idx@] = bender_wrap_number((double)i);
        if (vm_poll_at(v, 1)) { AS_HIT(@id@, park_jump); *pc = h + 4; return 2; }
        AS_HIT(@id@, jumps);
        /* The ordinary VM probes lazy attachment after a taken backedge.
         * If publication changed mid-scan, hand off at the next loop head
         * without retrying the committed jump or carrying an array pointer. */
        if (v->native_possible && !d->native_code &&
                d->native_attach_gen != bender_native_registry_generation_hint()) {
            bender_native_attach_recheck(d);
            *pc = h;
            return 1;
        }
    }
}
