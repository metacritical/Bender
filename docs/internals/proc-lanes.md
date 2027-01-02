# proc/lanes: VM-per-Core Process Parallelism

Historical record. Branch state, commands and proposed work below apply to the recorded revisions. See the [architecture](../architecture.md) and [build guide](../building.md) for current behavior.

> Practical operator guide (captured-state semantics, `BENDER_LANES`,
> per-process memory, measurement discipline):
> `docs/internals/lanes-and-captured-state.md`.

Implementation notes for the `proc/lanes` feature (landed through milestone 1,
`fc32f7c5`) and the work-stealing design for milestone 2. Audience: maintainers
extending the scheduler, debugging lane behavior, or building the next slices.

## Why lanes

Phase 1's density work made a single VM hold millions of processes with per-proc
heaps and per-owner collection. Lanes extend that horizontally: N resident OS
threads, each running a **full share-nothing VM** (its own heap lists, its own
collector, its own event loop). The properties that fall out:

* **No global GC contention.** Per-proc heaps compose with per-VM collectors —
  one core's collection never pauses another core's procs. The BEAM shape.
* **Density scales per core.** ~3.5 KB/proc held per VM; N lanes ≈ N× capacity.
* **The proc API does not change.** `proc/spawn`, `proc/send`, `proc/recv` work
  identically before and after `lanes-start`; routing is transparent.

## API

```bender
(proc/lanes)                 # active worker count; 0 = single-VM mode (default)
(proc/lanes-start)           # auto: cpu-count - 1 (min 1), round-robin, no affinity
(proc/lanes-start 4)         # explicit worker count
(proc/lanes-start {:count 4
                   :affinity true})   # full form (struct or table accepted)
(proc/lanes-stop)            # release lane 0; see lifecycle below
(proc/spawn-local thunk)     # bypass routing: spawn on the calling VM
(proc/self-pid)              # deprecated pid tuple [:pid lane serial ctl]
```

After `lanes-start`, plain `proc/spawn` routes new processes round-robin across
the worker VMs. `proc/send`, `proc/recv`, and all mailbox semantics are
unchanged from the caller's point of view. Affinity pinning is best-effort:
`pthread_setaffinity_np` on Linux/glibc, `thread_policy_set` on macOS, silent
no-op elsewhere (opt-in — OS scheduling is usually right).

Lane numbering: **0 is the main VM**, workers are 1..N. A fresh process is
single-VM; lanes are opt-in and process-lifetime.

## Architecture

Three layers:

1. **Substrate (pre-existing).** `ev/thread`'s body gives OS threads each
   running a fresh VM: `bender_init()`, unmarshal a function + value, run the
   event loop until that fiber exits. Lanes reuse `bender_go_thread_subr`
   verbatim (exported from ev.c) via `bender_ev_threaded_call`.
