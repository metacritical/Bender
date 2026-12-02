/* AI-authored experiment, appended ONLY to a scratch, single-owner runtime.
 * The fixture's private entry and its authenticated due-edge tag are required;
 * public run-to-completion, nested resumes, and direct host turns cannot opt in. */
int pi_private_loop_fiber(BenderFiber *f) {
    if (pi_target || bender_vm.fiber || bender_vm.stackn || bender_vm.lane_id)
        return bender_loop_fiber(f);
    pi_target = f;
    const char *v = getenv("PI_RENEW");
    pi_enabled = v && !strcmp(v, "1");
    int status = bender_loop_fiber(f);
    pi_target = NULL;
    pi_enabled = 0;
    return status;
}

void pi_due_edge(BenderFiber *f, BenderFuncDef *d, uint32_t *pc, int32_t remaining) {
    /* Only the instrumented terminal strip calls here. It reserved all but
     * the final credit. External suspension short-circuits the decrement. */
    if (!remaining && f == pi_target && f == pi_selected) {
        pi_due_pc = pc;
        pi_due_def = d;
    }
}

static int pi_quiet_resume(BenderFiber *f) {
    uint32_t *pc = pi_due_pc;
    pi_due_pc = NULL; /* single-use provenance, even if the fast path refuses */
    if (!pc || !pi_enabled || f != pi_target || f != pi_selected ||
        bender_resume_depth != 1 || f != bender_vm.root_exit_fiber || f != bender_vm.root_fiber ||
        f != bender_vm.fiber || f->resume_fiber || f->resume_ctx != &bender_vm.base_ctx ||
        f->shared_stack || f->child || f->proc || f->supervisor_channel ||
        f->ev_callback || f->interrupt_requested || f->stack_overflowed ||
        (f->flags & BENDER_FIBER_FLAG_MASK) != (BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP) ||
        (f->flags & BENDER_FIBER_EV_FLAG_IN_FLIGHT) ||
        !(f->gc.flags & BENDER_FIBER_EV_GCFLAG_ROOT) ||
        (f->gc.flags & (BENDER_FIBER_EV_GCFLAG_CANCELED | BENDER_FIBER_EV_GCFLAG_SUSPENDED)) ||
        bender_vm.stackn || bender_vm.gc_suspend || !bender_vm.quantum || bender_vm.quantum_remaining ||
        bender_vm.quantum_inherit || native_stepping || bender_native_private_enabled() ||
        bender_native_v2_attachment_fast_count() ||
        bender_vm.spawn.head != bender_vm.spawn.tail || bender_vm.spawn.capacity < 2 ||
        bender_runnext_fiber || bender_vm.tq_count || bender_inbox_nslots ||
        bender_atomic_load(&bender_vm.listener_count) ||
        bender_atomic_load_relaxed(&bender_vm.auto_suspend)) return 0;
    BenderStackFrame *fr = bender_fiber_frame(f);
    if (fr->pc != pc || !fr->func || fr->func->def != pi_due_def) return 0;
    uint32_t period = bender_sched_fairtick();
    /* Never bypass the clock check, even if it ultimately wouldn't poll. */
    if (!period || period > 61 || bender_sched_tick + 1 >= period) return 0;
#ifdef PI_RENEW_WITNESS
    ++pi_virtual;
    if (getenv("PI_RENEW_TRACE")) pi_trace_park(f, BENDER_SIGNAL_INTERRUPT);
#endif
    /* Keep the real refcount, enqueue/pop, scheduler ID and probe updates.
     * No queue growth, timeout expiry, inbox drain or guest callback is
     * possible in this admitted fixture turn. A real turn handles rollover. */
    f->gc.flags |= BENDER_FIBER_EV_GCFLAG_SUSPENDED;
    bender_ev_inc_refcount();
    bender_schedule_signal(f, bender_wrap_nil(), BENDER_SIGNAL_OK);
    ++bender_sched_tick;
    BenderTask popped;
    if (bender_q_pop(&bender_vm.spawn, &popped, sizeof(popped)) || popped.fiber != f ||
        popped.expected_sched_id != f->sched_id) abort();
    if (bender_runnext_streak < bender_runnext_cap()) bender_runnext_streak = 0;
    bender_lane_probe_self()->runq_now = 0;
    bender_ev_dec_refcount();
    f->gc.flags &= ~(BENDER_FIBER_EV_GCFLAG_CANCELED | BENDER_FIBER_EV_GCFLAG_SUSPENDED);
    ++bender_lane_probe_self()->tasks_run;
    bender_vmregs_save(f);
    bender_vm.quantum_remaining = BENDER_QUANTUM_BUDGET;
    f->last_value = bender_wrap_nil();
    bender_fiber_set_status(f, BENDER_STATUS_ALIVE);
    /* trampoline starts a fresh try/run_vm, advances the validation epoch
     * and retries the unretired original latch on the first new credit. */
    return 1;
}
