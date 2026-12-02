/* AI-authored closed-fixture experiment: appended only to a fresh scratch amalgamation.
 * The scheduler mutations below are adapted from pi-sum/quantum-renewal.inc. */
static BenderFiber *qt_selected, *qt_peer;
static const BenderNativeCode *qt_code;
static uint32_t qt_publication;
static uint64_t qt_code_epoch, qt_start_epoch;
static double qt_start_wakes, qt_start_runs;
static int qt_mode, qt_test, qt_injected, qt_acked, qt_collected;
static unsigned qt_last, qt_epoch_proofs, qt_peer_seen;
static unsigned qt_vm_entries, qt_trampoline_entries, qt_switch_in, qt_switch_out;
static unsigned qt_physical_parks, qt_carry_parks, qt_trampoline_parks;
static unsigned qt_refused_peer, qt_refused_timer, qt_refused_interrupt, qt_refused_fair;

enum { QT_NO_TAG, QT_TERMINAL, QT_EXTERNAL };
static int qt_tag, qt_credit_before;
enum { QT_MAX_PARKS = 1024 };
typedef struct {
    uint64_t slots[QT_SLOTS], epoch, payload, last, in;
    unsigned pc, word, sched_id, remaining, flags, status, signal, provenance;
    unsigned frame, stackstart, stacktop, tick, wakes, runs, qhead, qtail;
    unsigned prior_credit, raw_flags, gc_flags, suspend_mode, gc_suspend;
} QuietPark;
static QuietPark qt_parks[QT_MAX_PARKS];
static unsigned qt_nparks;

static void qt_record(BenderFiber *f) {
    /* Read the real published frame, never the executor's locals. No I/O or
     * allocation until after the benchmark fiber is dead. */
    if (qt_nparks >= QT_MAX_PARKS) abort();
    QuietPark *r = qt_parks + qt_nparks++;
    BenderStackFrame *fr = bender_fiber_frame(f);
    if (fr->func->def != qt_def || fr->pc != qt_def->bytecode + QT_LATCH) abort();
    r->pc = (unsigned)(fr->pc - qt_def->bytecode);
    r->word = *fr->pc;
    r->remaining = (unsigned)bender_vm.quantum_remaining;
    r->sched_id = f->sched_id;
    r->epoch = bender_vm.native_epoch - qt_start_epoch;
    r->flags = f->flags & BENDER_FIBER_FLAG_MASK;
    r->status = bender_fiber_status(f);
    r->signal = f->out_signal;
    r->payload = f->out_payload.u64;
    r->last = f->last_value.u64;
    r->in = f->in_value.u64;
    r->provenance = (unsigned)qt_tag;
    r->frame = f->frame;
    r->stackstart = f->stackstart;
    r->stacktop = f->stacktop;
    r->tick = bender_sched_tick;
    r->wakes = (unsigned)(bender_lane_probe_self()->wakes - qt_start_wakes);
    r->runs = (unsigned)(bender_lane_probe_self()->tasks_run - qt_start_runs);
    r->qhead = bender_vm.spawn.head;
    r->qtail = bender_vm.spawn.tail;
    r->prior_credit = (unsigned)qt_credit_before;
    r->raw_flags = f->flags;
    r->gc_flags = f->gc.flags;
    r->suspend_mode = f->suspend_mode;
    r->gc_suspend = bender_vm.gc_suspend;
    for (unsigned i = 0; i < QT_SLOTS; ++i) r->slots[i] = f->data[f->frame + i].u64;
}

static void qt_ack(BenderEVGenericMessage msg) {
    (void)msg;
    if (!qt_target || bender_vm.fiber || bender_vm.stackn || qt_acked || !qt_injected ||
            !bender_atomic_load_relaxed(&bender_vm.auto_suspend) ||
            bender_fiber_status(qt_target) != BENDER_STATUS_USER8 ||
            bender_fiber_frame(qt_target)->pc != qt_def->bytecode + QT_LATCH) abort();
    /* With real observers present the frame must be safe to walk. Exercise
     * the collector only on the ordinary, quiesced scheduler stack. */
    uint64_t slots[QT_SLOTS];
    for (unsigned i = 0; i < QT_SLOTS; ++i)
        slots[i] = qt_target->data[qt_target->frame + i].u64;
    bender_collect();
    if (bender_fiber_frame(qt_target)->pc != qt_def->bytecode + QT_LATCH) abort();
    for (unsigned i = 0; i < QT_SLOTS; ++i)
        if (slots[i] != qt_target->data[qt_target->frame + i].u64) abort();
    qt_collected++;
    qt_acked++;
    bender_interpreter_interrupt_handled(NULL);
}

