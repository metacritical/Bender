/* AI-authored scratch-only, single-lane pi-sum replay. Compare binary streams
 * across drivers; normalize the one mutable result array by its contents. */
static FILE *pi_trace_file;
static void pi_trace_word(uint64_t v) {
    if (fwrite(&v, sizeof(v), 1, pi_trace_file) != 1) abort();
}
static void pi_trace_value(Bender x) {
    BenderType t = bender_type(x);
    pi_trace_word(t);
    if (t == BENDER_NUMBER) {
        uint64_t bits;
        double v = bender_unwrap_number(x);
        memcpy(&bits, &v, sizeof(bits));
        pi_trace_word(bits);
    } else if (t == BENDER_BOOLEAN) {
        pi_trace_word(bender_unwrap_boolean(x));
    } else if (t == BENDER_ARRAY) {
        BenderArray *a = bender_unwrap_array(x);
        if (a->count != 1 || !bender_checktype(a->data[0], BENDER_NUMBER)) abort();
        pi_trace_value(a->data[0]);
    } else if (t != BENDER_NIL) {
        abort();
    }
}
static void pi_trace_park(BenderFiber *f, BenderSignal sig) {
    if (sig != BENDER_SIGNAL_INTERRUPT || !f->frame) return;
    BenderStackFrame *fr = bender_fiber_frame(f);
    if (!fr->func || !fr->func->def->name || strcmp((const char *)fr->func->def->name, "pisum")) return;
    BenderFuncDef *d = fr->func->def;
    if (!pi_trace_file) {
        pi_trace_file = fopen(getenv("PI_TRACE_FILE"), "wb");
        if (!pi_trace_file) abort();
    }
    pi_trace_word(fr->pc - d->bytecode);
    pi_trace_word(f->sched_id);
    pi_trace_word(f->frame);
    pi_trace_word(f->stacktop);
    pi_trace_word(bender_vm.quantum_remaining);
    for (int32_t i = 0; i < d->slotcount; ++i) pi_trace_value(f->data[f->frame + i]);
}
