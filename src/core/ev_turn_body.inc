    bender_expire_timeouts();
    /* P2 C lane inbox: drain this lane's control channel (spawns,
     * cross-lane messages, kills) with no fiber running. */
    bender_proc_inbox_drain();
    /* Implicit lane-pool lifetime: if the driven root fiber has completed and
     * no script work is queued, any lanes the script started must not pin the
     * process forever -- a program's last form is its program's end. Stop
     * them here, BEFORE the poll below blocks in kevent on their liveness
     * references. Only normal completion triggers this (DEAD); embedders
     * that manage teardown explicitly are unaffected, and proc/lanes-stop
     * remains the manual equivalent. */
    if (NULL != bender_vm.root_exit_fiber &&
            BENDER_STATUS_DEAD == bender_fiber_status(bender_vm.root_exit_fiber) &&
            bender_vm.spawn.head == bender_vm.spawn.tail &&
            0 == bender_vm.tq_count) {
        extern void bender_proc_lanes_stop_all(void);
        bender_proc_lanes_stop_all();
        bender_vm.root_exit_fiber = NULL; /* one shot */
    }

    /* Run scheduled fibers unless interrupts need to be handled. */
    while (bender_vm.spawn.head != bender_vm.spawn.tail) {
        /* Don't run until all interrupts have been marked as handled by calling bender_interpreter_interrupt_handled */
        if (bender_vm_quiesce_pending()) break;
        uint32_t fair_period = bender_sched_fairtick();
        if (0 != fair_period && ++bender_sched_tick >= fair_period) {
            bender_sched_tick = 0;
            if (bender_probe_now_ns() - bender_sched_last_poll_ns >= BENDER_SCHED_FAIR_NS) {
                bender_lane_probe_self()->fair_ticks += 1;
                bender_loop1_poll_now(); /* stamps bender_sched_last_poll_ns */
                bender_proc_inbox_drain();
                /* Whatever the tick queued is at the tail: the next
                 * runnext handoff goes behind it (streak cap above). */
                if (0 != bender_runnext_cap()) bender_runnext_streak = bender_runnext_cap();
            }
        }
        BenderTask task = {NULL, bender_wrap_nil(), BENDER_SIGNAL_OK, 0};
        bender_q_pop(&bender_vm.spawn, &task, sizeof(task));
        int inherit = 0;
        if (NULL != bender_runnext_fiber && task.fiber == bender_runnext_fiber) {
            inherit = (task.expected_sched_id == bender_runnext_sched);
            bender_runnext_fiber = NULL;
        } else {
            /* A task that is not the run-next ran: the tail is moving. */
            if (bender_runnext_streak < bender_runnext_cap()) bender_runnext_streak = 0;
        }
        {
            /* P0 occupancy probe: depth left behind by this pop. */
            BenderLaneProbe *rq = bender_lane_probe_self();
            double depth = (double) bender_q_count(&bender_vm.spawn);
            rq->runq_now = depth;
            if (depth > rq->runq_max) rq->runq_max = depth;
        }
        if (task.fiber->gc.flags & BENDER_FIBER_EV_GCFLAG_SUSPENDED) bender_ev_dec_refcount();
        task.fiber->gc.flags &= ~(BENDER_FIBER_EV_GCFLAG_CANCELED | BENDER_FIBER_EV_GCFLAG_SUSPENDED);
        if (task.expected_sched_id != task.fiber->sched_id) continue;
        Bender res;
        bender_lane_probe_self()->tasks_run += 1;
        /* AI-authored automatic quantum: dormant (no expiry at all) while
         * this owned turn finds nothing else pending, armed otherwise. */
        bender_quantum_auto_turn(owned);
        /* M4b-2 quantum driver: budget is granted per resume inside
         * bender_continue_no_check (covers loop-scheduled and direct
         * runs alike), so every run below starts full. Off = existing
         * behavior exact. */
        if (inherit && bender_vm.quantum) {
            /* P2 runnext: share the previous task's slice (>= 1 poll, so an
             * exhausted slice yields at the receiver's first poll). */
            int32_t left = bender_vm.quantum_remaining;
            /* A dormant sender's left-over is not a slice: cap at one. */
            if (left > BENDER_QUANTUM_BUDGET) left = BENDER_QUANTUM_BUDGET;
            bender_vm.quantum_inherit = left > 0 ? left : 1;
            bender_lane_probe_self()->handoff_inherits += 1;
        }
        /* AI-authored: arm the uncontested quantum refill for exactly this
         * top-level resume (quantum_refill.c checks everything else). */
        bender_qrefill_armed = (owned && NULL == bender_vm.fiber) ? task.fiber : NULL;
        BenderSignal sig = bender_continue_signal(task.fiber, task.value, &res, task.sig);
        bender_qrefill_armed = NULL;
        bender_vm.quantum_inherit = 0;
        /* M4b quantum yield: the fiber WILL be re-queued below (same
         * signal, budget exhausted). It must bypass the completion
         * cleanup -- the minor frees the fiber's young nursery, and a
         * re-queued fiber would resume onto freed data (the density
         * UAF: status USER9, data poisoned, walked by later marks). */
        int quantum_yield = (sig == BENDER_SIGNAL_INTERRUPT) &&
            bender_vm.quantum && !bender_vm_quiesce_pending();
        if (!bender_fiber_can_resume(task.fiber) && !quantum_yield) {
            bender_table_remove(&bender_vm.active_tasks, bender_wrap_fiber(task.fiber));
            /* P3.5c: a completed proc retires its mailbox (go quiet so
             * later sends drop silently, Erlang parity). Completed
             * fibers hold no self-pendings (recv is own-mailbox only),
             * so no purge is needed — only the flag. All objects are
             * listed-valid here (mid-mutator, pre-sweep). */
            if (NULL != task.fiber->proc) bender_lane_probe_self()->procs_done += 1;
            /* P1: O(1) deregistration at death -- leave this VM's lane
             * registry and free the directory slot (generation bump), so
             * every handle to this proc, on any VM, reads dead from now on.
             * Event-driven, never a scan (proc-spawn-scaling.md:87-99). */
            if (NULL != task.fiber->proc) {
                bender_proc_retire(task.fiber->proc, sig == BENDER_SIGNAL_OK);
            }
            if (NULL != task.fiber->proc && NULL != task.fiber->proc->mbox) {
                bender_channel_set_proc_alive(task.fiber->proc->mbox, 0);
            }
            /* P2: drop queued messages, wake blocked senders. */
            if (NULL != task.fiber->proc) bender_proc_mailbox_retire(task.fiber->proc);
            /* Phase 1 density: one final own-heap minor at completion.
             * The global minor no longer walks fibers' lists (the 1M
             * quadratic), so a dead fiber's young garbage frees HERE —
             * O(own), at the completion boundary where the stack is
             * final and consistent. Parked-forever fibers are the only
             * deferred case (bounded by their real working set). */
            /* P3a: a proc that never attached (below BENDER_GC_ATTACH_BYTES,
             * not strict) skips it. Its objects sit on shared pages or on
             * construction pages, so the minor rarely frees anything, and
             * when it does find a candidate it marks the proc's whole world:
             * on one VM that is the rest of a captured-handle chain, which
             * made the local wave O(N^2). Skipping a collection never frees
             * anything early; the garbage waits for a global collection
             * (gmp-scheduler-design.md §16.3, option C). */
            if (BENDER_GC_SCOPED_NARROW != bender_gc_scoped_mode()) {
                /* Scoped collections mark the full root set now (gc.c
                 * bender_gc_scoped_mode), O(live) each: far too much once
                 * per death. The dead fiber's blocks go to the global lists
                 * and its nursery to the global young bytes, so global
                 * collections reclaim them. */
                bender_fiber_gc_retire_lists(task.fiber);
                bender_lane_probe_self()->cm_skipped += 1;
            } else if (bender_gc_fiber_unattached(task.fiber)) {
                bender_lane_probe_self()->cm_skipped += 1;
            } else {
                /* P0 probe: count and time this completion minor by outcome
                 * (proc/lanes-stats :lanes). Single writer: this lane. */
                uint64_t cm_t0 = bender_probe_now_ns();
                bender_fiber_minor_last_kind = 0;
                bender_collect_fiber_minor(task.fiber);
                double cm_ns = (double) (bender_probe_now_ns() - cm_t0);
                BenderLaneProbe *pr = bender_lane_probe_self();
                switch (bender_fiber_minor_last_kind) {
                    case 1: pr->cm_nothing += 1; pr->cm_ns_nothing += cm_ns; break;
                    case 2: pr->cm_work += 1; pr->cm_ns_work += cm_ns; break;
                    default: pr->cm_global += 1; pr->cm_ns_global += cm_ns; break;
                }
            }
        }
        void *sv = task.fiber->supervisor_channel;
        int is_suspended = sig == BENDER_SIGNAL_EVENT || sig == BENDER_SIGNAL_YIELD || sig == BENDER_SIGNAL_INTERRUPT;
        if (is_suspended) {
            task.fiber->gc.flags |= BENDER_FIBER_EV_GCFLAG_SUSPENDED;
            bender_ev_inc_refcount();
        }
        if (sig == BENDER_SIGNAL_INTERRUPT && bender_vm.quantum &&
                !bender_vm_quiesce_pending()) {
            /* Budget exhausted (not external quiesce — that leaves
             * auto_suspend set): re-queue at the back with the original
             * wake value/signal (transparent deferral — takes/sleeps
             * already materialized before any poll could fire) and BREAK
             * to event polling (not continue: a re-queued hog would
             * otherwise starve timers/channel-polling forever — the
             * spawn queue never drains). No supervisor event: nothing
             * completed. Resume value ignored via RESUME_NO_USEVAL. */
            /* Re-queue transparently. The wake signal has ALREADY been
             * consumed by the resume above: re-arming it would replay a
             * BENDER_SIGNAL_ERROR into the fiber's next resume, and once
             * bender_continue_signal has smuggled that error into the status
             * bits it is re-raised on every later turn. Under quanta that
             * turned one expired deadline into a permanently replaying
             * "timeout" that surfaced in unrelated arithmetic (and, for
             * BENDER_SIGNAL_OK, could overwrite a real wake value). Resume
             * with a plain OK and no value. */
#ifdef BENDER_ROOT_TURN_BODY
            uncontested = bender_vm.spawn.head == bender_vm.spawn.tail;
#endif
            bender_schedule_signal(task.fiber, bender_wrap_nil(), BENDER_SIGNAL_OK);
            break;
        }
        if (NULL == sv) {
            if (!is_suspended) {
                bender_stacktrace_ext(task.fiber, res, "");
            }
        } else if (sig == BENDER_SIGNAL_OK || (task.fiber->flags & (1 << sig))) {
            BenderChannel *chan = bender_channel_unwrap(sv);
            bender_channel_push(chan, make_supervisor_event(bender_signal_names[sig],
                    task.fiber, chan->is_threaded), 2);
        } else if (!is_suspended) {
            bender_stacktrace_ext(task.fiber, res, "");
        }
        if (sig == BENDER_SIGNAL_INTERRUPT) {
            return task.fiber;
        }
    }

    /* Poll for events. A non-blocking turn still samples ready I/O, but with
     * a zero deadline so the OS can never delay the caller. */
    if (bender_vm.tq_count || bender_atomic_load(&bender_vm.listener_count)) {
        BenderTimeout to;
        memset(&to, 0, sizeof(to));
        int has_timeout;
        /* Drop timeouts that are no longer needed */
        while ((has_timeout = peek_timeout(&to))) {
            if (to.curr_fiber != NULL) {
                if (!bender_fiber_can_resume(to.curr_fiber)) {
                    pop_timeout(0);
                    bender_table_remove(&bender_vm.active_tasks, bender_wrap_fiber(to.curr_fiber));
                    handle_timeout_worker(to, 1);
                    continue;
                }
            } else if (to.fiber->sched_id != to.sched_id) {
                pop_timeout(0);
                handle_timeout_worker(to, 1);
                continue;
            }
            break;
        }
        /* Run polling implementation only if pending timeouts or pending events.
         * M4b-2: under quanta with runnable tasks queued (and no external
         * quiesce pending), never block here — a re-queued quantum would
         * otherwise stall till the next deadline despite ready work.
         * Expired timers above were already serviced without blocking,
         * and the loop re-enters spawn immediately. Quantum off, or
         * external quiesce active: identical to before. */
        int quanta_skip = bender_vm.quantum && !bender_vm_quiesce_pending() &&
                          bender_vm.spawn.head != bender_vm.spawn.tail;
        if (quanta_skip && bender_quantum_auto_sample_posts()) {
            /* AI-authored automatic quantum: the yielding task is the only
             * runnable one and an event was posted to this VM (cross-thread
             * delivery, signal, inbox wakeup). Sample it now with a zero
             * deadline, as the fairness tick would, so a delivery that armed
             * a dormant hog is served within one budget. */
            bender_loop1_poll_now();
            bender_proc_inbox_drain();
        } else if ((bender_vm.tq_count || bender_atomic_load(&bender_vm.listener_count)) &&
                !quanta_skip) {
            /* While a driven root fiber exists, poll with a bounded deadline
             * instead of blocking indefinitely: the root may complete while
             * we sleep, and its death must be observable so implicitly
             * started lanes can be stopped (a program's last form is its
             * program's end). 50ms sampling is invisible next to any real
             * event and only applies while the root fiber is still tracked. */
            BenderTimestamp bound = to.when;
            /* P2 inbox wakeup fix (proc.c bender_p2_inbox_recheck_on): drain
             * once more before a wait that may block, so a ctl whose wakeup
             * was consumed by a poll inside a task is not slept on. Work it
             * made runnable runs first; the loop comes back here after. */
            extern int bender_p2_inbox_recheck_on(void);
            extern int bender_proc_inbox_pending(void);
            int skip_poll = 0;
            if (bender_p2_inbox_recheck_on() && bender_proc_inbox_pending()) {
                int32_t before = bender_q_count(&bender_vm.spawn);
                bender_proc_inbox_drain();
                /* Only work this drain queued skips the wait: a queue left
                 * non-empty by an auto-suspend break must still poll. */
                skip_poll = (bender_q_count(&bender_vm.spawn) > before);
            }
            if (skip_poll) {
                /* runnable work queued by the drain */
            } else if (NULL != bender_vm.root_exit_fiber) {
                BenderTimestamp now = ts_now();
                BenderTimestamp horizon = ts_delta(now, 0.05);
                if (!has_timeout || bound > horizon) bound = horizon;
                bender_lane_probe_self()->polls += 1;
                bender_loop1_impl(1, bound);
            } else {
                bender_lane_probe_self()->polls += 1;
                bender_loop1_impl(has_timeout, bound);
            }
            if (!skip_poll) bender_sched_last_poll_ns = bender_probe_now_ns();
        }
    }

#ifdef BENDER_ROOT_TURN_BODY
    /* The normal poll epilogue has run. Queued work proves the loop is not
     * done, so a sole quantum yield can restart the full turn in this frame. */
    if (drive > 0 && uncontested && bender_vm.spawn.head != bender_vm.spawn.tail && drive--) {
        goto bender_next_turn;
    }
#endif
    /* No fiber was interrupted */
    return NULL;