static void qt_inject_interrupt(void) {
    BenderEVGenericMessage msg = {0};
    qt_injected++;
    bender_interpreter_interrupt(NULL);
    bender_ev_post_event(&bender_vm, qt_ack, msg);
}

void qt_before_last(BenderFiber *f) {
    if (f != qt_target || f != qt_selected || ++qt_last != 4) return;
    if (qt_test == QT_INTERRUPT) qt_inject_interrupt();
}

void qt_before_retry(BenderFiber *f, uint64_t retries) {
    if (f != qt_target || f != qt_selected || qt_test != QT_INTERRUPT_RETRY || retries != 4) return;
    if (bender_vm.quantum_remaining != QT_CREDIT || qt_tag || qt_credit_before) abort();
    qt_credit_before = bender_vm.quantum_remaining;
    qt_tag = QT_EXTERNAL;
    if (qt_mode != QT_OFF) ++qt_refused_interrupt;
    qt_inject_interrupt();
}

static int qt_guard(BenderFiber *f, int live_try) {
    if (qt_tag != QT_TERMINAL || f != qt_target || f != qt_selected ||
            bender_resume_depth != 1 || f != bender_vm.root_exit_fiber ||
            f != bender_vm.root_fiber || f != bender_vm.fiber ||
            bender_fiber_status(f) != (live_try ? BENDER_STATUS_ALIVE : BENDER_STATUS_USER8) ||
            f->resume_fiber || f->resume_ctx != &bender_vm.base_ctx ||
            f->shared_stack || f->child || f->proc || f->supervisor_channel ||
            f->ev_callback || f->interrupt_requested || f->stack_overflowed || f->suspend_mode ||
            (f->flags & BENDER_FIBER_FLAG_MASK) != (live_try ? 0u :
                 (BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP)) ||
            (f->flags & BENDER_FIBER_EV_FLAG_IN_FLIGHT) ||
            !(f->gc.flags & BENDER_FIBER_EV_GCFLAG_ROOT) ||
            (f->gc.flags & (BENDER_FIBER_EV_GCFLAG_CANCELED | BENDER_FIBER_EV_GCFLAG_SUSPENDED)) ||
            bender_vm.stackn != live_try || bender_vm.gc_suspend || bender_vm.coerce_error ||
            bender_vm.quantum != 1 || bender_vm.quantum_remaining || bender_vm.quantum_inherit ||
            !bender_vm.native_possible || native_stepping || bender_vm.profile_table ||
            bender_native_private_enabled() || bender_native_v2_attachment_fast_count() ||
            bender_vm.native_code_epoch != qt_code_epoch ||
            bender_native_registry_generation_hint() != qt_publication ||
            bender_vm.spawn.capacity < 2 || bender_runnext_fiber || bender_inbox_nslots)
        return 0;
    if (bender_atomic_load_relaxed(&bender_vm.auto_suspend)) {
        ++qt_refused_interrupt;
        return 0;
    }
    if (bender_vm.spawn.head != bender_vm.spawn.tail) {
        ++qt_refused_peer;
        return 0;
    }
    if (bender_vm.tq_count) {
        ++qt_refused_timer;
        return 0;
    }
    if (bender_atomic_load(&bender_vm.listener_count)) return 0;
    const BenderStackFrame *fr = bender_fiber_frame(f);
    if (fr->prevframe || !(fr->flags & BENDER_STACKFRAME_ENTRANCE) || fr->env ||
            fr->pc != qt_def->bytecode + QT_LATCH || !fr->func || fr->func->def != qt_def ||
            (fr->func->gc.flags & BENDER_FUNCFLAG_TRACE) || qt_def->native_code != qt_code ||
            qt_def->native_verified != qt_code || qt_def->native_verified_epoch != bender_vm.native_epoch)
        return 0;
    uint32_t period = bender_sched_fairtick();
    if (!period || period > 61 || bender_sched_tick + 1 >= period) {
        ++qt_refused_fair;
        return 0;
    }
    return 1;
}