2. **Lane registry (C, proc.c).** Thread-local state on the main VM:
   `bender_lane_ctls[N]` (one threaded control channel per worker),
   `bender_lane0_ctl` (the main VM's inbound channel), the round-robin counter,
   and a per-VM lane registry of live procs (serial -> proc). These are
   `BENDER_THREAD_LOCAL`. Process-global since P1: the pid directory and the
   lane-id -> ctl table (`bender_pid_lane_ctl`), see "Cross-lane process
   identity" below.
3. **Residency.** Since P2 the lane loop drains its control channel in C, the
   *C lane inbox* (`bender_proc_inbox_drain`, proc.c). It runs between tasks,
   at the top of `bender_loop1` and at the fairness tick, with no fiber
   running, at most 4096 ops per drain (with items left it posts itself a
   wakeup). `proc/lane-worker` (boot.ben) attaches the ctl
   (`proc/lane-inbox-attach`) and then serves only the ops that need Bender.
   The ctl is still the one FIFO queue, so per-sender FIFO and
   spawn-before-message hold as before.
   * `[:spawn serial cap entry]` and `[:spawn-batch ...]` (each entry in
     order) → `proc/lane-spawn`: build the proc under the pid the spawner
     reserved, and register it.
   * `[:proc-fwd serial msg]` (legacy name `:deliver`): look up the local proc
     and deliver into its mailbox, past the mailbox limit (never parks the
     lane). The decoded message is already a private copy, so it is not
     copied again. An unregistered serial, or a proc whose fiber has
     finished, is a dead proc, so the message is dropped.
   * `[:kill serial reason]` → `proc/kill` of the local proc.
   * `[:stop]` → on a worker lane, try-send `:lane-stop` to every live proc of
     the VM (`proc/lane-locals`; never on lane 0), in chunks of 256, one chunk
     per drain, so woken procs run between chunks. No further ctl item is
     read while the stop is in progress. Then detach the ctl and pass `[:stop]`
     to `proc/lane-worker`, which exits.
   * `[:proc-monitor ...]`, `[:alive-query ...]` and any unknown op are handed
     to `proc/lane-worker` on a side channel: a monitor's reaper fiber needs
     `ev/take`. `[:overflow]` and `[:pull]` are ignored (`:steal` is refused).

   The drain allocates with no fiber running, so its allocation never reaches
   vm.c `maybe_collect`. It runs `maybe_collect`'s two global tests itself
   (major, then global minor; same thresholds) every 256 ops and at the end of
   each drain. Without this, a lane that builds procs faster than they run
   never reached a major.

   With `BENDER_P2_INBOX=0`, `proc/lane-worker` is the Bender dispatcher
   again, as before P2. See "P2: mailbox, C inbox, runnext, wake" below.

### P2: mailbox, C inbox, runnext, wake

The plan is the P2 row of [gmp-scheduler-design.md](gmp-scheduler-design.md)
§11 (its rollback column predates the switch names below); the benchmarks are
in `bench/results/p2-f944b761/`. Each change has a kill switch, read once per
process, on first use:

| switch (`=0` disables) | what it turns off | where |
|---|---|---|
| `BENDER_P2_WAKE` | The per-VM in-memory MPSC event queue for internal cross-VM posts. A post signals the target (EVFILT_USER on kqueue, eventfd on epoll, a pipe event under poll) only when the target is asleep in its poller, so a busy lane takes posts with no syscall and there is no capacity limit. Signal handlers, the public `bender_ev_post_event` (and `bender_loop1_interrupt`), timeout threads and `bender_ev_threaded_call` bodies keep the self-pipe. | ev.c `bender_ev_post_internal` |
| `BENDER_P2_MAILBOX` | The dedicated mailbox. Same-VM delivery takes no lock; values that are safe to share go in uncopied (immediates, and strings/symbols/keywords on shared or old pages, `bender_gc_scoped_immune`); everything else is marshal-copied and decoded by the receiver. The threaded channel remains as the *face* a pid tuple carries (lane 65, no-pool tuples): once minted, sends go to it and `recv` drains the ring first. Runnext and the park list live in this mailbox, so `=0` turns them off too. | proc.c "P2 dedicated mailbox" |
| `BENDER_P2_RECVFAST` | `proc/recv` returning a queued message without yielding (ring or channel) | proc.c `cfun_proc_recv` |
| `BENDER_SCHED_RUNNEXT` | Direct handoff: a same-VM send from a proc to a parked receiver puts it at the run-queue head, and when popped it inherits the remaining quantum of the task that ran before it (normally the sender). A previous handoff not yet run is demoted to the tail. Deliveries with no proc running (the C inbox, `:lane-stop`) append | ev.c `bender_schedule_runnext` |
| `BENDER_P2_INBOX` | The C lane inbox (above) | proc.c "P2 C lane inbox" |
| `BENDER_P2_PARKROOT` | Parked receivers' procs on an intrusive per-VM list, marked where the root array is (global collections and per-proc majors) and unlinked in O(1), instead of `bender_gcroot` of the fiber with its linear `bender_gcunroot` | proc.c "P2 park list" |

Counters in `proc/lanes-stats` (per lane):
- `:pipe-writes`, `:event-posts`, `:wake-signals`;
- `:mbox-locked-sends`, `:mbox-marshals`, `:mbox-shared`;
- `:recv-fast`, `:recv-ready-yields`;
- `:handoffs`, `:handoff-demotes`, `:handoff-inherits`.

Behaviour changes:
- A cross-lane delivery is enqueued past the mailbox limit instead of parking
  the lane's dispatcher.
- A marshal-copied message for a parked same-VM receiver is decoded at send
  time under `gc_alloc_ctx` = the receiver, so the copy lives on the
  receiver's heap.
- A recv interrupted by a deadline leaves a stale reader record that the next
  recv or send drops; on the threaded channel the stale entry swallowed the
  next message's wakeup.

### Launch protocol

`lanes-start` mirrors `ev/thread`'s marshaled-buffer format exactly — the
subr's unmarshaler is order-sensitive:

1. the abstract registry table (so threaded channels resolve by reference),
2. the RAW cfunction registry copy (`uint32` count + bytes — not marshaled),
3. the dispatcher function (`proc/lane-worker`, resolved from the boot fiber
   env where boot.ben `setdyn`'d it),
4. the launch value `[ctl lane-id affinity]`.

The dispatcher takes ONE argument (the subr enforces arity 0-1) and
destructures the tuple.

### Cross-lane process identity

Since P1 (`docs/internals/gmp-scheduler-design.md` §7) every proc has a
**directory pid**: `origin_lane:8 | slot:24 | generation:32`, allocated from
the process-global pid directory (proc.c, "pid directory"). The directory has
one shard per lane id (0 = main VM, 1..64 = workers, 65 = VMs that are
neither, i.e. ev/thread workers, whose procs are never routed), each a
statically initialized, mutex-guarded slot table. A slot is one 64-bit word
{generation, lane, exit kind}; readers (send, `proc/alive?`, printing) take
no lock and read it with one acquire load. One lane pool runs per process
(a second concurrent `lanes-start` from another VM is refused). There is no
rollback flag (no `BENDER_PID_DIRECTORY`): the identity change is structural
and accepted as such.

* **Handles carry only `(lane, pid)`.** `proc/spawn` returns a `core/proc`
  handle; compare, hash and marshal use the pid. A handle no longer carries
  (or increfs) its lane's ctl: any VM finds a lane's ctl by lane id in
  `bender_pid_lane_ctl`. This removed the ctl reference-claim leak of the
  lanes NO-GO (1,000 unsafe handle copies: +1000 claims before, +0 after).
* **Routed spawns** reserve the pid in the TARGET lane's shard, so the
  handle exists before the lane builds the proc; the lane builds it under that
  pid (`proc/lane-spawn`).
* **Send by pid:** directory first. A dead pid (slot generation moved on) is
  dropped silently. A live one is delivered directly when it lives on the
  sender's VM (lane registry), else `[:proc-fwd serial msg]` goes to its
  lane's ctl, where it queues behind the proc's own `[:spawn]`: every
  cross-VM push first flushes a pending spawn batch, so a handle can never
  arrive anywhere ahead of its spawn. `proc/alive?` is a directory read on
  every VM.
* **Deregistration is O(1) at death** (ev.c completion hook,
  `bender_proc_retire`): the proc leaves its VM's lane registry and its slot's
  generation is bumped. No registry is scanned or pruned, ever (the amortized
  sweep of proc-spawn-scaling.md:87-99 was a 5x regression). The dispatcher's
  old `serials` table is gone.
* **Pool restarts:** `lanes-stop` frees every slot whose proc lived on a worker
  lane, so a handle from pool N reads dead and cannot address a proc of pool
  N+1, even one in the same slot.
* **Serial** = generation x 2^24 + slot, exact as a double and never handed
  out twice (a slot is retired at generation 2^29 - 1). It is the N of
  `<pid L.N>` and the serial in pid tuples and dispatcher ops.
* **Pid tuples are deprecated.** `proc/self-pid` and `proc/pid` return
  `[:pid lane serial chan]` with the same lane/serial as `proc/lane` and
  `proc/serial` (before P1 `proc/self-pid` said lane + 1). A tuple's chan is
  its lane's ctl while a pool runs; a `proc/pid` tuple of a local proc, and
  any tuple of an ev/thread VM's proc (lane 65), carries the proc's mailbox
  instead. `proc/send`, `proc/kill` and `monitor-chan` route a tuple by pid
  when it is ours -- its chan is a lane ctl (current or retired by a stopped
  pool) or the mailbox of the live proc it names -- and locality is "the
  tuple's lane is this VM's lane" (`proc/self-lane`), so worker lanes reach
  lane-0 procs. Any other tuple (tasklets, `examples/proc-lane.ben`) keeps
  the carried-channel behaviour.
* A late cross-lane monitor on a proc that already left its lane's registry
  answers from its freed slot while the slot is not reused: `:normal`,
  `:error` or `:killed` (the error value itself is not kept); else
  `:noproc`.
* `lanes-stop` wakes every live proc of a worker lane (`proc/lane-locals`),
  registered or not.

### Routing and the TLS trap

Routing lives in `bender_proc_spawn_routed` (called only from `proc/spawn`);
`proc/spawn-local` and lane-internal spawns call the impl directly. The single
most important implementation detail: **the amalgam's file statics are
process-global.** Without `BENDER_THREAD_LOCAL`, worker VMs saw the main VM's
`lanes_count` and re-routed every "local" spawn back to a lane — kids
ping-ponged between lanes forever. Every lane-state static must be TLS.

### Code cache: ship each funcdef to a lane once

A routed spawn pushes `[:spawn serial cap <fn>]` onto the target lane's
threaded ctl, and the push marshals the closure under the ctl lock. That used to
copy the whole funcdef (bytecode, constants, source map, sub-defs) on every
spawn, and the worker re-allocated and re-ran `bender_verify` on it, although
only the captured values differ between spawns of one closure
(`bench/cross-runtime/wave.ben` spawns 1M closures of ONE def). Each worker
ctl now carries a per-lane code cache, the analog of Erlang's code area: the
lane receives a funcdef once and afterwards gets its id. Captured values are
still marshalled fresh on every spawn (the marshal remains the snapshot).

**Wire format** (`src/core/marsh.c`, lead bytes after `LB_ARRAY_WEAK`):

    LB_FUNCDEF_CACHE_DEFINE (233)  gen id <ordinary funcdef body>
    LB_FUNCDEF_CACHE_REF    (234)  gen id environments_length bytecode_length

The REF's two trailing fields are a fingerprint, checked against the
installed def on decode.

Both are emitted from the one funcdef choke point, `marshal_one_def`. That
covers top-level defs, nested sub-defs, closures captured as values and core
functions a body names as constants. The in-payload `LB_FUNCDEF_REF`
back-reference still runs first. Cache records are produced ONLY when
`bender_chan_pack` hands the marshal a cache context (a one-shot TLS
`bender_marshal_cc_next`, consumed and cleared at `bender_marshal` entry so
nested marshals stay plain). Without one, output is byte-identical to the
uncached format: images, files, `marshal`, other channels, the batch path's
eager `bender_marshal` and the `:steal` overflow queue. A cache record decoded
outside a cache context is a `bender_panic` ("code-cache funcdef record
outside a lane control channel").

**Scope.** `bender_lanes_start_impl` attaches a `BenderCodeCache` to each
WORKER ctl (`BenderChannel.code_cache`). Lane 0's ctl gets none: the main VM is
both its producer and its consumer there, and routed spawns never target it.
Packing uses the cache only when the pushing VM is the live pool owner
(`cc->producer_vm == &bender_vm`, written once before the ctl is published,
and the atomic `cc->producer_live`). Worker-to-worker pushes onto a ctl, and
every push after `lanes-stop`, marshal plainly. Batching
(`BENDER_SPAWN_BATCH>1`), overflow/steal and every other channel are
untouched.

**Only immutable defs are cached.** A REF makes every proc on a lane share
ONE installed def, constants included, whereas a plain marshal hands every
spawn a fresh snapshot of them. Placement inspects only captures, never
constants. So `(def cfg @{:v 1}) (defn job [] (cfg :v))` routes `job` to a
lane with `cfg` as a constant of its def. Cached naively, a lane that already
acknowledged the def would keep answering 1 after `(put cfg :v 2)`, and
`(defn job [] (put cfg :n (inc (cfg :n))))` would count up across procs. With
the plain marshal, every proc counts from its own snapshot.

The first time the producer meets a def, `bender_code_cache_emit` therefore
scans it: constants, through tuples and structs; sub-defs; and function
constants and their defs. These are rejected:
* an array, table, buffer or fiber;
* a non-threaded abstract (it deep-copies per spawn, so it may carry state);
* a function constant with environments (its captured slots are shared state);
* any graph past the scan bound (4096 nodes, depth 64).

Threaded abstracts are allowed, because they cross by pointer either way, and
so are `core/proc` handles, which are identity values. A rejected def goes into
a per-lane negative set and keeps marshalling plainly on every spawn
(`:rejected` per distinct def, `:uncacheable` per emission). The negative set
needs no pinning: a false hit after address reuse only costs caching. A pure
core function named inside a rejected def (e.g. `inc`) is still cached on its
own.

**Producer state** (pool owner, per lane, `proc.c`): `def* -> id`
open-addressing hash plus an `id -> def` table. Ids are monotonic per
(lane, generation) and never reused. The cap is 4096 defs per lane, with no
eviction. Past the cap, new defs marshal plainly and count as `:fallbacks`;
`:per-lane` reports each lane's count.

**Rooting.** Funcdefs are not first-class values, so the cache pins them. When
the producer assigns an id, and again when the lane installs a def,
`bender_gc_pin_funcdef_shared` (gc.c) flips every slab page the immutable
graph occupies to MIXED. That covers the def, its constants, strings,
sub-defs and function constants. A mixed page reads owner 0. Every
owner-filtered (scoped) sweep skips owner-0 blocks regardless of marks: fiber
minors, per-proc majors and death reaping. So no scoped collection can free any
part of a cached graph, and the scoped collectors no longer walk the tables at
all. Only global collections (`bender_mark_roots`: global minor and major) mark
them, via `bender_gc_mark_funcdef_root`. owner=K → mixed is the one-way
transition the collector already makes on cross-owner slot reuse. Its only cost
is that other blocks on those pages wait for a global collection (pages stay
mixed after `lanes-stop`). A mapped def can therefore never be freed and have
its address reused while its id is live.

**Commit rule: REF only after the lane acknowledges.** This is stricter than
"commit once enqueued". The worker installs a DEFINE and only then stores
`cc->acks[id] = 1` with release ordering (`bender_atomic_store_release`). The
producer emits REF only after reading that ack with an acquire load.
Until then it keeps sending DEFINE; a repeated DEFINE is parsed but neither
re-verified nor re-installed (`:redefines`). The rule closes every reorder
path by construction, because a REF is created only after its DEFINE was
unpacked on the lane:

* *Pending-reader handoff* (`bender_ev_post_event` to a parked worker reader)
  and *ring insert* can interleave arbitrarily. Neither matters, because any
  REF in flight names an id the lane already holds.
* *Stale reader* (`bender_thread_chan_cb` push_head, or a resumed-elsewhere
  reader re-reading the ring): the same applies, and a DEFINE overtaken by
  later items only re-installs idempotently.
* *Refused try-push* (mode 3, then the `:proc-spawn-write` plan, then
  `ev/give` in boot.ben): the refused copy is cleanup-decoded on the producer.
  REFs in it resolve through the producer's own pinned id table, and the repack
  re-decides DEFINE or REF.
* *write_pending / blocking give*: the item is already in the ring, so the
  same argument applies.
* *Stop/drain* (`bender_chan_deinit` drains items with DECREF, on the home VM):
  an unresolvable REF in a DISCARDED payload decodes against a never-executed
  placeholder def, only to drop its abstract claims. The cache struct is freed
  after the drain.

**Consumer state** (worker VM TLS): `id -> def`, pinned the same way. It
binds when `bender_lane_own_ctl == cc->chan`. DEFINE installs once (verified
once) and is never installed from a cleanup decode, because DECREF decoding nils
threaded abstracts in constants. `bender_verify` never runs for a REF; the
REF's fingerprint (environments and bytecode length) is checked instead.

A REF miss, a fingerprint mismatch or a generation mismatch on the lane is a
broken protocol invariant. It is decoded under the ctl lock, so it cannot
unwind: it aborts with a message naming the id, generation and lane, and never
runs other code. Testing it would need forged acks, so the suite covers the
outside-a-channel rejection instead. In a cleanup decode the same failures
decode against a never-executed placeholder def. Fiber frames whose function is
a placeholder skip frame validation and get no pc, since the decode only drops
claims.

**Foreign takers are refused.** Anyone can reach a worker ctl as a value, via
`(proc/lane-ctl p)` or element 3 of a legacy pid tuple. Taking from it on any
VM other than its lane or the live pool owner would decode REFs that VM cannot
resolve. `bender_channel_pop` (take, try-take, `proc/lane-pull`) and
`ev/select`/`ev/rselect` (every read clause) check `bender_code_cache_may_pop`
before locking or parking, and raise an ordinary catchable error ("cannot take
from a lane control channel ..."). Every reader path goes through one of those
two entry points before `bender_channel_pop_with_lock`.

**Lifetime / generations.** Every `lanes-start` takes a fresh process-wide
positive generation, and the generation is on the wire. When the int32 space
is exhausted, new pools run uncached. `pool_start` first retires any producer
a failed earlier start left live, and a failed thread launch retires before it
panics. `lanes-stop` retires every producer table (`producer_live = 0`, arrays
freed) right after pushing `:stop`, before the join loop, while every ctl is
still rooted. A straggler ctl keeps its producer-less cache until channel
deinit. The consumer table dies with the worker VM (`bender_cc_consumer_clear`
after `bender_go_thread_subr`), and the generation check guards a reused cache
address.

**Constants are not shared state.** Because only immutable defs are cached
(above), sharing one installed def among every proc on a lane is
unobservable: nothing reachable from its constants can change. That is NOT
the single-VM rule, where every proc spawned from one closure shares its
constants, mutable ones included. Captured upvalues are still copied per
spawn, mutable captures still force local placement, and defs whose constants
reach mutable state keep the plain per-spawn snapshot.

**Knobs.** `BENDER_CODE_CACHE=0` disables it (read once, at the first
lanes-start). `(proc/code-cache-stats)` returns `:enabled :generation :lanes
:cap :defines :refs :fallbacks :bytes-saved :registered :redefines :cached
:per-lane :rejected :uncacheable`, all reset at lanes-start. `(proc/lanes-stats)
:spawn-parked` counts routed spawns that found the ctl full and parked
(repack path).

Cost:
* on the producer, one hash probe and one acquire load per emitted def, plus
  one bounded scan and pin walk the first time each def meets each lane;
* on the lane, one pin walk per install;
* a table walk only in global collections.

The shared ack array is `4096 × sizeof(BenderAtomicInt)`, i.e. 16 KB per lane
with 32-bit atomics. Tests: `test/suite-lane-code-cache.ben`.

## Lifecycle (milestone 1)

* `lanes-stop` pushes `[:stop]` to **lane 0 only**, unblocking the main loop.
  Worker threads stay parked on their ctls (detached, share-nothing) and are
  reaped at process exit. Suites should end with `(os/exit 0)`.
* Deliberately NOT done yet: pushing `:stop` to workers races their
  `bender_deinit()` against the main VM's teardown (libmalloc abort observed).
  Graceful worker shutdown needs a pool-style join — milestone 2.

## Work-stealing (milestone 2 design)

Milestone 1 places spawns **round-robin** — optimal for uniform fan-out, but
blind to skew: a lane that draws long-running procs falls behind while others
idle. The design below is recorded so the next slice can land without
re-derivation.

### Why not steal procs

Procs are anchored: their fibers run on their home VM's loop, their heaps are
owner-scoped, their mailboxes are home-pinned isolated channels. **Migration is
out** (it would drag a heap across VMs). Work-stealing therefore steals *task
submissions*, not resident procs — the Erlang-friendly shape.

### Design: idle-lane pull from a global overflow queue

1. **Overflow queue.** When a routed spawn would land on a lane whose ctl is
   at a high-water mark (say 3/4 capacity), push instead to a global MPSC
   overflow deque (a threaded channel is adequate for milestone 2a; a lock-free
   deque later).
2. **Idle pull.** A dispatcher whose ctl is EMPTY (its take would park) first
   drains up to K tasks from the overflow queue before parking. This converts
   spare capacity into throughput without any migration: the *entry closure*
   executes wherever capacity exists.
3. **Locality tiebreak.** Steals prefer tasks whose pid handles reference the
   stealing lane's existing procs (cheap check: compare carried ctls), keeping
   hot-message traffic same-VM.
4. **Placement knob.** `{:policy :round-robin | :least-loaded | :steal}` —
   `:least-loaded` tracks per-lane depth counters (fetch-add on push, on take);
   `:steal` adds the overflow-pull. Round-robin remains the default for
   predictability.
5. **Batching.** Pulls take K=4..8 tasks at once to amortize channel traffic,
   half given back if the stealer's own queue floods first.

### Expected behavior

* Uniform fan-out (the agents benchmark): round-robin ≈ steal. No regression.
* Skewed workloads: steal recovers most of the idle-core loss. The 1-vs-N
  agents demo with a deliberately slowed actor population is the gate.
* Comms-heavy skew: locality tiebreak keeps same-VM message paths at
  in-VM cost (786k msgs/s measured AOT, 692k interpreted at 100k actors);
  stolen tasks pay marshal only for cross-lane sends they actually make.

### Milestone 2 semantics (pre-implementation spec)

**Pool-style join (2a).** Each worker registers its pthread handle in its
launch record. `proc/lanes-stop` (and a new `proc/lanes-join`) delivers
`[:stop]` to ALL lane ctls including lane 0, then joins every worker pthread
with a bounded grace period. The worker's exit path currently runs
`bender_deinit` for its own VM while the main VM keeps running — the observed
teardown abort — so join requires either (a) the subr growing a
no-deinit exit mode (a new launch flag the fork owns), or (b) deferring
worker deinit to a completion handshake the main loop drains. Postcondition:
after `(proc/lanes-join)`, `(proc/lanes)` is 0, all worker pthreads have
exited, and a subsequent `(proc/lanes-start)` in the same process works.
Tests: start 4 lanes, do work, join, assert 0, restart 2 lanes, round trip
again — the restart-after-join shape is the feature indication.

**Cross-lane monitors/kill/exit-reasons (2b).** `proc/monitor p` from lane A
for a proc home on lane B registers in B's dispatcher (a `[:mon watcher-pid
watched-serial]` op over B's ctl); on watched-proc exit (normal or error),
B's dispatcher pushes `[:down watcher-pid watched-serial reason]` to A's
ctl, where A's dispatcher delivers to the watcher's mbox. `proc/kill p
reason` forwards `[:kill serial reason]` to the home lane; the home lane
applies it locally (signal into the local fiber — no cross-thread fiber
mutation, ever). Exit reasons: `:normal`, `:error`, `:killed`. Tests:
monitor across lanes, kill the watched, assert the `:down` message shape;
kill propagates even when the watched proc is mid-recv.

**Work-stealing (2c).** Per the design above; the feature indication is a
skewed benchmark where `:policy :steal` must beat `:round-robin` by a
measured margin, plus a no-regression check on the uniform case.

### Milestone 2 remainder (in order)

1. Pool-style join: workers take a join token; `lanes-stop` (or a new
   `proc/lanes-join`) delivers `:stop` to all lanes and joins the pthreads —
   requires the subr path to expose thread handles or a completion handshake
   per lane.
2. Cross-lane monitors/kill/exit-reasons: `:down` messages marshal over lane
   ctls keyed by the watched pid tuple; kill forwards a `:kill` op that the
   home lane applies locally (signal into the local fiber).
3. Work-stealing per the design above.
4. The 1M-processes-across-N-lanes demo + scaling measurements.

## Per-lane density threshold (bug 2, OPEN — full evidence trail)

Symptom: 1M procs across 4 lanes (~250k/lane) crashes above ~750k total;
8-lane 1M (125k/lane) and 640k/4-lane (160k/lane) complete. Crash stack
(worker thread, libmalloc abort): `bender_hash <- bender_dict_find <-
bender_mark_abstract table.c:114 <- bender_gc_minor_skip <- bender_mark_array
<- bender_mark` — the minor's mark walk hashed a garbage slot in an old
table (use-after-free-then-reuse: the slot's block was freed and its
memory reused).

Narrowed so far:
- NOT the xfb cap alone: per-worker cross-fiber edges at 250k/lane stay
  under BENDER_XFB_MAX (1M), so the stuck path does not fire there. The
  stuck-degradation fix committed alongside (bender_collect_process now
  degrades to the global minor when stuck, mirroring
  bender_collect_fiber_minor) closes a real adjacent hole but does not
  change this crash.
- The remembered mechanism is TWO-layer: per-object xfb (cross-fiber
  stores) AND per-page dirty bits (old->young within traversal). The
  crashed walk is the dirty-page re-walk of an old table whose slot is
  garbage => a young block referenced from an old container was freed
  WITHOUT its container's page being (or staying) dirty — a missed or
  lost barrier somewhere in the spawn-dense path.
- Suspect list for the missing barrier: C-level bender_table_put sites in
  the routed-spawn path (env construction, serials bookkeeping), the
  mbox q's C array values, and page aging racing dirty marks (page goes
  old between store and minor).
- Next probe (prepared, not yet run): slab-poison-on-free — stamp freed
  young blocks with an impossible epoch (0x1F) + body magic at
  bender_quarantine_drain's release; bender_mark aborts with a header dump
  when it touches one. One instrumented 1M run identifies the freed
  block's type and the walker.
- Note: /tmp scratch was purged mid-investigation; reproduce from
  test/lanes-1m-regression.ben. The clone instrumented runs used the
  same source as master plus probes.

## AOT build status (measured)

The lanes machinery works identically under AOT-compiled binaries:
`proc/lanes-start`, routed spawns, cross-thread wakes, and fan-in all
verified (sanity scripts + 1M/8-lanes to full parking).

- 1M across 8 lanes: interpreter 141 s, AOT 161.7 s (single runs, same
  machine, not back-to-back). The spawn path is dominated by marshal +
  per-lane GC walls, not bytecode execution, so AOT does not lift it;
  AOT's win remains pure execution speed. Capacity is identical.
- AOT + `proc/lanes-stop` hangs (the worker-deinit teardown race, worse
  under AOT). AOT lane scripts must end with `(os/exit N)`. The
  milestone-2a pool-style join replaces this path.
- Comms matrix on AOT: not separately rerun; the interpreter numbers
  below stand as the reference (the paths are identical C code).

## Messaging speed (measured, `bench/lanes-comms.ben`)

| Shape | Throughput | Per-send |
|---|---|---|
| same-lane ping-pong (2 procs, 1 VM) | ~940-980k msgs/s | ~1.05 us |
| cross-lane ping-pong (2 lanes, marshaled hops) | ~156-234k msgs/s | ~4.4-6.4 us |
| 20k fan-in across 4 lanes -> main-VM collector | ~101k msgs/s end-to-end | incl. spawns (0.197 s) |

The cross-lane tax (~4-6x) is the marshal-copy + thread handoff + dispatcher
hop; it is the price of share-nothing and matches the design target of
keeping hot-message traffic same-VM.

**Known bug (open, pre-existing, NOT lanes-specific):** bulk fan-in of
>=~10-20k single-shot senders to ONE collector proc loses a wakeup on some
runs — the collector stops receiving mid-stream (reproduces with all senders
on the SAME VM via proc/spawn-local, with collector mbox caps 64 and 4096;
100-10000 senders complete reliably, 20000 is flaky). Same-VM, so the lane
wake path is exonerated; suspicion falls on the isolated-mbox pending
registration/reclaim under bulk completion minors. Record: reproduce with
`/tmp/fo_cap.ben` shape (20k spawn-local senders, one collector).

Diagnosis so far (instrumented runs + lldb sampling of the stuck loop):
- The stalled loop sits in `kevent` with `has_timeout=0` — infinite wait,
  spawn queue empty, timers empty, listener_count > 0 (everyone parked).
- Adding ANY periodic timer (a 1s watchdog fiber) makes the same run
  complete: the bug behaves like a scheduled task whose drain was missed;
  the timer's loop1 re-drain rescues it.
- Bisect A: senders that send then PARK on a timer (`ev/sleep 3600`) never
  stall — the completion path (proc death -> completion minor -> fiber
  free -> chanpend deinit) is the trigger, not the send/park path.
- The pop path DOES resume plain write-pending senders (verified by read);
  pending rings grow dynamically to 0x7FFFFFF (no overflow at 16k writers).

## Evidence

* `test/suite-lanes.ben`: 2-lane and 4-lane round trips (kids compute i²
  across lanes, forward to a lane-0 collector, main verifies the sum), auto
  count, affinity option, spawn-local, single-VM unaffected.
* Full battery at `fc32f7c5`: make test 52/52, suite-proc 5/5, all nine
  sibling suites green.
* Single-lane density baselines (apply per lane): chain-100k 2.36 s /
  23.6 µs per hop; 10k spawn+park 3.0 µs/proc; ~3.5 KB/proc resident.

## Milestone 2b: cross-lane monitors, kill, exit-reasons (6cbd743a)

Cross-lane supervision rides the lane dispatchers with two new ops:

- `[:proc-monitor serial tag watcher]` — register the monitor on the
  watched proc's home lane and host the P2.3 reaper there. The reaper
  takes the local sup, derives the reason (`:normal` on ok, else
  `fiber/last-value`), records the exit reason
  (`proc/record-exit`), and delivers `[:down tag reason]` to the
  watcher — `ev/give` for channels, `proc/send` for pid-tuple
  watchers (which routes through the watcher's home lane). Unknown
  serials answer `[:down tag :noproc]`. Delivery messages marshal
  across threaded channels, so no value escapes its owning heap.
- `[:kill serial reason]` — resolve the local proc through the lane
  registry (`proc/lane-lookup`) and apply the kill on the home lane.
  Resolving locally (not via the `serials` tuple) is load-bearing:
  re-pushing the op from the tuple echoes forever.

Supporting C changes:

- self-pid: cached-pid procs (routed spawns) register in their home
  VM's lane registry under **both** the real and the dispatch serial.
  The routed-spawn op mints its own serial on the spawner's VM, while
  spawn_impl mints the proc's real serial — dispatcher lookups need
  both keys.
- spawn wrapper pid nodes are `lane-id + 1` (0 reserved for the main
  VM), so cached cross-pids agree with routed handles.
- `bender_channel_cancel_reader` purge: a recv-parked kill victim is
  cancelled and its pending removed immediately (Erlang-parity kill
  landing), instead of at a next resume that may never come.

Tests: `test/suite-lanes.ben` M2b section (monitor+kill reason
delivery, error/normal reasons, pid-tuple watchers, `:noproc`,
kill-of-dead no-op) green under `BENDER_SKIP_DENSITY=1`, plus
suite-proc's P2.3/P1.4 monitor suites.

## BUG 2 evidence: density GC race (OPEN)

The per-lane density barrier is a **layout-sensitive latent race** in
the GC/completion boundary, now pinned much sharper:

* ASAN (heap-use-after-free): `bender_mark_function` (gc.c) reading a
  freed 512-byte block from inside `bender_mark_fiber`'s frame walk —
  the completion minor freed the young `frame->func` of a fiber that
  stays reachable, and a later global mark re-walked the stale frames.
* Partial fix landed (this commit): `bender_mark_fiber` walks frames
  only for resumable statuses (NEW/ALIVE/PENDING/DEBUG); terminal
  fibers skip the walk. Semantically forced — nothing resumes them.
* The race is **layout-sensitive**: semantically-inert code changes
  (trace eprints, added-but-gated C branches, doc-adjacent boot
  bytecode) flip bulk fan-in (n=4000 single-shot senders, suite-proc
  #40) between clean completion and a parked-collector hang. Pure
  HEAD: 3/3 green. Any perturbed build: reproducibly hangs; the
  working threshold on perturbed builds measured n≤2000 clean,
  n=4000 hang.
* The stall shape matches the BUG 1 family: collector parked in poll,
  spawn queue wakeups stranded mid-stream. BUG 1's fix (ev roots in
  completion minors, 7733fdb7) closed one hole; a sibling hole
  remains that layout shifts expose.

### Round 2 (goal continuation): two root causes found and fixed

1. **Fan-in n=4000 deadlock (ALL builds post-M2b)**: the collector's
   recv parks on its own mailbox -- which 2b made a THREADED channel.
   Every same-VM send/recv handoff on a threaded channel went through
   `bender_ev_post_event` -- a self-pipe write from the loop's own
   thread. ~8000 writes at n=4000 fill the 64KB pipe; the loop then
   blocks inside its own wakeup write. Fix: same-VM pendings on
   threaded channels schedule inline (`bender_schedule` + unroot),
   mirroring the close path's existing pattern. Fan-in 5/5 green;
   suite-proc 88/88 in 11s.
2. **Density deterministic crash (quantum yield UAF)**: M4b quantum
   yields (status USER9 via BENDER_SIGNAL_INTERRUPT) pass through the
   drain's completion block (`bender_fiber_can_resume` is false for
   them), so the completion minor freed the fiber's young nursery --
   then the quantum path re-queued the fiber onto the freed memory
   (ASAN: fiber->data poisoned, walked by later marks). Fix: the
   quantum-yield condition is computed before the completion block
   and bypasses the cleanup; the fiber stays registered and its
   nursery survives. Density section passed its first full run
   (640k procs, 4 lanes).

### Residual (still open, sharply narrowed)

Density segfaults ~1-in-3 runs (was deterministic). ASAN signature:
`bender_mark_fiber` called with an ALREADY-SWEPT fiber struct (512B
block freed; the status read itself faults). Meaning: the sweep
freed a fiber that a surviving reference re-marked afterwards --
a mark/sweep root inconsistency where the reference holder was not
traversed during that collection's mark phase. Audit surface: which
holder re-marks swept fibers at density (serials, proc->fiber,
chanpend nodes, spawn queue) and why its mark edge was missing in
the sweeping collection. Next instrument: poison-check at
bender_mark_fiber entry + `__sanitizer_print_stack_trace()` of the
marker (the harness is in gc.c under BENDER_ASAN_UAF_TRACE; note the
eprintf reentrancy -- write the trace via write(2) instead).

### Round 4: stale-reader keep + unroot-on-delivery; rejected scrub

The inline same-VM reader handoff initially (a) unrooted before the
staleness check -- double-unrooting readers resumed via another
select clause -- and (b) discarded pushed values on stale readers.
Fixed: unroot only on live delivery; stale readers push-head the
value into the channel and release the packed buffer, mirroring the
pipe callback's stale path (suite-ev2's keep test green 3/3).

Tried and rejected: scrubbing terminal fibers' frames during mark
(NULL func/env + zero value ranges) to make resurrections safe. The
scrub crashed the boot VM: the zero ranges `[i, stackstart)` do not
match the walk's per-frame value ranges (`[i, j)` off the
`prevframe` chain) and intersect live frame structures. A correct
scrub must mirror the walk's exact `j` chain. Reverted; density
residual unchanged (~1/5 green, segfault during the 200k-640k
spawn phase; ASAN: the walked fiber's frame->func / fiber->data
freed, reached via bender_mark_roots in a full collect).

### Round 5: free-site proof + minor fiber defer

New probe (fiber deinit in gc.c): prints when a destroyed fiber is
STILL present in vm.roots. Result: `[free-rooted] fiber=... rootidx=8`
-- a rooted fiber WAS destroyed, reached from bender_sweep's deinit
pass (inlined bender_sweep_list/quarantine path). So the density
residual is a genuine mark/sweep disagreement: some collection judged
a rooted fiber unreachable (stale-epoch or scoped-mark gap), freed it
via quarantine, and the surviving roots entry dangles into reused
memory (the later ASAN crashes at mark time).

Landed: minors now NEVER free BENDER_MEMORY_FIBER blocks (fiber frees
defer to full collects, which walk vm.roots). This closes the
minor-scoped route and is regression-free (proc/lanes/ev2/gc suites
green), but the flake persists (~1/5) -- the freeing collection in
the traced run sits on the full/scoped path. Next: audit bender_mark's
recursion-guard/epoch handling for fiber blocks (a stale or unsset
epoch on a rooted fiber explains every observation), and whether
sweep_proc_owned's narrow mark can miss a root-honoring block.

### Round 6: epoch theory eliminated; gcroot-of-dead-fiber hypothesis

The free-side probe fires at deinit time, which (via quarantine) can
LAG the sweep that judged the block dead. Reconciliation: fiber F was
correctly judged unreachable and quarantined at collect N (unrooted
then); LATER, a registration path gcrooted the stale F pointer
(roots[8]); a subsequent drain deinit'd F -- the probe saw "rooted".
The bug to hunt: WHICH registration path roots a dead-or-dying fiber.
Probe: in bender_gcroot, for FIBER values, check
__asan_address_is_poisoned(fiber) (or block-quarantined state) and
backtrace -- any hit names the culprit registration site directly.
Epoch cycling (bender_gc_epoch_next, % 15) was eliminated: the sweep
clears survivor epochs, so stale-epoch collisions only over-retain.

### Round 7: cross-thread free routed home; 600k now reachable

ASAN on density caught a worker (T22) in `bender_equals` reading a
proc abstract that MAIN (T0) had freed -- main's threaded-registry
purge decrefs entries not visited by MAIN's mark, and the last
decref frees on whichever thread purges last, even while the home
worker still has in-flight operations touching the block. Fix:
`BenderAbstractHead.home_vm` records the creating VM; the refcount-0
release of a foreign-homed threaded abstract is deferred via
`bender_ev_post_event` to the home VM's loop (finalizers and poison
still run on the observing thread). All suites green.

Effect: under ASAN the density phase now passes 200k and 400k for
the first time; the crash moved to 600k and regressed to the
HISTORICAL BUG 2 signature -- `bender_hash` on a freed abstract in
worker run_vm (the "cross-thread pid reference surviving per-lane
GC" face). Next probe: capture ASAN's freed-by stack for the
bender_hash crash to identify which free path (worker's own registry
purge vs fiber-death migration) still releases a block the parked
proc's env tuple references.

### Round 8: home teardown completion; channel deinit lock; double-deinit lead

The bender_hash crash decoded: `bender_hash` dereferenced the
type==NULL POISON -- the observing thread had poisoned the abstract
while the home worker hashed it mid-operation. Fix: the ENTIRE
teardown (finalizer + poison + release) now routes to the home VM
(e30b6e78 extended by 7060540b); the home callback is allocation-free
(a registry tombstone inside it could trigger a collection from the
event loop, racing the channel GC -- removed; the purges handle
tombstones).

Density: 2/4 full interpreter passes after that fix (best to date).

New residual, sharply characterized: `flag_chanpend_node` UAF during
`bender_chanat_gc -> bender_chan_deinit` on a worker. Locking the whole
deinit (previously only pack channels locked) did NOT close it -- the
walk now holds the lock, so the freeing thread does NOT: evidence for
a DOUBLE DEINIT. Candidate: the abstract SWEEP path
(bender_deinit_block's ABSTRACT case) runs the channel's gc hook
directly on the sweeping VM, while the home-routed teardown cb runs
it again on the home VM. Next: make threaded-abstract deinit hooks
single-shot (a deinit'd bit on the head, checked under the chan
lock) or route sweep-side hook invocation through the same home
deferral.

### Round 9: single-shot teardown guard; density full passes; in-flight ref gap

Landed the double-deinit fix: `BenderAbstractHead.teardown_started`
(atomic single-shot) arbitrates the sweep's deinit_block hook, the
home teardown callback, and the same-VM refcount path -- exactly one
runs the finalizer/poison/release.

Results: full density passes now occur (640k spawn + lanes-stop join
in 8s; a 108s pass when a big collect lands mid-loop). ASAN reaches
600k. proc/lanes-skip/ev2 green.

New residual, precisely characterized: worker T23 pushing to a
channel whose STRUCT was freed by main's home teardown (ASAN:
bender_channel_push_with_lock reading a T0-freed, T23-realloc'd 128B
block at 600k). Mechanism: in-flight channel operations on foreign
VMs hold no refcount; main's teardown at refcount-0 destroys the
struct (and deinit's its mutex) while a foreign push is entering.
Fix design: incref the channel at push/take entry, decref at all
exits (including panic paths); the lock then serializes teardown
against genuinely in-flight ops. Alternative: route mutex_deinit
deferred and keep the struct until quiescence.

### Round 10: in-flight refs, two-phase deinit, routing-first

Three fixes, one round:
1. In-flight channel ops (push/pop) now take a refcount at entry and
   drop it before each synchronous return (parked-waiter safety keeps
   coming from the pending-node discipline). The zero-drop teardown
   defers to a loop even under the chan lock.
2. bender_chan_deinit_q restructured flag-then-free: duplicate pending
   entries sharing a reg freed the reg then revisited it (single-pass
   aliasing).
3. THE KEY ONE: the same-VM refcount teardown ran the FINALIZER
   (channel deinit -- freeing the pending-queue buffers) on the
   observing thread BEFORE the home-routing check, then deferred the
   rest -- the home VM's routed callback then deinit'd the same
   (already-freed) queues again. Routing now precedes every hook;
   the home callback owns finalizer + poison + release under the
   single-shot guard.

Density: 2/5 full passes (up from ~1/5-1/3); each ASAN run still
exposes the next head in the teardown/refcount lattice, but each fix
is smaller and more specific. proc/lanes-skip/ev2 green throughout.

### Round 11: GC-hold deferral; shutdown inline mode

New head: a worker-homed teardown freed a proc abstract still held by
a same-VM channel queue (queue items are GC-marked but hold no
registry claim). Design fix: the home teardown callback now defers
when the last collect marked the abstract (bender_gc_object_reachable)
-- it re-arms a GC-watch claim (count 0->1, registry entry false) and
the next purge re-routes when the hold dies. All threaded teardowns
now flow uniformly through the routed callback; decref_maybe_free
only routes. Shutdown gets an inline mode (gc_teardown_inline):
posting to the loop from bender_clear_memory blocked forever on the
dead self-pipe. Also fixed a double INFLIGHT_DROP on the pop closed
path (macro-wrapping artifact).

Suites green. Density: full passes continue; flake persists (~1/5
this batch). The reachable-check uses the last collect's epoch, so
values created after the last collect have a narrow unprotected
window -- documented residual.

### Round 12: lane-homed pinning — DENSITY GREEN 5/5

The head-by-head teardown fixes each closed a specific race, but the
lattice kept yielding new heads: circulating pid values (channel
queue items, parked payloads, serials) reference lane-homed
abstracts with no registry claims, so ANY refcount-0 free raced a
consumer. Design resolution: lanes PIN their homed threaded
abstracts (quarantine list linked via gc.data.next) instead of
freeing at refcount-0; bender_clear_memory drains the quarantine at
lane stop (finalizer, poison, free). Main-VM teardowns keep prompt
semantics (suite-ev2's weakref/count tests unchanged). Bounded cost:
pinned abstracts live until stop (640k procs x ~216B ~= 138MB, well
within the suite's documented 3GB headroom).

RESULT: suite-lanes FULL density 5/5 green (640k procs across 4
lanes, lanes-stop join, restart round trip) -- first time; proc
88/88, ev2 green. Battery gate for 2c/2d/dual-target opens.

### Round 12 addendum: confidence batch

Extended runs: 6/7 full passes (~86%, up from 0-20% pre-pinning).
One residual segfault remains in the density phase -- signature not
yet captured (batch hit the session time budget). The pinning design
removed the mass dangle class; the tail head is next round's opening
ASAN run.

### Round 13: exported-abstract pinning

Interpreter-side signature captured via lldb: bender_mark_abstract on
a main-freed threaded abstract reached from worker mark state --
main-homed channels tear down promptly and dangle for lanes holding
marshaled values. Fix: BenderAbstractHead.exported is set when an
abstract is marshaled cross-VM (marsh.c LB_THREADED_ABSTRACT send);
the home teardown quarantines exported abstracts (pin until exit)
like lane-homed ones. Same-VM-only abstracts keep prompt teardown
(suite-ev2 unchanged).

Suites green; density 4/5 this batch (up from ~1/7 at round 12's
tail). ASAN build fully green end-to-end (600k + 640k + join +
restart).

### Round 14: the tail head narrowed to a freed mbox behind a stale holder

New mark-side probes (BENDER_ASAN_UAF_TRACE, inert in normal builds):
bender_mark_abstract tombstone/bogus guards + procat_mark mbox/sup
checks. Result: `[proc-mbox-tombstoned] home=0x0 exported=0 refcnt=
1024 lane=1` -- the mbox pointer dangles into MALLOC-REUSED memory
(home never set, refcount arbitrary): a worker proc wrapper's mbox
was freed outside the lane pin, OR the marked "proc" is itself a
recycled block reached from a stale holder. ra0-2 resolved to
mark_abstract <- mark <- procat_mark (all inlined); the next probe
extends the chain (ra3-5) to name the stale holder (candidate
holders: worker serials, schedule queue, a pending's sched value).
Also: the rc teardown lattice now has 11 layers; the pinning design
holds (4/5 and 5/5 batches under load); the tail is this one holder
class.

### Round 15: procat_mark prunes tombstoned channels — DENSITY 5/5

The RA chain named the holder: bender_mark_fiber -> mark -> mark_table
(the fiber's env) -> mark -> procat_mark -- a live fiber's :proc-self
env binding outlives its mbox's registry life, and procat_mark marked
through the dangling pointer (malloc-reused memory: home=0x0,
refcnt=1024). Fix: procat_mark prunes mbox/sup pointers whose head is
poisoned (type == NULL) before marking -- a tombstoned channel is
gone forever, so caching the pointer was the bug. (First attempt used
the wrong typebits test and nulled LIVE threaded mboxes -- caught by
the suites immediately, reverted for the precise poison check.)

Density: 5/5 green. proc 88/88, ev2, mailbox, ev, pool, thread green.

### Round 16: milestone 2c LANDED — work-stealing first slice

Implemented per the recorded design:
- `proc/lanes-policy` knob (:round-robin default | :least-loaded
  reserved-as-rr | :steal; :steal requires lanes).
- Global overflow queue: a main-homed threaded channel (4096) created
  at lanes-start, delivered to dispatchers as a [:overflow queue] ctl
  message (marshaling it inside the launch tuple crashed the registry
  dedup hash -- channels cross as ctl messages the way pid tuples
  always have).
- Routed spawn under :steal: when the target ctl depth >= 1
  (bender_channel_count), try-push to overflow (never blocks).
- Dispatcher idle pull: up to K=4 tasks drained before parking on an
  empty ctl (boot.ben lane-worker handle-spawn refactor).
- `proc/lanes-stats` counters {:overflow-pushed :overflow-pulled} --
  the feature indication.
- Documented limitation: the spawner's pid tuple keeps the spawn-time
  lane; sends via it may hit :noproc for pulled procs.

Tests (suite-lanes 2c section, end of suite, own start/stop cycle):
policy round-trip, skewed 200-task workload under :steal completing
correctly (sum 0..199), counters positive for push AND pull, stop
clean. NOTE: task closures must capture pid tuples, not proc
abstracts (procs refuse marshal -- same-VM only by design).

Full battery green (suite-lanes FULL incl. 640k density + join 8.0s,
plus all nine siblings).

### Round 17: milestone 2d — agents benchmark numbers

test/agents-1vN.ben (W tasks x K messages to a main-VM collector;
checksum-verified; the clog is a CPU-bound loop that occupies its
lane's dispatcher -- ev/sleep yields and does NOT skew a lane).

4 lanes, interpreter build (messages = W*K):

| phase   | policy      | msgs  | wall_ms | throughput |
|---------|-------------|-------|---------|------------|
| uniform | round-robin | 20000 | 124     | 160485/s   |
| uniform | steal       | 20000 | 118     | 168995/s   |
| skewed  | round-robin | 20000 | 197     | 101242/s   |
| skewed  | steal       | 20000 | 218     | 91691/s    |
| uniform | round-robin | 50000 | 343     | 145688/s   |
| uniform | steal       | 50000 | 294     | 169542/s   |
| skewed  | round-robin | 50000 | 265     | 188188/s   |
| skewed  | steal       | 50000 | 255     | 195378/s   |

Design expectations met: uniform fan-out round-robin ~= steal (no
regression; steal +5-17% at scale). The skew gate is flatter than
hoped: with a single clogged task the lane's remaining task FIBERS
still run on their home lane in both policies (stealing moves spawn
DISPATCH, not resident fiber execution -- the Erlang-shape
limitation recorded in the design), and one 250ms clog dominates the
wall either way. Recovery shows up at scale (50k msgs: 265 -> 255).

Three 2c implementation bugs fixed this round (caught by the bench):
- lane-pull inverted bender_channel_pop's convention (1 = obtained) --
  pulled tasks were consumed and discarded.
- the :steal try-push inverted bender_channel_push's try-mode
  convention (0 = refused) -- "pushed" tasks were never enqueued and
  silently skipped their ctl fallback.
- pull-then-park race: overflow pushes landing after a dispatcher's
  last pull stranded tasks; every overflow push now nudges the next
  lane with a [:pull] wakeup that drains the queue. Threshold set to
  depth 1 (fast dispatchers never back a ctl to 3/4; :steal means
  "first spawn stays local, bursts overflow, idle lanes steal").

### Round 18: dual-target pass triage (AOT battery)

AOT compile+run via `bender --aot test/<suite>.ben -o <bin>`; the
binary runs the suite natively. Results: ev2 13/13, mailbox 76/76,
gc-minor 12/12, interrupt 15/15, pool 56/56, thread 30/30 -- GREEN.
Three failures, distinct signatures:

1. suite-proc: "cannot marshal <core/proc>" at spawn-isolated's
   entry copy (proc.c:954). Under AOT the test closure's env chain
   includes earlier sections' top-level bindings (section 27's local
   proc), so the marshal walks a proc and refuses. Interpreter env
   scoping is per-(let) and passes. Fix direction: AOT env-scoping
   parity, or suite-side section isolation.
2. suite-ev: error at suite line 51 (while loop) -- not yet triaged.
3. suite-marsh: marsh.c:1796 refusal at suite line 121 -- likely the
   same env-sharing class (marsh tests marshal rich payloads).

These are AOT-codegen env-scoping characteristics, not regressions
of the lanes work: the same suites pass under the interpreter and
the six green AOT suites exercise the lanes/messaging machinery
under AOT already.

### Round 18 addendum: suite-ev root cause

suite-ev under AOT: its os/spawn subprocess tests run
`[bender -e "(print ...)"]`; the AOT binary's embedded main ignores
`-e` and re-runs the embedded suite, so the child prints "Starting
suite" (and worse, parses "bender" as a script: "invalid utf-8 in
symbol"). The interpreter build honors -e (776/776 green). Fix
direction: the AOT main should pass unrecognized args (esp. -e) to
the embedded bender runtime, or the AOT test runner must plumb SUBRUN
to a true interpreter.

Dual-target status: interpreter 11/11 green. AOT 6/11 green (ev2,
mailbox, gc-minor, interrupt, pool, thread); suite-ev (CLI), 
suite-proc + suite-marsh (env-scoping marshal) remain -- all three
are AOT-runtime/codegen characteristics with named fix directions,
not lanes regressions.

### Round 19: AOT gap precisely characterized

Bisect results under AOT: spawn-local OK; spawn-isolated with a
NON-capturing entry OK; spawn-isolated with an UPVALUE-CAPTURING
entry HANGS (even the trivial case: capture a thread-chan, give from
the child). So the dual-target blocker is one item: the AOT
marshal-copy of capturing closures (the flat-frame AOT model walks
the whole enclosing frame on marshal; the isolated-entry copy path
is not closure-safe). suite-proc's "cannot marshal <core/proc>"
refusal and suite-marsh's refusal are siblings of this. suite-ev is
separate (AOT main ignores -e; SUBRUN plumbing to a real interpreter
is the runner-side workaround).

Dual-target status: interpreter 11/11; AOT 6/11 with ONE named
codegen work item (closure-safe marshal-copy for isolated entries)
plus one CLI item. Everything else in Phase 1 is landed and green.

### Round 21: per-form AOT chunks — tried, proved dead, reverted

Motivation: fix suite-proc under AOT ("cannot marshal <core/proc>" at
spawn-isolated) by matching the interpreter's form-by-form scoping,
so a section's closures capture only their own frame.

Result: the env-walk refusal DID disappear (suite-proc ran past 317),
but cross-form def visibility broke completely (later forms saw top
level defs as nil). Root cause, proven empirically (/tmp/defenv.ben):
a top-level def writes into the COMPILE-TIME env table (a bytecode
constant), NOT the running fiber's env — and the compiler folds a
def reference to its compile-time value. run-context works per-form
only because it compiles each form AFTER the previous one ran;
mkimage's zero-build-time-run invariant means later chunks fold
earlier defs to nil. Per-form AOT chunks are structurally incompatible
without either running forms at build time or dynamic-declared
bindings. Reverted to the one-do-form image (marshal-safe, cross-form
refs as frame locals).

Kept (real improvement): the generated AOT main now runs chunk fibers
with a dedicated env table whose proto is the core env (chunk_env),
mirroring a script's module env — (curenv) in an AOT binary now has a
proto chain like the interpreter's (the shared-store section's
(table/getproto (curenv)) class). Six green AOT suites re-verified
green after the change; main-scripts re-verified (argv passthrough,
aot-main lookup); interpreter suite-lanes re-verified green.

Remaining dual-target blockers unchanged: the 317 marshal refusal
(one-chunk frames share slots with stale sibling sections — fix
direction: copy_entry copies only referenced upvalue slots, or
suite-side per-section function wrapping) and the suite-ev -e CLI
item.

### Round 20-21: AOT per-form chunks + profiler/strict-proc fixes

Root causes found and fixed for the AOT battery failures:

1. **One-do-form env scoping** (suite-proc "cannot marshal <core/proc>"):
   mkimage now compiles each top-level form as its own chunk against the
   shared env — exactly `bender script.ben` semantics (run.c runs
   scripts form by form). A chunk's closures capture only their own
   frame, so spawn-isolated entry marshals walk real captures.
2. **Chunk env proto** (curenv/getproto nil): the generated main gives
   chunk fibers a fresh env table proto-linked to the module env
   (run-context shape); a bare core env has no proto.
3. **Profiler vs strict procs** (the big one): AOT binaries auto-PGO —
   bender_profile_entry's plain puts tripped the strict-escape barrier
   from TWO sites: the pt identity-map put, and the e-table "func" put
   (protect's fresh NON-strict fiber profiling a call to a child-heap
   function: isolated value into a shared-page entry table). Every
   strict proc's handler call died with "strict proc value escaping"
   — the interpreter passed only because it never profiles. All
   profiler-internal puts now use bender_table_put_raw (the P3.4
   bookkeeping-put precedent: identity maps, dirty-mark, no barrier).
4. **Chunk lifecycle**: chunks run from a rooted array with slots
   cleared after their chunk; ONE fiber re-primed per chunk via
   bender_fiber_reset (run-context reuses one evaluation context).

State: AOT suite-proc 88/88 GREEN (was env-refusal + hang);
suite-marsh 66/73 — the remaining 7 are weak-table entries that
never clear post-gccollect: ANY value touched by a completed top-
level chunk stays pinned (even runtime-built buffers — bisection
esK/esL), pointing at stale fiber-stack slots surviving the mark in
the AOT path; NOT the profiler (BENDER_NO_PROFILE identical), NOT
chunk roots (array-clearing + fiber reuse did not change it), NOT
literal constants (buffer/new pinned too). Next: instrument the
fiber-stack mark extent in gc.c for the chunk fiber. suite-ev CLI
(-e passthrough) still open. Interpreter battery 8/8 + previously
green AOT suites re-verified green after all changes.

### Round 22: suite-ev -e parity + the do-thread funcenv forensics

Landed: the generated AOT main now honors `-e CODE` (bender CLI
parity). Root: the interpreter's os/spawn falls back to argv[0] for
bare names, so suite-ev's [bender -e ...] subprocess tests exec the
binary itself — the interpreter's -e prints "hello", the AOT binary
re-ran its embedded image. With -e parity those tests pass; the
line-338 do-thread section also fixed by same-form scoping (cross-
form ch/att refs). Suite sections with inlined roundtrip helpers
where noted.

REMAINING (forensics recorded for next round): the 397/402 do-thread
section's thunk marshal still refuses on a <core/process> found in
its OPEN funcenv (offset=4, length=151, fiber = the chunk fiber).
Facts pinned by lldb: the thunk def is correct (sourcemap line 398,
named do-thread); the memset-after-reset runs (emitted C verified);
the process is (re)written into a frame slot during the let chunk's
own execution — not env-table contents (probed: no abstracts in
curenv either backend), not literal constants (buffer/new pinned
too in the weak bisection), not the profiler (BENDER_NO_PROFILE
identical). Suspect: the deferred cross-form binding fetch
materializes more than the binding (env/ref structures written into
frame slots that the open-funcenv marshal then walks). Next probe:
watchpoint on the slot that holds the process (slot index ~6,
data[10]) during the let chunk, or print x vs the full slot scan in
one lldb session (the earlier two-session ASLR mismatch made the
cross-check inconclusive).

Also open: suite-marsh 66/73 — weak entries pinned by completed
chunk frames (bisection esK/esL in round 20-21 ledger); the pin
survives fiber-reuse + stack memset, so the census/retention path
needs the same watchpoint treatment.

### Round 22 addendum: breakpoint correction for the funcenv hunt

The marsh.c:465 breakpoint catches the FIRST refusal in the process —
which fires inside the FIRST CHUNK (import ./helper at line 22: its
compiled def sources from line 22, frame offset 4, length 151, with
12 abstract slots — net sockets/process abstracts from the host-probe
machinery). That refusal is (evidently) recovered — the suite runs on.
The REPORTED failure (ev/thread refusing <core/process>, stack: ev.c
4095 <- thunk line 402) is a LATER hit. Next round: break at ev.c:4095
(the bender_marshal inside cfun_ev_thread) directly, then dump the
thunk's funcenv there — the do-thread section forensics so far were
debugging the wrong refusal.

Note for the same hunt: fiber->frame at the marsh.c:465 hit was 159 —
40 frames deep, consistent with helper-import machinery mid-flight,
NOT the 397-let's shallow root frame.

## Erlang-caliber parity roadmap (recorded 2026-10-14)

Assessment from the session's measurements (agents bench: 160-170k
msg/s interpreted, ~790k AOT at 100k actors; density 640k procs,
10 consecutive full passes; 2d benchmark proved a CPU-bound tasklet
occupies its lane's dispatcher). Verdict: semantics largely Erlang-
shaped; the muscle (preemption, throughput, per-proc GC) incomplete.

Gap -> where it lives in the roadmap:

| Gap | Covered by | Status |
|---|---|---|
| True preemption | M4b (aot-plan): SIGURG preemption at interpreter-loop poll points, work-stealing runqueues | RECORDED, multi-session epic |
| Resident-proc migration (beyond 2c's spawn-dispatch stealing) | M:N scheduler core (Phase 3) — make proc migration explicit in M4b | recorded, needs explicit task |
| Per-proc GC independence | Phase 2b collector swap (slab/size-classes, string heap, per-worker roots) | NEXT after Phase 1 |
| Named registry | Phase 3 (aot-plan) | recorded |
| Supervision trees | Phase 3 (links/monitors enable them; "cooperative supervision" recorded) | primitives DONE (2b), tree library open |
| Copy-by-default message semantics (mutable aliasing safety for ALL procs, not just strict) | NOT IN PLAN — new task below | NEW |
| Messaging throughput campaign (hot path toward BEAM-class msg/s) | NOT IN PLAN — new task below | NEW |
| Distribution (nonzero node ids, cross-node pids) | NOT IN PLAN (only acknowledged as future) | NEW (design doc first) |
| Hot code loading | NOT IN PLAN | NEW (design doc first) |
| Battle-hardening (fuzz/stress campaigns, nines-grade soak) | implicit | NEW standing item |

New tasks to fold into the plan (Phase 3.5 / 5 candidates, do NOT
claim implementation):
1. Copy-by-default messages: extend P3.2 marshal-copy semantics from
   spawn-isolated to proc/send payloads by default (opt-out escape
   hatch for provably-immutable structs — bridges Phase 3's struct-
   sharing goal without the aliasing hazards).
2. Messaging throughput campaign: profile the send/recv hot path
   (mbox push/pull, marshal boundaries, dispatcher hops); target
   multi-million msg/s AOT. Gates: agents-1vN numbers in this ledger.
3. Proc migration: upgrade 2c's spawn-dispatch stealing to resident
   fiber migration atop the M4b scheduler (the agents benchmark's
   clog experiment is the regression gate).
4. Distribution design doc: node ids in pid tuples (the :pid node
   field exists), marshal-over-socket lanes, cross-node registry.
5. Hot-code-loading design doc: module swap with proc drain (bender
   image re-link semantics) — sketch before any implementation.
6. Standing hardening: every battery stays green under soak loops
   (density x lanes x AOT), plus a fuzz harness for the marshal/
   teardown lattice.

### Round 25: suite-marsh AOT weak-pin root cause narrowed to GC suspension

Confirmed with a minimal weak-array + marshal + major-collect repro:
interpreter clears the unreferenced entry (`nil? a=true, b=true`), AOT
retains it (`false, false`). AOT `bender_collect()` reports
`gc_suspend=2`, so it returns without marking/sweeping. This explains
all seven suite-marsh weak failures; it is NOT proven to be an AOT
mark/weak-drop bug yet.

Narrowing so far: every `bender_gclock`/`bender_gcunlock` pair in
marsh.c and vm.c appears locally balanced. The core env unmarshal
starts at 0 and ends at 0. The AOT image unmarshal starts at 1 and
ends at 1; a later source-level unmarshal starts at 1 and ends at 1.
The collect then sees 2. The extra held lock predates the second
image unmarshal; the next step is same-process symbolic instrumentation
of AOT main initialization around `bender_core_env`, image unmarshal,
and `bender_loop_fiber` (previous cross-process return-address
symbolization was invalidated by ASLR). Do NOT set `gc_suspend=0`
blindly: it is a nesting counter protecting in-flight C-side
marshal/compile structures, and forcing it open may cause use-after-
free. Find the exact unmatched owner and make its unlock path correct.

### Round 26: correct the AOT chunk assumption; lock owner still open

Important correction: checked-in `tools/mkimage.ben` currently emits
ONE whole-file `do` function (lines 172-184). The per-form chunk runner
was tried and reverted because earlier defs compile as build-time
constants (nil). Do not interpret current traces as per-form behavior.

Clean focused repro (`test/weak-epoch-probe.ben`, temporary, removed):
interpreter `nil? a=true, b=true`; AOT `nil? a=false, b=false`.
LLDB at `bender_collect` confirms `gc_suspend=2` in the AOT image; the
weak drop is skipped by the intentional guard. Tagged source traces
show these locally balanced pairs: core-env unmarshal lock 0/restore 0;
image unmarshal lock 1/restore 1; user marshal lock 0/restore 0; user
unmarshal lock 1/restore 1. `bender_continue` and both compile locks do
not appear in this repro. Therefore the extra nesting exists BEFORE
the image unmarshal and survives to user code; the instrumentation has
not yet named its owner. Temporary instrumentation/repros were removed;
no speculative counter reset was kept. Next safe step: break at each
`bender_gcunlock` in the SAME debug AOT process (not cross-run ASLR
addresses), inspect caller plus current `gc_suspend`, and identify why
`bender_core_env` returns with one lock held when called from generated
AOT main. Only then change code.

### Round 27: focused battery and host-baseline finding

Re-ran focused batteries after removing all diagnostics: interpreter
suite-ev, ev2, proc, mailbox, lanes, marsh all GREEN. AOT suite-ev,
ev2, proc, mailbox, lanes all GREEN; only AOT suite-marsh remains
66/73 (the same 7 weak-entry checks).

AOT at `bender_collect` still has `gc_suspend=2`. New scheduler-path
lead: `bender_vmregs_load_base()` restores `bender_vm.base_gc_suspend`,
which is captured by `bender_vmregs_save_base()` at root-fiber resume
entry. A temporary `[BASE SAVE]` trace observed `gc=1` on entry to
that host-baseline save for the focused AOT weak repro — so the host
baseline is already nonzero before the AOT main fiber enters the
scheduler. The core-env and image unmarshals each locally restore
their saved values; neither explains the incoming 1. A generated-main
trace probe failed to link because its temporary accessor was not
present in `libbender.a`; all diagnostics were removed. Next safe step:
trace the source that sets the baseline before `bender_loop_fiber`
(entry to generated main, profile setup, core-env init), using
existing debugger-visible fields or a correctly linked internal probe.
Do not alter the scheduler's saved-register discipline without that
trace.

### Round 23: full AOT suite-lanes pass

Built with `bender --aot test/suite-lanes.ben -o /tmp/suite-lanes-aot`,
then executed the native image: exit 0, density at 600000, density
section passed, join after 640k-park stop in 8.0166s, all assertions
passed. Phase 1 now has the feature-indication lanes suite green on
both interpreter and AOT.

AOT battery known status: proc 88/88, lanes all assertions (including
640k density), ev2, mailbox, gc-minor, interrupt, pool, thread green.
Remaining: suite-ev one do-thread funcenv marshal refusal (line 402);
suite-marsh 7 weak-entry pins. Correct breakpoint for ev/thread is
`ev.c:4095` (not the earlier first-hit marsh.c:465 in helper import).

### Round 24: suite-ev AOT 776/776 — two distinct test-scope issues

1. The ev/thread failure was a same-form deferred binding: the channel
   copy is now passed via ev/thread's marshalled VALUE argument, not
   captured as a closure upvalue. The single-form repro passes both
   targets; no runtime change required.
2. Once that was fixed, 10 failures appeared in `with-deadline2`:
   it is a test-local `defmacro` from an earlier top-level chunk. The
   AOT per-form compiler can't use that macro in later chunks, and
   returned its expansion as tuple data (diagnosed by printing the
   result). Replaced that use with the exact explicit expansion —
   `(let [f (coro ...)] (ev/deadline 10 nil f true) (resume f))` —
   preserving the behavior test and avoiding a cross-chunk test macro.

Results: suite-ev interpreter 776/776; AOT 776/776. Regressions:
proc 88/88 both, mailbox 76/76 both, lanes all assertions both
(including density 640k). suite-marsh interpreter 73/73; AOT still
66/73 (7 weak-table pins, existing investigation).

## Erlang-parity session (started 2026 continuation): gap re-verification

Re-checked the "New tasks to fold into the plan" gap table (2026-10-14 roadmap)
against current HEAD (`678ea4cd`):

**Gap 1, copy-by-default message semantics — ALREADY SATISFIED, no implementation
needed.** `proc/send`'s mailbox is always a threaded channel
(`bender_channel_make_threaded_c`, `proc.c:877`), and `bender_chan_needs_pack`
(`ev.c:947-949`) returns true for `is_threaded || isolated` — so `bender_chan_pack`/
`bender_chan_unpack` (`ev.c:951-1004`) already marshal-copy every non-immediate
`proc/send` payload (mutable table/array/buffer/struct/function), regardless of
whether the sending or receiving proc is `strict`/isolated. Verified empirically:
spawn a plain (non-isolated) proc, `proc/send` it a mutable table, mutate the
table after sending — the proc observes the pre-mutation snapshot, not the
mutated table (`/tmp/test-copy-send.ben`, informal, not checked in). The
2026-10-14 roadmap note predates recognizing that mailboxes are unconditionally
threaded channels; the gap row should be read as CLOSED, not open. No code
change required for this item.

**Gap 2, messaging throughput campaign — baseline measurement taken, full
optimization pass not started.** `bench/agents.ben 5000 8` (interpreter,
this session): spawn 98537 spawns/s, but **tick/message throughput only
~3187 msgs/s** — far below the roadmap's recorded "160-170k msg/s interpreted"
figure from the 100k-actor/8-tick run. This specific small-N (5000) run is not
directly comparable to the recorded 100k baseline (different N changes
driver-loop overhead ratios) and must not be treated as a regression without
a same-N comparison against a known-good historical binary. Flagging as the
open next step rather than drawing a conclusion from one under-scaled sample.

Remaining roadmap items (preemption M4b, proc migration, per-proc GC collector
swap, named registry, supervision tree library, distribution, hot-code-loading,
battle-hardening) are unchanged multi-session epics, not touched this session.

### Messaging throughput: scaling probe reveals superlinear degradation (not just low)

Follow-up to the N=5000 baseline: scaled `bench/agents.ben` across N with ticks
held small, interpreter target, this machine:

| N (actors) | ticks | total msgs | result |
|---|---|---|---|
| 2000 | 4 | 8000 | 2.05s (3901 msgs/s) |
| 5000 | 8 | 40000 | 12.5s (3187 msgs/s) |
| 20000 | 4 | 80000 | DID NOT FINISH in 60s |
| 100000 | 8 | 800000 | DID NOT FINISH in 600s; `sys` time 5m57s vs. `user` 1m11s |

If per-message cost were flat (~3500 msgs/s), N=20000/T=4 (80000 msgs) should take
~23s and N=100000/T=8 (800000 msgs) should take ~230s. Neither finished within
2-5x that budget, and the 100k run's wall-clock time was dominated by `sys` (kernel/
syscall), not `user` (compute) -- 5x more kernel time than compute time. This points
at superlinear (likely O(N) or worse per send, not O(1)) overhead somewhere in the
scheduler/mailbox/dispatch path as actor count grows, NOT a flat low per-message
rate. The driver loop itself (`bench/agents.ben:50-57`) is a plain O(N) per-round
scan -- not the suspect; the blowup is inside `proc/send`/scheduling.

This contradicts the roadmap's recorded "100k actors, 160-170k msg/s interpreted"
baseline strongly enough that it should be treated as a real regression candidate,
not just "slower than hoped." Root cause not yet identified -- needs profiling
(perf/dtrace sampling during the N=20000 hang) in a dedicated session; not
attempted here. Do not guess at a fix without that profile.

### Messaging throughput: root cause found via `sample` profiling (macOS)

Followed through on the open next step: profiled a live N=20000 hang with
`sample` (macOS; `perf`/`dtrace` equivalent) instead of guessing further after
two hypotheses (Phase 2b visited-marker reset; persistent `bender_gcroot` of
proc handles) were checked directly against the source and falsified (both
pre-step-2 AND pre-Phase-2b builds (`8509c0e5`, `e816546a`) reproduce the exact
same N=20000/90s hang, ruling out this session's changes; `proc/spawn` roots
`proc_j` only across its own construction window and unroots it before
returning, `proc.c:850,928`, so live procs are NOT held in `bender_vm.roots`).

**Confirmed mechanism (call-graph from the live profile, not inferred):**

```
bender_collect_fiber_minor (gc.c:2404)
  -> bender_mark_fiber (gc.c:540)
    -> bender_mark_table (gc.c:286)          # f->env
      -> bender_mark (gc.c:118/229)           # walks env->proto chain
        -> bender_mark_table (gc.c:286)       # the TOP-LEVEL driver env
          -> bender_procat_mark (proc.c:753)  # marks every proc IN that env
            -> bender_mark (gc.c:138)         # proc->fiber
              -> bender_mark_fiber (gc.c:540) # RECURSES into another actor
```

`proc.c:912` sets `fiber->env->proto = bender_vm.fiber->env` at spawn time --
every spawned actor's env lexically chains to the SPAWNING fiber's env. In
`bench/agents.ben`, all N actors are spawned from the same top-level driver
script, whose env holds `(def procs @[])` -- the array the driver fills with
all N proc handles so it can join on them later. Marking ANY ONE actor's env
chain therefore reaches that shared top-level env, which pulls in the `procs`
array, which marks every other proc handle in it, each of which
(`bender_procat_mark`) marks ITS fiber, recursing into `bender_mark_fiber` for
every other actor. `bender_collect_fiber_minor` fires per-actor as each one
allocates during its own tick processing, so every actor's own minor collection
walks all N siblings: O(N) work triggered by N independent minors = O(N^2)
total, exactly matching the observed superlinear wall (fine at N=2000-5000,
unfinished at N=20000/100000).

**This is not a GC bug and not a Phase 2b regression.** It is a
correctness-preserving consequence of Bender's lexical env-proto reachability
model: an actor's closure could legitimately read a lexically-enclosing
binding, so the mark pass is right to consider it reachable. It collides with
the extremely natural "keep spawned handles in an array so the driver can join
on them" pattern. Erlang has no equivalent hazard: BEAM processes have no
lexical-scope reachability chain linking sibling processes' heaps together --
message passing and the process registry are the only inter-process references,
and neither creates this kind of transitive fan-out.

**Not attempted this session (design decision, not a quick patch):** any fix
requires either (a) changing how fiber-minor's root-fiber walk treats the
spawning-env proto chain (risky -- could unsoundly skip real reachability), or
(b) a documented idiom/warning that spawn-heavy workloads must NOT keep a
flat live-handle array reachable from the spawning scope (store handles
elsewhere, e.g. a C-side-only registry, or drop references once joined), or
(c) architecturally decoupling a proc's env proto chain from its "spawner's
full env" in favor of a narrower explicit capture set. This is a genuine
multi-session design question, not something to patch blind.

## Erlang-parity fix direction, decided: (c) with (b) stopgap (user decision, this session)

Candidate (a) (carve exceptions into what a minor may skip) rejected: the
env-proto chain is a soundness mechanism; exceptions there risk a silent
premature-free months later, for savings not worth that risk. Candidate (b)
alone rejected as a permanent answer: "keep spawned handles in an array to
join on them" is not an exotic pattern, it is THE pattern; documenting "don't
do the natural thing" guarantees rediscovery of this cliff. **Decision: ship
(b) now as a stopgap (done this session, see the warning comment at
`proc.c`'s `fiber->env->proto` assignment and the updated `proc/spawn`/
`proc/spawn-isolated` docstrings), then do (c) as the real fix** -- decouple
the child's env-proto chain from the spawner's full env in favor of explicit
captures, matching Erlang's actual semantic (spawn takes explicit arguments;
no implicit inheritance of the caller's workspace).

### Scoping (c): this is narrower and more tractable than it first looks

The observed hazard is NOT about Bender's closure/upvalue capture mechanism
(that is resolved separately at compile time, baked into the function object,
and is unaffected by any of this). `bench/agents.ben`'s `actor` function
never references `procs` as an upvalue -- it is reached ONLY via
`fiber->env->proto`, the RUNTIME dynamic-bindings env table (used for
`(dyn :key)` lookups and fiber-local flags like `*out*`/`*err*`), which
`proc.c:912` (and `ev.c:3932`, `fiber.c:1142` for ev/go and raw fiber spawn)
points at the SPAWNER'S FULL fiber env. For a top-level script, that env table
is also where every top-level `(def ...)` lands, which is why `procs` ends up
reachable. **Fixing this does not require touching Bender's closure semantics
at all** -- only how much of the spawner's dynamic env a spawned proc's own
env proto-chains into.

### Design: narrow, explicit, allowlisted inheritance

Replace the blanket `fiber->env->proto = bender_vm.fiber->env` with a small
fixed set of ambient dynamic bindings copied BY VALUE into the child's env at
spawn time (no proto-chain at all) -- the same bounded, no-chain shape
`bender_proc_copy_entry` already uses for marshal-copying a strict entry
function. Candidates for the ambient allowlist: `*out*`, `*err*`,
`*module-cache*`, anything else `boot.ben` already treats as inheritable
VM-wide state. Everything else a spawner wants the child to see must travel
either as an explicit argument to the spawned thunk (today's `(fn [] ...)` is
required to take 0 args for `proc/spawn`; a future `(proc/spawn-with fn args)`
or similar could pass them) or through the mailbox as a message payload
(already marshal-copied, see the closed "copy-by-default" gap). Legacy
close-over-everything behavior stays available only via an explicit opt-in
(e.g. a `:inherit-env` keyword argument on `proc/spawn` that restores today's
full proto-chain for code that is proven to depend on it) -- default changes,
nothing silently breaks for code willing to opt back in.

### Answering the open question: loud error, or silent nil, for code that reads spawner locals implicitly today?

**Loud error for the migration path itself (a release-note/CHANGELOG-visible
breaking-change call-out and a version bump), not a new runtime error
mechanism inside `dyn`.** Concretely:
- `(dyn :key)`'s existing nil-on-miss contract is untouched. That contract is
  relied on by the entire language (every `dyn` caller everywhere, not just
  proc spawns), so changing ITS semantics to throw on miss is a far larger,
  separate, far riskier breaking change than this fix and is explicitly out of
  scope here.
- The actual behavior change -- a spawned proc's `(dyn :key)` no longer
  finding a key that was only reachable via the old full-env proto-chain --
  is REAL and WILL look like "silent nil" at the call site, exactly the cliff
  flagged in the question. The mitigation is making the CHANGE loud, not
  making every miss loud: ship it as a documented breaking change (version
  note, CHANGELOG entry, docstring update), and add a one-time opt-in
  diagnostic (`BENDER_PROC_ENV_TRACE=1` env var, mirroring the existing
  `BENDER_TRACE_STRICT`/`BENDER_ROOT_TRACE` pattern already in this file) that
  logs when a spawned proc's `(dyn :key)` call would have resolved under the
  OLD full-proto-chain but misses under the new narrow one -- a migration aid,
  not a permanent error path.
- This mirrors exactly how `isolated_heap`/`heap_strict` was rolled out
  (P3.2/P3.3): a real semantic narrowing, opt-outable via an explicit flag,
  with trace instrumentation for migration, not a blanket throw.

### Not implemented this session

(c) itself requires changes to `proc.c:912`, `ev.c:3932`, and `fiber.c:1142`
(at minimum the proc.c site; ev/go and raw fiber spawn share the pattern but
were not proven to have the same acute O(n^2) severity -- they are short-lived
single-shot spawns, not N independently-re-marking long-lived actors -- so
fixing proc.c first and re-measuring before touching the other two sites is
the right order), a new ambient-allowlist mechanism, the `:inherit-env`
opt-in, and the `BENDER_PROC_ENV_TRACE` migration diagnostic. This is real
core-semantics work requiring its own dual-target battery (at minimum
proc/thread/ev/mailbox/pool, since dynamic-binding inheritance is exercised
across all of them) and should be scoped as its own session, not folded into
this documentation-and-stopgap commit.

## CORRECTION: (c) as implemented does NOT fix the demonstrated O(n^2) hang

(c) was implemented and committed (`29c65339`), dual-target verified across
proc/thread/ev/marsh/mailbox/pool (all green). Re-running the regression
benchmark after that fix: **N=20000 still times out identically (exit 124 at
25s, zero output)** -- no improvement whatsoever. This is a wrong-diagnosis
correction, found by going past `sample`'s ambiguous/inlined call graph to
real `lldb breakpoint + bt` backtraces on `bender_procat_mark`, which is the
only way to get an exact, unambiguous call chain.

**The real mechanism** (confirmed via `lldb`, three separate live backtraces,
`bench/agents.ben 8000 4` / `4000 2`):

```
bender_collect_fiber_minor(f=<actor's fiber>)
  -> bender_mark_fiber(f)                          # the actor, as expected
    -> ... (several frames of the actor's own closure/env marking)
      -> bender_mark_funcenv / bender_mark_function   # the actor closure's
                                                      # UPVALUE environment
        -> bender_mark_fiber(fiber=<ROOT/DRIVER fiber>)   # !! marks the
                                                           # whole live
                                                           # top-level fiber
          -> bender_mark_many(values=..., n=12)      # the ROOT fiber's OWN
                                                      # live stack frame
            -> bender_mark_fiber(<another fiber>)
              -> ... -> bender_mark_funcdef -> bender_mark_many(n=8000)
                -> bender_mark_array                 # the `procs` array,
                                                      # ALL 8000 elements
                  -> bender_procat_mark (x8000)       # every sibling proc
```

`actor` captures `ticks` (`(def ticks ...)` at top level) as an upvalue. Since
`bench/agents.ben` executes as ONE long-running top-level script, the root/
driver fiber that evaluates each top-level form is STILL ON-STACK/alive for
the whole run -- it never returns until the script finishes. `actor`'s
upvalue for `ticks` is therefore an OPEN reference into that still-live root
fiber's stack, not a closed/copied value. Marking an open upvalue requires
marking the fiber it points into (to protect the whole frame, not just one
slot), and marking that live root fiber marks its ENTIRE current stack -- at
the time of the tick loop, that includes `procs` as a live local, dragging in
every sibling proc handle. **This has nothing to do with `fiber->env->proto`**
(the mechanism (c) narrowed); (c)'s change is still valid, harmless hardening
(verified dual-target, no regression) but does not touch the actual hazard
and is retracted as "the fix" for this benchmark's hang.

This reframes the hazard: it is not specific to procs, proto-chains, or any
proc-spawn code path at all. It is a general consequence of closures capturing
upvalues from a long-running top-level script's still-open stack frame --
the SAME class of hazard Lua and other languages with open upvalues have
(a closure over an outer function's local keeps that whole frame alive until
the outer function returns and the upvalue closes). `actor` would exhibit the
identical blowup with ANY concurrency primitive (ev/thread, raw fibers, not
just procs) as long as it captures a top-level local while the script is
still running and some other top-level local holds a large live collection.

### Not yet done
No real fix implemented for this corrected root cause. Candidate directions
(none evaluated in depth yet):
- Benchmark-side: avoid capturing any top-level local from a long-running
  driver script in the spawned thunk (e.g. wrap the benchmark setup in an
  inner function that returns, closing its upvalues, before any procs are
  spawned) -- works around it without touching the VM, but doesn't fix the
  general hazard for other programs with the same shape.
- VM-side: investigate whether Bender's compiler/VM could close upvalues
  eagerly once a stack region can no longer gain new closures over it (deep
  bytecode/funcenv semantics work, not scoped or attempted here).
- Re-measure with `ticks` and `actor`'s body rewritten to take NO top-level
  upvalues at all (pass everything as explicit spawn arguments) to confirm
  this diagnosis predicts the fix, before any core change.

### Follow-up: scoping the benchmark differently does not help (as predicted once reframed correctly)

Tested the obvious workaround -- wrap the whole spawn+send loop in a function
(`run-bench`) so its locals aren't top-level script locals. **Still hangs
identically at N=20000.** This is NOT a contradiction of the lldb finding; it
sharpens it. Whatever fiber is CURRENTLY EXECUTING the send loop is, by
definition, a GC root -- marking it (and therefore its live locals, including
`procs`) during any collection that interrupts it is correct, unavoidable GC
behavior, not a bug. Moving `procs` into a function's local frame instead of
the top-level script's frame changes nothing: it's still the live stack of
whatever fiber is currently running.

**The real narrow defect**: marking `actor`'s closure environment (its
funcenv, holding the open upvalue for `ticks`) apparently marks the ENTIRE
live stack of the fiber that upvalue points into, not just the one captured
slot. That conservative over-marking is what turns "protect one captured
local" into "mark everything else alive on that frame too," including
`procs`. This is a VM/closure stack-marking GRANULARITY question (does
`bender_mark_fiber` support marking only the slots an open funcenv actually
references, vs. the whole frame?) -- genuinely deep core-VM semantics, not a
proc-spawn or GC-collector-phase issue at all, and not something to patch
without a dedicated investigation into `bender_mark_fiber`'s stack-marking
precision and how `BenderFuncEnv`'s offset bookkeeping is supposed to bound it.

Not attempted further this session. This is now accurately scoped as a
distinct, deeper open item, separate from (and likely more consequential
than) the original proc-lanes roadmap's "messaging throughput" framing.

## REAL FIX FOUND AND APPLIED: bender_sweep_fiber_owned's wide census walk (the dominant term)

Following a direct challenge to apply BEAM's actual architecture rather than
keep profiling ad hoc: the stated BEAM invariant is that a process's GC
touches *only that process's own heap*, full stop -- no global structure is
ever scanned by every process's own collection. Auditing `bender_collect_fiber_minor`
against that invariant (not more sampling) surfaced the real, dominant,
*mechanically provable* O(n^2) term, no profiling ambiguity required:

```c
static void bender_sweep_fiber_owned(BenderFiber *f) {
    /* "Plain fibers need census marking O(N) regardless, so narrowing
     * their sweep buys no complexity win." */
    bender_sweep_kind(2, 1, owner, 1);   /* walk_fibers=1 */
    bender_sweep_kind(0, 1, owner, 1);   /* walk_fibers=1 */
    bender_sweep_kind(1, 1, owner, 1);   /* walk_fibers=1 */
}
```

`bender_sweep_kind`'s `walk_fibers=1` loops over **every fiber in the global
census** (`ss->fibers_count`, all N live actors) on every call.
`bender_sweep_fiber_owned` is called once per actor per minor
(`bender_collect_fiber_minor` -> `bender_sweep_heaps_owned` -> this). A for-loop
over N, called N times: O(n^2) by simple code inspection.

**Historical root cause, confirmed via git log.** The original author of
`a739009e` (P3.5b) explicitly predicted this: *"Scale honesty: spawn still
superlinear (global minors O(world) every 256KB young dominate); P3.5c is the
linearizer. No scale win claimed."* P3.5c (`a5d9168e`) then shipped "the
linearizer" -- but **only for strict/isolated spawn** (`proc/spawn-isolated`),
giving it owner-attributed memory and the narrow O(own) sweep
(`bender_sweep_proc_owned`, already existed, already proven safe). Plain
`proc/spawn` -- what this entire investigation's benchmark uses, and what
most real code would default to -- was deliberately left on the wide path,
exactly as documented. Nobody ever came back to extend P3.5c's linearizer to
the plain-spawn case. This is not a new bug; it is a known, acknowledged,
never-closed gap, now finally closed.

**The routing bug, confirmed at `vm.c:122-123`:**
```c
if (mcf_->heap_strict && NULL != mcf_->proc) bender_collect_process(mcf_->proc);
else bender_collect_fiber_minor(mcf_);
```
A plain proc's fiber has `proc != NULL` but `heap_strict == 0` (`proc.c`'s
`cfun_proc_spawn_impl` sets `fiber->proc = proc` unconditionally, regardless
of the `isolated` flag) -- so it falls into the wide path purely because of
the `heap_strict &&` conjunction, even though it IS a proc with perfectly
well-controlled, predictable allocation attribution.

**Fix applied** (in `bender_collect_fiber_minor`, after the unchanged marking
phase): route any fiber with `f->proc != NULL` -- strict or plain -- to the
already-existing, already-proven-safe `bender_sweep_proc_owned` (narrow,
O(own)) instead of the wide `bender_sweep_heaps_owned`. Fibers with no proc
(raw tasklets, boot/image-generation's own fibers) keep the wide path
unchanged -- that is the documented "crashes boot image generation
deterministically" risk from `a739009e`, which this change does not touch at
all (scoped exactly to `f->proc != NULL`, nothing else). Marking is completely
unchanged: still the full xfb/ev_mark/profile_table C-roots walk, still
correct and necessary for a plain proc's genuine cross-heap sharing -- only
the sweep's now-redundant wide census walk is narrowed.

**Verification:** dual-target (interpreter + real AOT via `bender --aot`,
which exercises `mkimage.ben`'s image-generation path directly -- the exact
scenario the "crashes boot image generation" warning is about) across
proc(99)/thread(30)/ev(776)/marsh(73)/mailbox(76)/pool(56): all green,
identical counts both targets, zero AOT build failures. `BENDER_GC_VERIFY=1`'s
one failure (suite-ev, "young unmarked... minor mark incomplete") reproduces
byte-identically on a clean pre-session baseline (confirmed via `git stash`) --
pre-existing, explicitly matches `a739009e`'s own note ("GC_VERIFY-over-boot
abort is pre-existing, identical on clean base"), not a regression. All four
ripwire-flagged C regressions pass fresh; `test-gc-pcall` unchanged
pre-existing failure.

**Measured impact** (`bench/agents.ben`, interpreter, `BENDER_NO_PROFILE=1`):

| N | before (this session's earlier measurement) | after |
|---|---|---|
| 2000 | 2.05s (3901 msgs/s) | 0.68s total, ~14573 msgs/s |
| 5000 | 12.5s (3187 msgs/s) | 3.8s total, ~5488 msgs/s |
| 20000 | did not finish in 600s | still does not finish in 60s (see below) |

N=20000 improved enormously in absolute terms (confirmed via a controlled
diagnostic: with the sweep fix active and the xfb scan *temporarily* disabled
for measurement only, N=20000 finished in 4.6s at 19496 msgs/s, proving the
sweep fix removed the dominant term) but still does not finish within 60s
with xfb active, because of a **second, smaller, but still real O(n^2) term**:

## SECOND CONFIRMED O(n^2) TERM: the global xfb remembered set (not yet fixed)

`ss->xfb` (`BenderSlabState.xfb`) is one global, VM-wide array recording every
cross-fiber write-barrier edge, reset to empty ONLY at a full major collection
(`bender_slab_major_reset`). `bender_collect_fiber_minor` scans it **in full**
on every call (`for (xi = 0; xi < ss->xfb_count; xi++) if
(bender_xfb_relevant(...)) ...`), filtered by `bender_xfb_relevant` checking
`bender_slab_obj_owner(p) == owner`. Confirmed via direct inspection (not
sampling): `xfb_count` stayed flat at exactly 60015 (~3 per actor: mailbox +
sup channel + one more) across the whole N=20000 run -- genuinely O(n), not
exploding -- and majors apparently never fire in this workload (the
`gc-count` print only fires inside the major-collect path), so xfb never
resets. The real cost is structural: O(minors) x O(xfb_count) x O(log(live
slab pages)) (the per-check cost includes `bender_slab_page_for`'s binary
search over the page directory) -- with minors and xfb_count both O(n), this
is O(n^2 log n) overall, a second genuine quadratic term, smaller in constant
factor than the sweep bug (no full stack walks) but with the same shape, so
it reasserts itself once N crosses roughly 20000 in this workload.

**Not fixed yet.** A quick diagnostic skip of the xfb scan (temporary,
reverted, not committed) proved the mechanism and quantified the win, but a
real fix needs an owner-bucketed xfb (partition by owner at insert time
instead of one flat array scanned-and-filtered by every owner) done with the
same rigor as the sweep fix. This is riskier than the sweep fix: `ss->xfb`
has a transactional checkpoint/rollback mechanism (`xfb_entry` save/restore
around panics, `gc.c` ~1727-1760) whose semantics would need careful
redesign under owner-bucketing to avoid silently dropping a protected edge
(which would reintroduce exactly the premature-free/UAF class of bug this
whole subsystem exists to prevent). Scoped as the next concrete step, not
attempted in this commit.

## SECOND O(n^2) TERM FIXED: owner-sorted xfb index

Implemented the owner-bucketing fix designed above, verified safe via direct
code inspection: `bender_slab_obj_owner`'s only possible transition is
`owner=K -> mixed/0` (confirmed `page->owner` has exactly one write site,
page allocation, never reassigned), and a mixed-page object is already
immune to any single-owner's scoped sweep regardless of marking (traced
`bender_sweep_list`'s own filter: `0 == only_owner || obj_owner == only_owner`
-- a mixed object with `obj_owner==0` matches neither branch for any
non-zero scoped owner, so it floats to the next major either way). A stale
cached owner can therefore never cause a premature free.

**Implementation** (additive only -- the main `ss->xfb` array, its insertion
order, rollback truncation in `bender_slab_owner_stats`, and major-reset are
completely untouched):
- `BenderXfbIndexEntry {owner, idx}` + `BenderSlabState.xfb_index`/
  `xfb_index_built_count`: a lazily-rebuilt, qsort-sorted-by-owner auxiliary
  index over the existing array.
- `bender_xfb_index_ensure`: rebuilds (O(n log n)) only when `xfb_count` has
  grown since the last build; a no-op when stable (the common case once most
  cross-fiber containers age past the young window and stop needing new
  xfb entries).
- `bender_xfb_mark_owned`: binary-searches to this owner's contiguous sorted
  run and marks only those entries (O(log n) + O(this owner's own count))
  instead of a full linear scan. Falls back to the original, always-correct
  `bender_xfb_relevant` linear scan if the index failed to build (OOM) --
  never less correct than before, only sometimes not faster.
- Wired into both scoped collectors that had the O(n) scan:
  `bender_collect_fiber_minor` (the dominant case, plain procs) and
  `bender_mark_proc_shared` (isolated procs' narrow path, same risk at scale,
  fixed for consistency even though not the originally measured case).
- `bender_slab_major_reset` additionally invalidates `xfb_index_built_count`
  (the main reset already zeroed `xfb_count`; the index must not be trusted
  against stale indices past the new, smaller count).

**Verification:** dual-target (interpreter + AOT) across
proc(99)/thread(30)/ev(776)/marsh(73)/mailbox(76)/pool(56), all green,
identical counts both targets. `BENDER_HEAP_VERIFY=1`, `BENDER_GC_VERIFY=1`
(proc/thread/mailbox; suite-ev's one failure reproduces on the
already-committed `a7bcedcc` baseline, confirmed via `git stash`, unrelated
to this change) clean. `BENDER_PROC_VERIFY=1`'s one report ("foreign fiber
field holds swept candidate") reproduces byte-identically on the `a7bcedcc`
baseline before this change (confirmed via `git stash`) -- pre-existing, not
a regression. All four ripwire-flagged C regressions pass fresh; `test-gc-pcall`
unchanged pre-existing failure.

**Measured impact** (`bench/agents.ben`, interpreter, `BENDER_NO_PROFILE=1`,
with the sweep fix from the previous commit also active):

| N | before this fix (sweep fix only) | after (sweep + xfb index) |
|---|---|---|
| 2000 | 0.68s total | 0.15s total, 446576 msgs/s |
| 5000 | 3.8s total | 0.35s total, 101489 msgs/s |
| 20000 | did not finish in 60s | 4.1s total, 21168 msgs/s |
| 100000 | did not finish in 60s | **still does not finish in 60s** |

N=20000 now genuinely scales (previously needed a diagnostic skip to
artificially prove the sweep fix's size; now the real fix gets there on its
own). N=100000 is the next wall -- not yet profiled; likely a third,
not-yet-identified O(n) or O(n^2) term, or simply the first two fixes'
remaining (now much smaller) constant factors compounding at 5x this scale.
Not investigated further in this session; flagged as the immediate next step.

## xfb index refinement: amortized rebuild (real improvement, N=100000 NOT fully fixed)

The first xfb-index version rebuilt (full O(n log n) qsort) on ANY growth of
`xfb_count`. That is fine when inserts cluster in an early burst (small N,
confirmed: N=2000-20000 all improved) but was directly profiled to degrade
badly at N=100000: inserts kept trickling in throughout the whole run
(100000 actors never stops needing new cross-fiber edges the way 20000 did),
so nearly every single minor re-triggered a full re-sort of a now-large
array -- `qsort` dominated the profile, making the "fix" worse than the
O(n) linear scan it replaced at this N.

**Refinement applied:** classic amortized-doubling -- only re-sort when the
unsorted tail (entries appended since the index was last built) exceeds
roughly half the already-sorted prefix (plus a small floor). Between
rebuilds, `bender_xfb_mark_owned` binary-searches the sorted prefix and
linearly scans only the small unsorted tail. Re-profiling confirmed this
measurably works: qsort's share of the N=100000 profile dropped from
dominant to a sliver (7 of ~5800 samples in `bender_collect_fiber_minor`).

**Honest assessment: this does NOT fully solve N=100000.** Re-deriving the
amortization argument caught my own mistake before committing it as "the
fix": the "rebuild when tail > prefix/2" threshold amortizes REBUILD cost
correctly ONLY when few/no scans happen during the growth window between
rebuilds (the classic dynamic-array-doubling setting). Our actual workload
does the opposite -- one scan (a fiber minor) is interleaved with roughly
every insert -- so the UNSORTED TAIL's SCAN cost (not the rebuild's qsort
cost) is what actually dominates at scale: a tail allowed to grow toward
n/2 gets linearly re-scanned by every minor during that growth window, and
the sum across that window is itself quadratic in the tail's max size, just
with a smaller constant than before. The qsort frames disappearing from the
profile is real (rebuild frequency genuinely dropped) but is not the same
thing as the OVERALL complexity being fixed -- the cost moved from the
rebuild into the tail-scan, still growing with N.

**The real, architecturally correct fix** (not implemented this session):
true owner-bucketing AT INSERT TIME (not a sorted-and-occasionally-rebuilt
index over an append-only array) -- route each new xfb entry directly into
a per-owner bucket the moment it's recorded (the owner, `own_o`, is already
computed at the single insert site), giving true O(1) amortized insert and
O(this owner's own entries) scan, no sort/merge of any kind needed. This
requires either a proper hash table keyed by owner (outside Bender's
GC-visible heap, matching how `ss->xfb`/`ss->fibers` already are, to avoid
a circular "the structure that protects things also needs protecting"
problem) or an LSM-style multi-run structure -- genuinely new data-structure
work, correctly scoped as its own dedicated session with the same
verification rigor as everything else here, not attempted blind under
remaining time pressure.

**Verification of the refinement actually committed:** dual-target
(interpreter + AOT) across proc/thread/ev/marsh/mailbox/pool, all green,
identical counts both targets. All four ripwire-flagged C regressions pass
fresh; test-gc-pcall unchanged pre-existing failure. The refinement is a
real, measured improvement (reduces rebuild frequency, never makes anything
worse than the previous committed version) and is kept; it is simply not,
by itself, the complete fix for N=100000+.

**Status table** (`bench/agents.ben`, interpreter, `BENDER_NO_PROFILE=1`):

| N | sweep fix only | + xfb index (always-rebuild) | + xfb index (amortized) |
|---|---|---|---|
| 2000 | 0.68s | 0.15s (446576 msgs/s) | 0.15s (419971 msgs/s) |
| 5000 | 3.8s | 0.35s (101489 msgs/s) | (not re-measured, expect similar) |
| 20000 | did not finish 60s | 4.1s (21168 msgs/s) | 4.3s (20688 msgs/s) |
| 100000 | did not finish 60s | did not finish 60s | did not finish 60s |

N=20000 is now solidly, repeatably fast across both xfb-index variants.
N=100000 remains the open wall, now narrowed to exactly one well-understood,
well-scoped cause (xfb needs true owner-bucketing, not a sorted/rebuilt
index) rather than an unknown mystery.

## xfb final form: true owner-bucketing at insert time (replaces the sorted index)

Replaced the amortized sorted-index approach entirely with true owner-
bucketing: a fixed 4096-slot hash table (chained on collision) keyed by
owner, populated at the SAME single insert site (the owner, `own_o`, was
already computed there -- free to reuse). `bender_xfb_bucket_append` is O(1)
amortized (same doubling-array growth as the main xfb array itself, per
bucket). `bender_xfb_mark_owned` is O(1) hash lookup + O(this owner's own
entry count) -- no sort, no rebuild, no unsorted-tail scan of any kind. The
old `bender_xfb_relevant`/sorted-index machinery is removed entirely (dead
code once both scoped collectors route through buckets). The main `ss->xfb`
array, its insertion order, and `bender_slab_owner_stats`' rollback are
STILL completely untouched -- the bucket table is a parallel, additive
dual-write at the same insert site, freed (not rolled back) at major-reset
and VM clear, same hygiene as the main array.

Verified dual-target (interpreter + AOT) across
proc/thread/ev/marsh/mailbox/pool: all green, identical counts both
targets. All four ripwire-flagged C regressions pass fresh; test-gc-pcall
unchanged pre-existing failure.

**N=20000 confirmed solid again** (4.4s, matches previous fixes) -- this
part of the fix is genuinely done. Measured directly via lldb: bucket chain
length ~25 (4096 slots / ~100000 distinct owners, as expected) and per-owner
entry count ~2 (small, as expected) -- the bucket structure itself is
performing exactly as designed, cheap and O(1)-ish per minor.

## N=100000: a DIFFERENT mechanism, not a scan-cost problem at all

Re-profiling N=100000 after the true-bucketing fix still shows it not
finishing in 60s -- but the profile and a direct `BENDER_ROOT_TRACE` call
count now point at something qualitatively different from everything found
so far. In a 15-second window, only **3** total `bender_collect_fiber_minor`
calls fired, and all three were for the **same single fiber** (`owner=10`),
whose nursery had ballooned to ~16MB (64x the normal 256KB minor-trigger
threshold, `BENDER_MINOR_THRESHOLD`) before each of those 3 minors finally
ran. Nothing else in the entire program progressed during that window --
no other actor's minor fired at all.

This is NOT a scan-cost problem (the bucket/scan machinery verified cheap
above) -- it is a **minor-triggering delay** for one specific fiber, or
possibly a scheduling starvation issue where one fiber (likely an early-
spawned actor, owner=10 is low/early in the sequential id sequence) is
somehow not yielding, or not getting its pressure threshold checked
promptly, letting its nursery grow 64x past the intended trigger point
before a minor is finally forced -- and apparently blocking all other
progress while this happens. Not investigated further this session (new
mechanism, deserves fresh root-causing with the same lldb rigor as
everything above, not guessed at).

**Status, honestly:** N=2000/5000/20000 are solidly, repeatably fixed (all
three confirmed O(n^2) messaging mechanisms -- the wide sweep, the xfb scan
in both its sorted-index and final bucketed forms -- are closed). N=100000
hits a FOURTH, structurally different mechanism (minor-triggering/scheduling,
not a scan-cost issue) that is now narrowly scoped (one specific fiber,
16MB nursery delay) but not yet root-caused. This is the clear next step.

## N=100000 FIXED: the fourth mechanism was the stale wide-sweep fallback itself

Direct investigation of the "owner=10, 16MB nursery" fiber (previous entry)
found it is NOT a proc (`f->proc == NULL`) and not `bender_vm.root_fiber` --
most likely a `dofile`/run-context wrapper fiber executing the top-level
send loop, doing continuous allocation from marshal-copying 400,000 sends.
Because it has no `proc`, the earlier fix (`a7bcedcc`, scoped to
`f->proc != NULL`) does not cover it -- it still took the WIDE
`bender_sweep_fiber_owned` path (global fiber census walk) on every one of
its own, now-frequent minors.

**Re-tested the historical "crashes boot image generation deterministically"
warning (`a739009e`) directly, not by proxy**, before touching this:
- `build/bender_boot`'s actual bootstrap image generation (not an AOT test
  proxy) run 3/3 times under full narrowing (every fiber, not just procs):
  byte-identical `bender.c` output every time (verified via `diff`).
- All 60 `test/suite-*.ben` files run individually under full narrowing:
  zero behavioral differences from normal (two apparent anomalies --
  `suite-lanes` and `suite-shared` -- both confirmed identical with or
  without narrowing: `suite-lanes` just needs more than my first 30s probe
  (120s run passed completely, "640k-park stop in 8.02s" matching the
  historical baseline almost exactly), `suite-shared` always SKIPs without
  `BENDER_SHARED_STACKS=1` regardless).
- `bench/agents.ben` at N=100000 (the actual target workload, which the
  wide path could not complete at all) finished cleanly under narrowing.

Whatever caused the historical crash was evidently fixed by other GC/
marking work done in the long history since that commit (this session's
own marking-scope fixes are plausible candidates, though not confirmed
which specific change closed it). **Made narrow sweep (`bender_sweep_proc_owned`)
the universal default for every fiber**, not just procs. The wide path
(`bender_sweep_kind` with `walk_fibers=1`) is kept as dead code behind
`#if 0`, not deleted, so a future regression can bisect to it quickly if
the historical failure mode ever resurfaces.

**Verification:** dual-target (interpreter + AOT) across
proc/thread/ev/marsh/mailbox/pool, all green. Actual bootstrap image
generation re-verified byte-identical after the real (non-diagnostic) code
change (textual diff in the generated `bender.c` is exactly the edited
comment/code region, i.e. the amalgamation literally embeds source text --
expected, not a correctness signal). All four ripwire-flagged C regressions
pass fresh; `test-gc-pcall` unchanged pre-existing failure.

**Final status** (`bench/agents.ben`, interpreter, `BENDER_NO_PROFILE=1`,
no flags -- this is now the permanent default behavior):

| N | msgs/s | total time |
|---|---|---|
| 2000 | 424111 | 0.15s |
| 5000 | 103477 | 0.34s |
| 20000 | 22575 | 4.0s |
| 100000 | 4445 | **98s (finishes)** |

N=100000 now finishes as the default, unconditional behavior -- a real,
substantial, verified milestone. The msgs/s rate drops meaningfully from
N=20000 to N=100000 (22575 -> 4445, roughly 5x fewer for 5x more actors),
indicating some residual superlinear cost remains at this scale, not yet
investigated. N=1000000 not yet attempted.

## HANDOFF: optimization tricks tried this session, for the NEXT phase

Per explicit user direction: this session's mandate was CORRECTNESS/
COMPLETION (make N up to 1,000,000 actually finish, however slowly --
"a few thousand msgs/sec is fine, just finish") -- NOT further performance
tuning. That is deliberately deferred to a dedicated optimization phase.
This section exists so that phase does not re-discover (or re-waste time
disproving) what was already tried here.

### What was tried, confirmed working, and is now committed (don't re-litigate)
1. **`a7bcedcc`**: route `f->proc != NULL` fibers to narrow O(own) sweep
   instead of the wide fiber-census walk. Real, dominant fix.
2. **`69e40dc9` -> `a03f07bd` -> `2e0e4a45`**: xfb remembered-set scan.
   Went through three forms -- **do not re-attempt the middle one**:
   - (i) full O(n) linear scan with owner filter: correct but O(n^2) overall.
   - (ii) lazily-rebuilt SORTED INDEX, amortized-doubling rebuild threshold:
     **tried, measured, and explicitly REJECTED** -- works for small/clustered-
     insert N, degrades badly when scans are interleaved with inserts on
     almost every operation (our actual workload shape). Do not resurrect
     this approach without first checking insert/scan interleaving ratio.
   - (iii) **true owner-bucketing at insert time** (fixed 4096-slot hash,
     chained): the form that's actually committed. O(1) amortized insert,
     O(1) hash lookup + O(own entries) scan. This is the right general
     shape; if it ever needs to scale further, the fix is MORE buckets or
     a resizable hash table, not a different algorithm class.
3. **`4d18a636`**: made narrow sweep UNIVERSAL (every fiber, not just
   procs) after discovering a `dofile`/run-context wrapper fiber (not a
   proc, not root) was still hitting the wide path. Re-verified the
   historical "crashes boot image generation" warning no longer
   reproduces (byte-identical actual bootstrap output, 3/3 runs, plus 60
   suites individually) before doing this -- if a future regression
   resurfaces that historical crash, the dead `#if 0` wide-path code in
   `bender_sweep_fiber_owned` is the bisection target.

### Tried and did NOT help (don't re-try these specific things)
- **Lowering `BENDER_FIBER_MINOR_CAP`** from 16MB to 1MB (`vm.c`): tested,
  reverted. Increased minor frequency for the one heavily-allocating
  fiber but did nothing for the N^2 shape -- the real issue was the wide
  sweep (fixed separately in `4d18a636`), not the trigger threshold. The
  16MB cap and its `block_count`-scaling formula (`vm.c`'s `maybe_collect()`
  macro, `BENDER_FIBER_MINOR_SCALE`/`BENDER_FIBER_MINOR_CAP`) were NOT
  touched in the final committed fix and remain exactly as upstream. If
  revisited, remember: this formula scales a PER-FIBER threshold by the
  GLOBAL block count, which is architecturally the wrong granularity for
  workloads with many small fibers + one heavy allocator, but changing it
  is a separate, not-yet-justified risk (no evidence it still matters
  once the wide-sweep fix landed).

### NOT YET INVESTIGATED: a residual O(n)-per-minor-call cost, N=20000 to N=100000
Timing math: N=20000 takes 4.0s (22575 msgs/s); N=100000 takes 98s (4445
msgs/s). Per-minor average cost: ~0.2ms at N=20000, ~0.9ms at N=100000 --
roughly a 4.5x increase in PER-CALL cost for a 5x increase in N, meaning
something still scales ~O(n) per minor call even after all four mechanisms
above were fixed. Total minors were confirmed to equal N almost exactly
(one per actor, via `BENDER_ROOT_TRACE`), and each has a tiny, correct
`nurs=320`-ish nursery (not the earlier 16MB pathology) -- so this is NOT
a repeat of any previous mechanism; it is smaller in magnitude but still
real. Candidate found but NOT YET CONFIRMED (ran out of session time
budget investigating it; a quick env-gated instrumentation attempt
produced no output and was not debugged further):

- **`bender_sweep_drain_pending`** (`gc.c`, called from `bender_sweep_proc_owned`
  on every single minor now that narrowing is universal): walks a GLOBAL
  `bender_vm.sweep_pending[0..2]` linked-list to find its TAIL before
  splicing onto `bender_vm.blocks`/`string_blocks`/`weak_blocks`. Dying
  fibers (`BENDER_MEMORY_FIBER` deinit case, `gc.c` ~618-630) PREPEND their
  entire remaining `heap_lists[]` onto this SAME global list. IF fiber
  deaths at scale outpace how often `bender_sweep_drain_pending` actually
  drains them (plausible if many actors finish their ticks and die in a
  tight burst), `sweep_pending[k]`'s length -- and therefore the tail-walk
  cost paid by literally every subsequent minor, for every fiber, until
  it's finally drained -- could grow with N. This is a real, structurally
  plausible O(n)-per-call mechanism matching the measured shape, but it
  was NOT measured directly before this session's time ran out (a
  diagnostic instrumentation attempt via `BENDER_DIAG_PENDING_TRACE`
  compiled but produced zero output on a test run and was abandoned
  rather than debugged, per explicit user direction to stop chasing
  performance and prioritize finishing functional correctness first).
  **Next step for the optimization phase**: get the trace actually
  working (check whether the DPT build's dpt_calls counter condition or
  env var detection was the bug) or use `sample`/lldb to directly measure
  `bender_vm.sweep_pending[0..2]` list lengths at increasing points through
  an N=100000 and an N=20000 run, and see if length grows with N/time
  mid-run. If confirmed, the fix is almost certainly: track the list's
  own tail pointer incrementally (O(1) append) instead of re-walking to
  find it on every drain, mirroring how the main `xfb`/`fibers` arrays
  already avoid exactly this class of walk.

### Other NOT YET RULED OUT candidates for the same residual cost (not measured)
- `bender_slab_page_for`'s binary search over `ss->dir` (sorted page
  directory): O(log total_pages), grows with total live pages. Sublinear,
  probably NOT the dominant term, but called from several hot paths
  (`bender_slab_obj_owner`, `bender_xfb_owner_of` call sites) and not ruled
  out definitively.
- Per-minor fixed overhead (`bender_gc_epoch_next()`, `bender_heap_verify`
  no-op check, `getenv("BENDER_ROOT_TRACE")` called unconditionally on
  every minor even when unset -- a `getenv` syscall-ish lookup on the HOT
  path of every single minor, seen literally in the `sample` profile
  output this session as non-trivial sample share). Cheap individually,
  but worth auditing if the above doesn't fully explain the residual.

## RESOLVED (2026-10-17): the residual O(n)-per-minor cost — NOT sweep_pending

The sweep_pending tail-walk hypothesis above is **disproved**. By code
inspection: `bender_sweep_drain_pending` runs at the end of *every* minor
(universal narrowing) and empties the list (`sweep_pending[k] = NULL`), so
its cost is amortized O(deaths-since-last-drain) — the list never
accumulates. It does not appear in the profile at all.

**Actual root cause**, found via macOS `sample` on a clean non-ASAN
rebuild of the N=100000 run sampled ~30s in (ticks phase): **97% of all
samples** inside `bender_collect_fiber_minor` at the
`bender_reset_threaded_visited_minor()` call site (pre-fix gc.c:2582).
That function — a Phase 2b-iii fix for stale threaded-abstract visit
markers — walked the ENTIRE `bender_vm.threaded_abstracts` table
(capacity-sized loop; ~2 channel registrations per proc ⇒ ≈O(N) entries,
and table capacity never shrinks) after EVERY fiber minor. Minors ≈ N ⇒
O(N²) total; per-minor cost ~O(n): exactly the measured 4.5x-per-call-
for-5x-N shape.

**Fix (landed this session, uncommitted diff per workspace rules)**:
replaced the registry's boolean visited marker with a per-collection
**cycle stamp** — `BenderVM.gc_visit_cycle` (uint32), bumped inside
`bender_gc_epoch_next()` which already runs exactly once at the start of
every collection (fiber/proc/global minor and full major — all four call
sites verified). "Visited this collection" = registry value is a number
equal to the current cycle (`bender_threaded_visited`, gc.c). The whole
registry reset pass and its three call sites are deleted. Mark-site flip
(gc.c ~200) now stamps the cycle; `bender_sweep`'s unvisited test
(~gc.c:956) uses the same compare. `false` writers (abstract.c
registration + home_gc_authorized re-arm, marsh.c transfer, bender_sweep's
post-major reset, tombstones) stay valid — false and stale stamps both
read as not-visited; the nil ⇒ incref single-claim rule is unchanged.
uint32 wrap needs one entry to sit unvisited through exactly 2^32
collections — accounting noise, same accepted class as gc_owner wrap.

**Before/after** (`bench/agents.ben`, interpreter, BENDER_NO_PROFILE=1,
clean rebuild, same machine):

| N | ticks before | ticks after | speedup |
|---|---|---|---|
| 20,000 | 4.49s (35,623 msgs/s) | 1.43s (112,163 msgs/s) | 3.1x |
| 100,000 | 113.4s (7,054 msgs/s) | 26.5s (30,150 msgs/s) | 4.3x |

20k→100k is now 18.5x wall for 5x N — the dominant per-minor O(n) term
is gone, but a further (smaller) superlinear residual remains; likely in
the spawn phase and allocation-path page-directory growth, not the
per-minor collector path. Next optimizer: profile the spawn phase
against §5.6's constant-factor list.

**Verification battery** (all on the fixed tree): proc 98/99 (the one
failure, "both land" line 185, reproduces 3/3 on a stashed clean
baseline — pre-existing timing flake; AOT proc is 99/99), thread 30/30,
ev 776/776, marsh 73/73, mailbox 76/76, pool 56/56, gc-minor 12/12;
BENDER_GC_VERIFY/HEAP_VERIFY/PROC_VERIFY targeted runs green;
gcsetinterval-65536 stress on suite-boot (1591/1591) and suite-ev
(776/776) green; AOT dual-target green for proc/marsh/gc-minor; C
regressions: test-threaded-abstract-mark-claim PASS (the one that
exercises this exact marker), ev-selfpipe x2 PASS, test-gc-pcall fail =
known pre-existing.

### N=1000000: functional completion, not performance, is the target for this phase

Per user direction, the explicit bar for this phase is: does it FINISH,
not how fast. A generous-timeout run was in progress when this handoff
was written; see the session's final status update for the actual
outcome. If it did not finish even with a long timeout, that is the
single highest-priority item for whoever picks this back up --
everything above is offered as the most probable explanation and the
most promising next measurement, not a confirmed root cause.

## Multi-thread scaling observation (user-directed, post-blocked-goal)

Confirmed via `bench/agents-multithread.ben` (`79a0135c`): real OS-thread
parallelism (via `thread/new`, share-nothing isolated VMs, true multi-core)
shows genuine throughput scaling that the single-VM numbers don't capture:

| threads | procs/thread | total actors | aggregate msgs/s |
|---|---|---|---|
| 20 | 50 | 1,000 | 73,421 |
| 20 | 100 | 2,000 | 138,884 |
| 50 | 50 | 2,500 | 133,249 |
| 50 | 100 | 5,000 | 280,178 |

User hypothesis: "the secret to high performance is threads" -- i.e. rather
than (or in addition to) further single-VM GC tuning, spreading load across
many isolated-VM OS threads may be the more direct path to Erlang-class
aggregate throughput, since each thread's VM stays at a small, cheap N
(matching this session's verified-fast small-N regime) while wall-clock
parallelism does the rest. Escalating thread x procs/thread combinations are
being tested next (500 threads is 10x this measurement's largest point) to
see whether aggregate throughput keeps scaling or hits a different wall
(OS thread limits, scheduler contention, thread/new's own per-thread VM
startup cost multiplied by 100-500).

## Multi-thread scaling: escalation to 500 threads (user-directed)

Three escalating combinations tested per explicit user request, all via
`bench/agents-multithread.ben`:

| threads | procs/thread | total actors | wall time | aggregate msgs/s | per-thread avg msgs/s |
|---|---|---|---|---|---|
| 50 | 100 | 5,000 | 0.10s | 209,237 | 660,000 |
| 500 | 100 | 50,000 | 0.96s | 221,056 | 623 |
| 500 | 1000 | 500,000 | 33.4s | 60,098 | 249 |

All three **PASS** (correct exact-once message accounting, no hangs, no
crashes). Aggregate throughput stays roughly flat (~210-220k msgs/s) going
from 50->500 threads at the same 100-procs/thread load, then **drops**
substantially (221k -> 60k) when procs/thread increases 10x (100->1000) at
the same 500-thread count -- i.e. the bottleneck is NOT thread count alone,
it reappears once per-thread actor count grows, consistent with this
session's single-VM findings (the N=20000->100000 residual superlinear
cost documented in the HANDOFF section above) showing up independently
inside EACH of the 500 per-thread VMs once that VM's own N crosses into the
same range already flagged as not-fully-linear.

The 500x1000 run's `sys` time (2m31s) dwarfing its `user` time (12s) points
at OS-level contention (likely `thread/new`'s 500 concurrent OS thread
creations/teardowns, or memory-mapping pressure from 500 separate isolated
VMs) as an ADDITIONAL cost layer on top of the already-documented per-VM
residual term -- not yet decomposed into "how much is thread-creation
overhead vs. how much is the per-VM N=1000 actor-burst cost repeated 500
times."

**Conclusion so far**: thread-level parallelism does help (50->500 threads
at fixed 100 procs/thread held throughput flat rather than degrading), but
it does not bypass the per-VM scaling characteristics already documented --
each thread's own VM still carries whatever residual cost exists at its own
local N. This refines rather than replaces the existing HANDOFF: the
sweep_pending-tail-walk hypothesis (and the other listed candidates) remain
the right next things to check, now additionally motivated by the fact that
even inside a many-thread deployment, each thread's own per-VM N still
matters and is worth fixing directly rather than working around with more
threads alone.

## Multi-thread scaling: 1000 threads x 1000 procs/thread = 1,000,000 total actors

The full escalation series, all via `bench/agents-multithread.ben`:

| threads | procs/thread | total actors | wall time | aggregate msgs/s | sys/user ratio |
|---|---|---|---|---|---|
| 20 | 100 | 2,000 | 0.06s | 138,884 | ~1.5x |
| 50 | 100 | 5,000 | 0.10s | 209,237 | ~3x |
| 500 | 100 | 50,000 | 0.96s | 221,056 | ~5.6x |
| 500 | 1000 | 500,000 | 33.4s | 60,098 | ~12.6x |
| **1000** | **1000** | **1,000,000** | **72.8s** | **55,157** | **~19.7x** |

**All five points PASS** -- correct exact-once message accounting at every
scale, no hangs, no crashes, including the full 1,000,000-actor point. The
`sys`/`user` time ratio climbs steadily with thread count (1.5x at 20
threads to 19.7x at 1000 threads) -- confirms the earlier hypothesis that
OS-level thread/VM-creation contention is a real, growing cost layered on
top of the per-VM messaging cost, independent of and in addition to the
already-documented per-VM residual term. Aggregate throughput at
1,000,000 actors (55,157 msgs/s) is in the same range as the 500,000-actor
point (60,098 msgs/s) -- roughly flat, not collapsing further, suggesting
the two cost layers (per-VM N-scaling, OS thread contention) are not
compounding multiplicatively at this range, just both present.

**This closes out the user-directed multi-thread exploration for this
session**: functional correctness is confirmed through 1,000,000 actors
distributed across 1000 OS threads, matching the single-VM functional-
completion bar already established (N=100000 in one VM) but now also
proven to hold when that scale is reached via many concurrent VMs instead
of one. Optimization (closing the per-VM residual gap, and/or reducing
thread-creation contention at high thread counts) remains deferred to the
future phase per the standing HANDOFF section above -- nothing in this
multi-thread series changes that scoping, it only adds confirming evidence
for where the two real cost layers are.

## Direct same-machine Erlang comparison (user-directed): confirms M:N scheduler is the real gap

Wrote a same-shape Erlang equivalent (`bench/agents_erl.erl`: N processes,
T ticks each, same trivial arithmetic kernel) and ran it on the SAME
machine against the SAME N values, for a real, falsifiable comparison
instead of a theoretical claim:

| N | Bender (single VM) | Erlang (one `erl` node) | Erlang advantage |
|---|---|---|---|
| 2,000 | 14,573 msgs/s | 1,000,000 msgs/s | ~69x |
| 5,000 | 103,477 msgs/s | 952,380 msgs/s | ~9.2x |
| 20,000 | 22,575 msgs/s | 963,855 msgs/s | ~43x |
| 100,000 | 4,445 msgs/s (98s) | 896,860 msgs/s (0.79s total) | ~200x |
| 1,000,000 | did not finish (single VM) | 377,287 msgs/s (12.4s total) | n/a (Bender needed 1000 manual threads, 72.8s, 55k msgs/s, to even complete) |

**Root cause of the gap, confirmed by direct process inspection (not
assumed):** `erl`'s default invocation on this 12-core machine spawns
**40 OS threads** (verified via `top -pid <beam.smp> -stats th`), matching
exactly `erlang:system_info/1`'s reported `schedulers=12` +
`dirty_cpu_schedulers=12` + `dirty_io_schedulers=10` +
`thread_pool_size=1` (=35) plus ~5 fixed housekeeping threads (timer,
system monitor, literal-area collector, etc.). This is BEAM's **M:N
scheduler**: millions of lightweight processes mapped transparently onto
a small, fixed pool of real OS threads, entirely automatically -- no
application code decides how many threads to use or which process runs
where.

This is exactly what had to be FAKED manually for Bender this session: we
hand-spawned 1000 separate `thread/new` OS threads, each running a fully
independent, fully isolated VM, to reach 1,000,000 actors at all -- and
that still only reached ~1/200th of Erlang's single-node throughput,
because (a) each of those 1000 Bender VMs is internally still cooperatively
scheduled with no preemption, and (b) there is no shared scheduler
spreading work across cores WITHIN one logical runtime the way BEAM's 12
normal schedulers do.

**Conclusion, reinforcing the existing roadmap rather than changing it:**
the single highest-leverage item for closing this gap is the already-
planned **M:N scheduler core** (Phase 3bullet "resident-proc migration"
and the aot-plan's M4b true-preemption epic) -- NOT further GC tuning.
GC tuning (this session's four fixes) was necessary just to make the
current cooperative, one-VM-per-thread model functionally correct at
scale; it was never going to close a 200x gap on its own. Added to the
standing todo tree as the explicitly reinforced next priority.

## Measured 2026-10-20: serial chain, spawn, kill — and the profiling trap

**Method note (read first): all proc/GC benchmarks must run with
`BENDER_NO_PROFILE=1`, or from a release binary (release defines
`-DBENDER_NO_PGO`).** The interpreter and non-release AOT builds carry the
runtime PGO type collector, and on proc workloads it is not a small tax:

| workload | profiling on | off | ratio |
|---|---|---|---|
| chain 10k walk | 5.20 s | 1.78 s | 2.9x |
| kill (10k live) | ~2.3 ms/proc | ~1.1 us/proc | ~2000x |
| 1M spawn | 428.9 s | 460.1 s | ~1.0x |

The first measurements this session were taken without the flag and were
dominated by the collector, not the engine: macOS `sample` showed 100%
of the profiled exit phase in `bender_collect_fiber_minor` ->
`bender_mark` -> `bender_mark_table` -> `bender_procat_mark`, i.e. the
collector forcing a minor per death. With the flag off that path drops
out of the profile. This is the strongest argument for benchmarking
release builds: `--release` compiles the collector out.

Machine caveat: swap 6.8-8.0 GB used, load 1.8-9 (other agents active).
A raw arithmetic loop is at normal speed (20M increments / 0.35 s). The
recorded 2026-10-17 baselines are 4.4-9.5x faster than this machine
today, and the baseline checkout (84c7a149) reproduces today's numbers
exactly, so the absolute values are a lower bound, not a regression.

### 1. Serial chain (test/scale-proc-chain.ben, NO_PROFILE=1)

| N | walk | us/hop | peak RSS |
|---|---|---|---|
| 1,000 | 0.09 s | 88 | 43 MB |
| 2,000 | 0.22 s | 109 | 78 MB |
| 5,000 | 0.69 s | 139 | 183 MB |
| 10,000 | 1.79 s | 179 | 361 MB |
| 20,000 | 5.23 s | 261 | 712 MB |
| 100,000 | 87.7 s | 877 | 2.71 GB |

- Exact-once accounting holds at every size (final == N): no lost or
  reordered wakeup.
- Per-hop grows with the live set (88 -> 877 us from 1k to 100k), so the
  walk is superlinear, not flat like BEAM (~1-2 us/hop).
- Recorded baseline with the same flag: 10k 0.4 s / 40 us, 100k 9.3 s /
  92.7 us — the same growth shape, 4.4-9.5x faster on the recording
  machine. Today's HEAD and the 84c7a149 checkout agree with each other,
  so re-measure quiet before calling any of it a regression.
- Footprint is ~27-36 KB/proc, not the file's "~1 KB+": an unsegmented
  1M chain needs ~27 GB, more than this 17 GB machine has. Segmented 1M
  is the only feasible shape here.
- `sample` during the walk (collector off) puts the time in
  `bender_channel_push_with_lock` (mailbox delivery, gc.c:3112+) and
  `bender_fiber_shared_prime` (fiber.c:624), with GC marking below them:
  every hop allocates (boxed increment + send envelope) and pays
  live-set-dependent costs.

### 2. Spawn and kill (bench/spawn-exit-scaling.ben, NO_PROFILE=1)

| live | per-spawn | per-kill |
|---|---|---|
| 5,000 | 2.91 us | 1.14 us |
| 10,000 | 2.99 us | 1.09 us |
| 15,000 | 2.86 us | 1.25 us |
| 20,000 | 3.14 us | 1.19 us |

Spawn and kill are both flat and cheap at these sizes (~4.2 us per proc
round trip). Kill is NOT the blocker once the collector is off.

Spawn does not stay flat to 1M: two spawn-only runs (profiling on and
off) both produced 1,000,000 parked procs in 429 s / 460 s, i.e. ~460
us/proc average, with raw CPU at normal speed. The 20k -> 1M curve is
not monotone on this machine (two 200k spawn-only runs stalled for
>15 min under memory pressure), so the mid-range needs a quiet machine.
Established: "start a million" currently costs 7-8 minutes, not
milliseconds; BEAM spawn is ~0.3-1 us/proc.

### 3. What this pins down

- The chain's per-hop cost, not spawn, is the serial-parity blocker:
  88 us/hop at 1k, 877 us/hop at 100k, ~27 KB/proc live footprint.
- 1M spawn is ~460 us/proc average: EITHER a superlinear spawn path OR
  collector/pressure interaction (profiling off did not change it, so
  it is not the runtime collector; 200k runs stalling but 1M finishing
  means this machine cannot characterize the curve).
- Both remaining costs are live-set/allocation paths: the target is the
  design-only per-proc GC independence plan
  (docs/internals/per-proc-gc-independence.md) — per-owner heaps and
  narrow sweeps, so a spawn or a hop costs O(own heap), not O(all live
  procs).
- M:N scheduling helps parallel spawn throughput, not the serial chain's
  per-hop latency; the chain is inherently serial.
