# P2 handoff (state at 7a5a7f84)

P2 is "mailbox + C inbox + runq" in
[gmp-scheduler-design.md](gmp-scheduler-design.md) §5 and the P2 row of §11.
This page covers what P1 left in place, the rules the reviews established, and
how to measure. Line numbers refer to 7a5a7f84. P = `src/core/proc.c`,
E = `src/core/ev.c`, B = `src/boot/boot.ben`.

## 1. Architecture after P1

**Pid directory** (P:94-390, design §7).

- **Pid layout.** `pid = origin:8 | slot:24 | gen:32`. The serial is
  `gen*2^24 + slot`, and it is the N in `<pid L.N>`.
- **Shards.** There are 66 shards (P:94): 0 is the main VM, 1..64 are worker
  lanes, and 65 (P:98) is any VM that is neither, i.e. ev/thread workers.
  - Shard-65 procs are never routed. They are reached on their own VM or
    through a tuple that carries their mailbox.
- **Slots and locking.** A slot is one 64-bit word {gen, lane, exit-kind}
  (P:114), read with one acquire load. Shard mutexes are static, and
  allocation and free take them.
- **Calls.**

| call | where | notes |
|---|---|---|
| `bender_pid_alloc(origin, lane)` | P:172 | reserve |
| `bender_pid_lane(pid)` | P:215 | live lane, or -1 |
| `bender_pid_free(pid, kind)` | P:253 | idempotent |
| `bender_pid_sweep_worker_lanes` | P:291 | runs at lanes-stop |
| `bender_pid_ctl_for(lane)` | P:336 | lane-id → ctl table |
| `bender_pid_publish_ctl` | P:379 | publishes and pins (exported) |
| `bender_pid_retire_ctl` | P:351 | records a stopped pool's ctls |
| `bender_self_lane()` | P:1506 | Bender: `proc/self-lane`, P:1805 |
| `bender_proc_mark_thread_vm` | P:388 | called at E:4431 |

- **Lane registry.** This is the per-VM table `bender_lane_local`: serial →
  live local proc.
  - Insert with `bender_lane_registry_put` (P:1529), which refuses dead procs;
    look up with `_get` (P:1550).
  - Routed spawns are registered at construction (`proc/lane-spawn`,
    P:1742). Other procs are registered when they hand out a tuple
    (`bender_proc_local_tuple`, P:1605).
- **Retirement is O(1) at death.** `bender_proc_retire` (P:1569) is called
  from the completion hook at E:2681. It removes the registry entry and frees
  the slot, recording the exit kind for late monitors (`proc/lane-exit`,
  P:1581).
  - A VM that exits retires its still-live procs (E:933, P:1564).

**Spawn.** `bender_proc_spawn_routed` (P:1403):
- a mutable capture gives local placement (P:1420);
- otherwise it picks a lane by affinity (`bender_proc_find_pid_lane`,
  P:1047) or round-robin;
- it reserves the pid in the target shard and runs
  `bender_proc_spawn_routed_send` (P:1299) under a C try, which frees the pid
  if that panics.

A parked `[:proc-spawn-write ...]` carries a `BenderSpawnGuard` (P:1280). The
boot wrapper at B:3652 commits it; if the give is canceled, the guard frees
the pid when it is collected. The lane builds the proc under the reserved pid
in `proc/lane-spawn` (P:1742), behind a C error guard.