static void qt_renew_queue(BenderFiber *f) {
    /* Real plain OK/nil wake, with the same ID advance, enqueue/dequeue,
     * suspend refcount, occupancy/runnext/task updates and quantum refill. */
    f->gc.flags |= BENDER_FIBER_EV_GCFLAG_SUSPENDED;
    bender_ev_inc_refcount();
    bender_schedule_signal(f, bender_wrap_nil(), BENDER_SIGNAL_OK);
    ++bender_sched_tick;
    BenderTask popped;
    if (bender_q_pop(&bender_vm.spawn, &popped, sizeof(popped)) || popped.fiber != f ||
            popped.expected_sched_id != f->sched_id || popped.sig != BENDER_SIGNAL_OK ||
            !bender_checktype(popped.value, BENDER_NIL)) abort();
    if (bender_runnext_streak < bender_runnext_cap()) bender_runnext_streak = 0;
    bender_lane_probe_self()->runq_now = 0;
    bender_ev_dec_refcount();
    f->gc.flags &= ~(BENDER_FIBER_EV_GCFLAG_CANCELED | BENDER_FIBER_EV_GCFLAG_SUSPENDED);
    ++bender_lane_probe_self()->tasks_run;
    bender_vm.quantum_remaining = BENDER_QUANTUM_BUDGET;
    f->last_value = popped.value;
    bender_fiber_set_status(f, BENDER_STATUS_ALIVE);
}

int qt_terminal(BenderFiber *f, BenderFuncDef *d, uint32_t *pc, int32_t before) {
    if (f != qt_target || f != qt_selected || d != qt_def) return 0;
    if (pc != d->bytecode + QT_LATCH) abort();
    bender_fiber_frame(f)->pc = pc;
    qt_credit_before = before;
    qt_tag = before == 1 && bender_vm.quantum_remaining == 0 ? QT_TERMINAL : QT_EXTERNAL;
    if (qt_last == 4 && qt_test == QT_INTERRUPT_DUE) qt_inject_interrupt();
    if (qt_last == 4 && qt_test == QT_PEER) {
        ++qt_injected;
        bender_schedule(qt_peer, bender_wrap_nil());
    }
    if (qt_last == 4 && qt_test == QT_TIMER) {
        ++qt_injected;
        BenderTimeout to = {0};
        to.when = ts_now();
        to.fiber = qt_peer;
        to.sched_id = qt_peer->sched_id;
        add_timeout(to);
    }
    if (qt_tag == QT_EXTERNAL && qt_mode != QT_OFF) ++qt_refused_interrupt;
    if (qt_mode != QT_CARRY || !qt_guard(f, 1)) return 0;

    /* Obtain the actual VM validator verdict at the proposed next epoch,
     * before consuming the scheduler wake. Only this thread can observe
     * either epoch; restore the old one for the real park publication. */
    uint64_t epoch = bender_vm.native_epoch, inline_epoch = d->native_inline_epoch;
    if (epoch == UINT64_MAX) return 0;
    ++bender_vm.native_epoch;
    int proved = bender_native_revalidate(d);
    bender_vm.native_epoch = epoch;
    if (!proved) {
        d->native_inline_epoch = inline_epoch;
        return 0;
    }

    /* Same trap state as run_vm + trampoline would publish. Keep the active,
     * untouched BenderTryState; its saved registers describe the same base
     * state as a fresh try would. No C callback is run in the admitted turn. */
    Bender nil = bender_wrap_nil();
    f->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    *bender_vm.return_reg = f->out_payload = f->last_value = f->in_value = nil;
    f->out_signal = BENDER_SIGNAL_INTERRUPT;
    f->suspend_mode = 0;
    bender_fiber_set_status(f, BENDER_SIGNAL_INTERRUPT);
    qt_record(f);
    ++qt_carry_parks;
    qt_tag = QT_NO_TAG;
    qt_credit_before = 0;
    qt_renew_queue(f);
    f->flags &= ~BENDER_FIBER_FLAG_MASK;

    /* The verified epoch now becomes live, just as on a fresh run_vm. */
    ++bender_vm.native_epoch;
    ++qt_epoch_proofs;
    return 1;
}