**Send routing.** `cfun_proc_send` is at P:3187 and `bender_proc_send_pid` at
P:3146. `bender_proc_target_pid` (P:3091) decides which tuples are ours.
1. **Local object.** Deliver to its mbox unless its fiber has finished (the
   object's own state decides, not the directory).
2. **Handle or our tuple.** Check the directory first; a dead pid is dropped
   silently. Then:
   - lane == self lane: registry → mbox;
   - lane 65: the tuple's carried mailbox;
   - otherwise `[:proc-fwd serial msg]` to `bender_pid_ctl_for(lane)`.
3. **Foreign tuple** (tasklets, `examples/proc-lane.ben`): use the carried
   channel, as before P1.

`proc/kill` (P:3314) and `monitor-chan` (`examples/proc.ben`) route the same
way. A tuple counts as local when its lane equals `proc/self-lane`.
`proc/alive?` (B:3905) is a directory read.

**Lane dispatcher.** `proc/lane-worker` (B:3777) is a Bender loop on the
lane ctl. Its ops:

| op | where | action |
|---|---|---|
| `:spawn` | — | → `proc/lane-spawn` |
| `:spawn-batch` | B:3833 | buffers go straight to C |
| `:proc-fwd` / `:deliver` | B:3840 | lane-lookup, then `proc/send` |
| `:proc-monitor` | B:3848 | answers `:noproc` or an exit kind from the slot |
| `:kill` | B:3869 | kills the local proc |
| `:alive-query` | — | legacy |
| `:overflow` / `:pull` | — | dead code: `:steal` is refused |
| `:stop` | B:3878 | worker lanes only: wake every live proc (`proc/lane-locals`, B:3889, P:1816), then exit |

- **Stragglers.** lanes-stop joins each worker with a 2 s grace
  (P:452) and detaches stragglers. It then sweeps the directory
  (P:2402 onward), so a straggler lane wakes procs whose pids are already
  dead. That works because the local-object rule in step 1 above ignores the
  directory.

**Code cache on the ctl.**
- Producer: `bender_code_cache_emit` (P:654).
- Ack-gated REFs: see the comment at P:470-485.
- Foreign-pop refusal: `bender_code_cache_may_pop` (P:713), checked at
  E:2001.
- It hooks in through `bender_chan_pack`/`unpack` on the lane ctl.

**Spawn batch** (only when `BENDER_SPAWN_BATCH`>1). The batch is pushed by
`bender_spawn_batch_push` (P:1229) and flushed by `_flush_for` (P:1247).
Flush triggers:
- `bender_await` (E:948);
- any threaded channel push (E:1896);
- a non-threaded push to the batch ctl itself.

**One pool per process.** `bender_pool_owner_taken` (P:1920) is set by CAS in
`bender_lanes_start_impl` (P:1922) and cleared at stop.

## 2. Invariants P2 must keep

1. **Code-cache REFs are sent only after the lane acknowledged the DEFINE**
   (P:470-485), and a REF miss is fatal. Only the owning lane, or the live
   pool owner, may pop a cached ctl (P:713, E:2001).
2. **Never hold a channel lock across marshal or a possible panic.** The pack
   marshals under the lock inside a C try (E:1726, 5d05e242). Breaking this
   wedged a lane after one bad spawn.
3. **No Bender `try`/`protect` around C proc construction or dispatcher
   ops.** The nested fiber owns everything allocated inside it and frees it at
   the end, which caused a use-after-free in the GC (seen in
   suite-lanes under GC). Use `bender_try` in C.
4. **Reservation guards.** Every path that reserves a pid frees it on panic,
   on a canceled write, or on a failed construction.
5. **FIFO behind the spawn.** A send to a routed proc whose `[:spawn]` is
   still queued goes to the same ctl after it. Any cross-VM push flushes the
   pending batch first. A C inbox must preserve per-sender FIFO and
   spawn-before-message.
6. **Owner-0 barrier rule** (0f9e4264, gc.c:2462). A store into a
   shared/mixed (owner-0) container is recorded under the *value's* owner.
   Code-cache funcdef pages are pinned mixed (gc.c:1572-1638).
7. **Fairness tick.** Every 61 tasks the loop checks the clock and polls with
   a zero timeout, at most once per ms (E:2592-2634;
   `BENDER_SCHED_FAIRTICK=0` turns it off). If runnext inherits the quantum,
   the tick must still run.
8. **Generation retirement.** A slot whose gen reaches 2^29-1 is retired, not
   reused, so serials never repeat. Tested with `proc/debug-pid-force-gen`.
9. **Local proc objects refuse to marshal** (P:2702). The `lane` field is
   the local/remote discriminator at about 20 sites, as are the monitor and
   sup paths on the object. Lane-0 procs are reachable through their tuple
   instead. Changing this is part of the open items.
10. **Lane ctls are pinned for process life** (exported) and never reused, so
    racing senders and retired-ctl tuples stay valid.

## 3. P2 scope: where to change, and known traps

| item | sites | notes / traps |
|---|---|---|
| **Dedicated mailbox**: lock-free same-lane, MPSC cross-lane | `BenderProcess.mbox` (`src/core/proc.h`); `bender_proc_ensure_mbox` P:2590; recv P:3262; send P:3146; `cancel_reader` in kill P:3314; mark P:2599; `bender_channel_set_proc_alive` E:2684 | Today the mbox is a threaded channel (mutex plus marshal on every push, including same-lane). `proc_alive` is write-only, so sends to a dead local proc still enqueue. Lane-65 tuples carry the mbox: keep a deliverable face, or route lane 65 differently. |
| **C lane inbox** replacing `proc/lane-worker` | B:3777-3894; `bender_lanes_start_impl` launches the worker function (P:1922); ops in the table above | This removes the dispatcher-fiber scoped minors: one of them is 933 ms at 1M under CC-on, see `bench/results/code-cache-e79472dd/attribution/stall/`. Keep the `:stop` wake of every live proc on worker lanes only: lane 0 must not deliver `:lane-stop` to main procs. Keep lanes-stop's join grace and the straggler path. Monitor reapers currently run as `ev/go` in boot. |
| **runnext / direct handoff** | `bender_loop1` E:2612; `bender_schedule_general` (E:~740); quantum refill in vm.c | Inherit the quantum (design §5 step 2). The fairness tick (invariant 7) must still fire. |
| **recv fast path** | P:3262 (`bender_channel_pop` then `bender_await` even when a message is ready) | With a non-empty mailbox, return without a yield. The quantum still counts down. |
| **EVFILT_USER / eventfd wake** | `bender_ev_post_event` E:3500; self-pipe abort at E:3582; setup E:3116/3308/3467; the drain-every-4/16-spawns workaround at P:1440-1460 | The self-pipe holds about 341 events on macOS. The drain-and-retry in `bender_spawn_batch_push` (P:1229) exists only because of it. |
| **Parked fibers not gcrooted** | pending readers gcroot their fiber (E:1795, E:1940); `bender_gcunroot` is a linear scan (gc.c:3850) | §14: only LIFO wake order is cheap today. Root through proc → slot instead. |

**Placement traps** (tests silently land on lane 0):
- A **top-level `def`** captured by a closure is a funcdef constant, not an
  upvalue, so it gives **no affinity**. Capture through a `defn` parameter.
- A closure captures its **whole enclosing frame**. If that frame holds a
  mutable value (a `seq` result array, a table), the spawn is placed locally
  (P:1420). Build spawners in small `defn`s, and assert `proc/lane`.
- A proc spawned by a proc on a worker lane is local to that lane and is
  **never registered**.
- A **main-VM proc left parked in `recv`** keeps the program alive after
  lanes-stop. Lane 0 does not wake it, which matches pre-P1. Tests must free
  such procs explicitly.

## 4. Test and benchmark protocol

- **Build:** `make -j12` with every `BENDER*`/`JANET*` variable unset.
- **Suite runs:** run each suite under `BENDER_LANES` unset, `0` and `2`, with
  a hard alarm (`perl -e 'alarm N; exec @ARGV' ...`). **Check the exit code**:
  "Finished … passed" followed by a hang at exit is a failure. The runner
  pattern is `tmp/runsuites2.sh` (scratch; recreate it).
- **make test:** set `XDG_CACHE_HOME=$PWD/tmp/<name>/xdg`, because the sandbox
  can't write `~/.cache`. Profile-merge lines go to stderr, so a child-process
  test must parse only the child's stdout.
- **check-lanes:** `python3 tools/check-lanes.py --output tmp/<globally-unique-name>`.
  Reusing a name raises FileExistsError.
- **Load gate:** read load1 before every timed run. Above 6, wait up to 5 min;
  if it is still high, run anyway, flag the run and exclude it from medians.
  Never time anything concurrently with builds or suites.
- **Baselines:** `git worktree add tmp/wt-<sha> <sha>`, build there, then copy
  the binary to `tmp/<name>/bender` so later builds can't change it. The P2
  baseline is **7a5a7f84**; no baseline worktree is kept.
- **Benchmarks.** P2 gates: wave ≤ 0.6 µs/hop after construction, and
  cross-lane ≤ 2× same-lane.

| benchmark | how / where |
|---|---|
| `bench/cross-runtime/wave.ben` and `wave-fenced.ben` | 1M, `BENDER_LANES=11`, ≥ 3 alternating reps; runner pattern in `bench/results/pid-directory-7746a1fd/run.py` |
| Attribution probes | `bench/results/code-cache-e79472dd/attribution/stall/wave-stall-probe.ben`; `BENDER_GC_MAJOR_LOG=1` |
| 1M density | `test/lanes-1m-regression.ben`: 4 lanes, must exit 0 (about 18 s); peak RSS with `/usr/bin/time -l`, since `ps` is blocked |
| rss-flat | `bench/results/pid-review-gates/rss-flat.ben` at 100K/200K/400K |
| Suites | `test/suite-sched-fairness.ben`, `test/suite-pid-stress.ben`, `test/suite-pid-*.ben` |
| Same-lane / cross-lane ping-pong | `bench/lanes-comms.ben 200000 2000` |
| ctl-refcount probe | `bench/results/pid-directory-7746a1fd/ctl-refcount-probe.c`, linked against `build/libbender.a`; must stay at +0 |
| Shell hook | the harness blocks shell command text containing the word for a software rollout; read such paths with the Read tool and keep the word out of commit messages |

## 5. Open items carried forward

- **Named-registry eager removal at death.** `proc/whereis` still cleans up
  lazily (proc.c, `proc/register`/`whereis`). It needs a
  `proc->reg_name` back-pointer that is cleared in `bender_proc_retire`.
- **Local proc objects marshalling as handles.** The directory makes this
  safe in principle, but the `lane` local/remote discriminator, `proc/monitor`
  and `sup-of` all assume the object. This fits naturally with the P2
  mailbox.
- **Lock-free owner free-stack plus an MPSC return stack** (design §7) to
  replace the shard mutexes, needed before P4 stealing. Today alloc and free
  take a mutex on every spawn and death. Every reader already uses one
  acquire load of the slot word.
- **GC major-trigger policy.** `gc_interval + live_blocks*1024` (vm.c:307)
  aliases at 1M: CC-on takes a 5th major of 1.8–2.9 s. See
  `bench/results/code-cache-e79472dd/attribution/major/README.md`; a
  live-bytes trigger is proposed, not applied.
- **Main-VM procs parked after lanes-stop** keep the process alive (as
  pre-P1). Decide whether lanes-stop should report or wake them.
- **Late monitors** report only the exit kind (`:error`/`:killed`), not the
  error value, once the proc has left the registry. P3's lazy `:down` work
  covers this.

## 6. P2 results (f944b761 vs 7a5a7f84)

Full tables, method and logs are in
[bench/results/p2-f944b761/README.md](../../bench/results/p2-f944b761/README.md).
The partial run in `bench/results/p2-8a993c4b/` predates df7e82a2 and is
stale.

Verification at f944b761:
- P2 suite matrix (41 suites × unset/0/2): 123/123, plus lane-stop-straggler
  3/3;
- `make test`: 109 suites, exit 0;
- check-lanes: 489 PASS;
- GC suites under `BENDER_GC_VERIFY=1`: 14/14.

Headline medians, P2 vs baseline:
- 1M wave: total −20%, wave phase −32%.
- 1M fenced, ready wave: −27%. That is 1.03 µs/hop, against a gate of 0.6.
- Same-lane throughput: +29%.
- Hop latency: same-lane 0.172 µs (was 0.218); cross-lane 2.94 µs (was 4.94).
  The cross/same ratio is 17, against a gate of 2.
- 1M density: 1.91 GB and 5.6 s, against 2.17 GB and 16.9 s.
- rss-flat: 24 MB, flat (the baseline is 37–40 MB).

Findings:

- **(a) PGO profiler per-send cost.** `bender_collect_fiber_minor` marks
  `bender_vm.profile_table` as a root (gc.c:3218-3220). An entry's `:func`
  (vm.c:1136) is a closure whose env is on the driver's live stack, so marking
  it reaches every parked proc through the handle array (gc.c:450 →
  gc.c:692-708 → proc.c:3110-3113). Every scoped minor is therefore O(live
  fibers): about 68 µs per send with 5K parked procs and 116 µs with 10K
  (`prof-probe.ben`). Few-proc shapes pay little: lanes-comms −10%, a 100K
  wave +2%.
- **(b) Broadcast wake is O(N²).** `bender_ev_mark_shallow` walks the whole run
  queue in every completion minor, so a broadcast wake costs O(N²). The C
  inbox's `:stop` wakes in chunks of 256 (`BENDER_INBOX_STOP_CHUNK`) as a
  workaround.
- **(c) Cross-lane hop.** It costs 2.94 µs, against 0.17 µs same-lane, because
  both lanes sleep in the poller between hops. This becomes P4 item
  spin-before-park.
- **(d) Self-pipe abort.** The baseline aborts on a 40K local fan-in with
  "failed to write event to self-pipe" (exit 134; `fanin-40k.ben`). P2's
  in-memory event queue removes this: 0 pipe writes.
- **(e) df7e82a2 regression.** The 8a993c4b C inbox built procs with no fiber
  running, so maybe_collect's global checks never ran.
  - rss-flat grew to 220/418/820 MB at 100K/200K/400K.
  - The construction majors were deferred: one 1917 ms major landed in the 1M
    wave phase. This explains that run's 2.4–2.5 s wave against 1.2–1.5 s for
    the baseline.
  - df7e82a2 runs the checks in the drain. rss-flat is now 24 MB, and the 4
    majors (about 580 ms) run during construction.
  - The construction backlog at t1 is 0 in both arms.
- **(f) Drain cost.** The spawn loop's every-16/4 `bender_loop1_poll_now`
  costs 38% of spawn at 1M (5071 vs 3136 ms; total 6223 vs 4457). It is kept
  for DEFINE-ack pacing. Removing it is a separate, measured change.
- **(g) Fenced SIGSEGV.** This bug predates P2: a GC mark-order use-after-free.
  - Cause: `bender_ev_mark_shallow` ran before `bender_xfb_mark_owned`. That
    hid the frames of queued procs reached through the lane registry, and
    their freshly unmarshalled `:spawn-batch` closures were swept.
  - Trigger: `BENDER_SPAWN_BATCH>1` with N ≥ 2000.
  - P2 hid it rather than fixing it: df7e82a2 with `BENDER_P2_INBOX=0` crashed
    the same way.
  - Fixed in f944b761; the test is in 74c4ac52.

Open:
- the hop gates;
- lanes-comms fan-out is −77% (132K → 31K msgs/s), not investigated;
- the profiler root in (a).