static int qt_trampoline_resume(BenderFiber *f) {
    if (qt_mode != QT_TRAMPOLINE || !qt_guard(f, 0)) return 0;
    qt_record(f);
    ++qt_trampoline_parks;
    qt_tag = QT_NO_TAG;
    qt_credit_before = 0;
    qt_renew_queue(f);
    bender_vmregs_save(f);
    return 1;
}

static void qt_select(BenderTask task) {
    qt_selected = task.fiber == qt_target && task.sig == BENDER_SIGNAL_OK &&
        bender_checktype(task.value, BENDER_NIL) ? qt_target : NULL;
    if (qt_peer && task.fiber == qt_peer) {
        /* The runnable task / expired timer must actually be served by the
         * normal scheduler after the fourth park, not just counted pending. */
        if (qt_physical_parks + qt_carry_parks + qt_trampoline_parks < 4) abort();
        qt_peer_seen++;
    }
}

static void qt_return(BenderFiber *f, BenderSignal sig) {
    if (f == qt_selected && sig == BENDER_SIGNAL_INTERRUPT) {
        ++qt_physical_parks;
        qt_record(f);
    }
    qt_selected = NULL;
    qt_tag = QT_NO_TAG;
    qt_credit_before = 0;
}

int qt_drive(BenderFiber *f, BenderFiber *peer, const BenderNativeCode *code, int mode, int test) {
    if (qt_target || bender_vm.fiber || bender_vm.root_fiber || bender_vm.root_exit_fiber ||
            bender_vm.stackn || bender_vm.lane_id || !bender_loop_done() ||
            bender_native_registry_count() || bender_native_v2_attachment_fast_count() ||
            bender_native_private_enabled() || bender_native_registry_generation_hint() != 0 ||
            bender_fiber_status(f) != BENDER_STATUS_NEW) abort();
    qt_def = bender_fiber_frame(f)->func->def;
    if (qt_def->native_code != code || qt_def->slotcount != QT_SLOTS ||
            qt_def->bytecode_length != QT_WORDS || qt_def->constants_length ||
            qt_def->environments_length) abort();
    qt_target = f;
    qt_peer = peer;
    qt_code = code;
    qt_mode = mode;
    qt_test = test;
    qt_publication = bender_native_registry_generation_hint();
    qt_code_epoch = bender_vm.native_code_epoch;
    qt_start_epoch = bender_vm.native_epoch;
    qt_start_wakes = bender_lane_probe_self()->wakes;
    qt_start_runs = bender_lane_probe_self()->tasks_run;
    int status = bender_loop_fiber(f);
    qt_target = qt_peer = NULL;
    if (qt_selected || qt_tag || qt_credit_before || !bender_loop_done()) abort();
    return status;
}

void qt_report(void) {
    for (unsigned i = 0; i < qt_nparks; ++i) {
        const QuietPark *r = qt_parks + i;
        printf("park %u %u %u %u %u %u %u %u %llu %u %u %u %u %u %u %u %u %016llx %016llx %016llx",
               r->pc, r->word, r->remaining, r->sched_id, r->provenance, r->flags, r->status, r->signal,
               (unsigned long long)r->epoch, r->frame, r->stackstart, r->stacktop, r->tick,
               r->wakes, r->runs, r->qhead, r->qtail, (unsigned long long)r->payload,
               (unsigned long long)r->last, (unsigned long long)r->in);
        for (unsigned j = 0; j < QT_SLOTS; ++j) printf(" %016llx", (unsigned long long)r->slots[j]);
        printf(" %u %u %u %u %u\n", r->prior_credit, r->raw_flags, r->gc_flags, r->suspend_mode, r->gc_suspend);
    }
    printf("counts %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %llu %u %u %u %u %u\n",
           qt_vm_entries, qt_trampoline_entries, qt_switch_in, qt_switch_out,
           qt_physical_parks, qt_carry_parks, qt_trampoline_parks, qt_nparks, qt_epoch_proofs,
           qt_refused_peer, qt_refused_timer, qt_refused_interrupt, qt_refused_fair, qt_injected,
           qt_acked, qt_peer_seen, (unsigned long long)(bender_vm.native_epoch - qt_start_epoch),
           (unsigned)(bender_lane_probe_self()->wakes - qt_start_wakes),
           (unsigned)(bender_lane_probe_self()->tasks_run - qt_start_runs), qt_fair_rollovers,
           qt_actual_validations, qt_collected);
}
