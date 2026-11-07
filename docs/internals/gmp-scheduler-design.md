# G-M-P scheduler for Bender lanes: design pass

Status: **design only, nothing implemented.** It was written read-only against
`7d357a76` (code cache) while another agent was still editing
`src/core/{proc,ev,marsh,gc}.c` and `src/boot/boot.ben` (code-cache fixes,
`defproc`). Line numbers are a snapshot and will drift, so every citation also
names its function. Builds on the messaging and scheduler audit summarized in §0.

Requirements (user): keep **one heap + GC per lane VM**; M:N scheduling with
**work stealing**; **stacks that grow by copying**; `proc/spawn` at **~2 KB**
initial footprint, served from a **per-lane free list refilled in batches**; **keep
preemption**.

---

## 0. Verdicts at a glance

| piece | verdict | why, in one line |
|---|---|---|
| P = lane VM | **Correct** | heap, slab, symcache, GC, timers, poller and code-cache consumer are all per-VM already |
| M = OS thread, decoupled from P | **Defer; keep M ≡ P** | `bender_vm` is a TLS *struct* (state.c:34), there are ~1,140 `bender_vm.` sites plus ~60 other TLS statics, and blocking work already moves to the ev thread pool |
| G = proc | **Correct with one split** | a *live* G is bound to its P's heap. Only an **unmaterialized G** (a marshalled spawn) can move by pointer |
| Value stack grows by copying | **Already true** | `bender_fiber_setcapacity` reallocs, and every stack reference is an index (§2). Missing: shrink, pooled buffers, a smaller fiber struct |
| ≤ 2 KB per proc | **Feasible: ~1.1 KB target** | today 2,847 B marginal per *live* parked proc. Main savings: lazy sup channel, no env table, embedded mailbox, fiber ≤ 368 B |
| Per-lane pools | **Feasible after deregistration** | today procs are never swept: `serials` and `lane_local` keep them forever |
| Local runq + `runnext` + inbox | **Feasible; also fixes a starvation bug** | `bender_loop1` never polls while its queue stays non-empty (§5.1) |
| Steal phase 1 (unstarted, marshalled) | **Feasible** | marshalled bytes are malloc'd and touch no heap. Needs a pid directory and a process-global def store |
| Steal phase 2 (live / parked) | **Only (d), marshal-copy migration**, cooperative and coarse-grained | (a)/(b)/(c) break on per-VM keyword interning, mixed pages and inbound heap refs |
| Idle spin + EVFILT_USER/eventfd | **Feasible now** | replaces one `write()` per cross-lane wake. There is already a TODO at ev.c:3162 |
| Blocking-call P handoff | **Defer** | needs a switchable VM pointer and a free shared stack. Use the ev thread-pool offload instead |
| Preemption | **Keep the budget; add charging plus a sysmon flag** | async signal preemption is not sound for this VM (§10) |

Correction to the brief: the earlier `serials`-pruning attempt **regressed the
chain 5×**. It did not segfault (proc-spawn-scaling.md:87-98). The cause was an
O(live) scan every 256 spawns. That is the shape to avoid (§4.4).

---

## 1. The mapping, validated

```
            ┌──────────── process ────────────┐
 inbox ──▶  P1 = lane VM 1 (OS thread M1)      P2 ... PN
 (MPSC)     ├ heap: slab_state, symcache, GC   (same shape)
            ├ runnext  ─┐
            ├ runq ring ─┼─ live Gs (fibers): NOT stealable by pointer
            ├ pending-spawn deque (Chase-Lev) ── G-specs: stealable
            ├ timers (tq), poller (kqueue/epoll), wake handle
            ├ pools: G structs, value stacks, mailbox nodes
            └ pid-directory shard (origin = this lane)
```

* **P = lane VM.** Each lane is a full VM on its own thread
  (`bender_lane_thread_body`, proc.c:390). Everything a Go P owns is already
  per-VM here: the run queue (`bender_vm.spawn`, ev.c:873), timers (`tq`), the
  poller, the slab heap (gc.c:1246-1300 `BenderSlabState`) and the GC. The VM
  also owns one thing a Go P does not: **the heap itself.** That is the source of
  every difference below.
* **M = OS thread, kept 1:1 with its P.** §9 explains why decoupling is deferred.
* **G = proc.** `BenderProcess` (proc.h) holds a `BenderFiber`, and the fiber is
  the schedulable unit (`BenderTask{fiber,value,sig,expected_sched_id}`,
  ev.c:278-283). A Go G is heap-neutral because Go has one shared heap. A
  Bender G is made of objects on its P's slab pages, interned against its P's
  symcache, running its P's copy of the funcdef. Moving a live G therefore
  needs a heap transfer, not a pointer move (§8). So there are two kinds of G:
  * **G-spec:** a spawn request that has not been materialized: pid,
    capacity, def id and marshalled captures, all in malloc'd bytes. It is
    location-free and is what phase 1 steals.
  * **G-live:** a fiber in a P's heap. It can only move by copy, through its
    owner's cooperation (phase 2).
* **The "global run queue" becomes per-P inboxes.** The current per-lane `ctl`
  threaded channel (created in `bender_lanes_start_impl`, proc.c:1160) becomes a
  C MPSC inbox that the scheduler drains. A single Go-style global queue still
  appears, but only as the overflow of G-specs (§6).

---

## 2. Stacks

### 2.1 What exists

* **The value stack already grows by realloc-copy.** `bender_fiber_setcapacity`
  (fiber.c:697-707) does `bender_realloc(fiber->data, ...)`. Growth is by
  doubling: `bender_fiber_grow` (709-713), the push family (716-760),
  `bender_fiber_funcframe` (772-790) and `_tail` (912-990).
* **Initial capacity:** `fiber_alloc` clamps to ≥ 32 slots (fiber.c:499-505). The
  buffer comes from `array_allocate(sizeof(Bender), capacity)` (fiber.c:544), so
  it is **malloc'd, outside the GC heap**. A slot is 8 B (NaN-boxed on arm64 and
  x86-64, bender.h:315-324), so the minimum is **256 B**. Proc spawn asks for 16
  (`cfun_proc_spawn_impl`, proc.c:~1888-1897) and gets 32. A frame header is
  `BENDER_FRAME_SIZE` = 4 slots (bender.h:1168-1178).
* **Native C stack:** proc fibers use the lane-shared native mapping
  (`fiber->shared_stack = bender_vm.shared_stacks_on`, proc.c spawn impl;
  default on at vm.c:3742-3750; `bender_fiber_shared_prime` at fiber.c:614-631).
  So there is no per-proc native stack. Private native stacks (2 MiB reserved,
  64 KiB committed, grow-on-fault, fiber.c:55-72) are only for generators and
  fibers that yield with C frames. The shared-stack discipline is that **a proc
  only suspends with no live C frames** (bender.h comment on `shared_stack`).

### 2.2 Invariants that make copying safe (all hold today)

1. **Every stack reference is an index:** `frame`, `stackstart`, `stacktop`,
   `capacity` (bender.h:1017-1021) and `BenderStackFrame.prevframe`
   (bender.h:1168-1176).
2. **Closure environments on the stack are `(fiber, offset)`, never raw
   pointers.** See `env->as.fiber->data[env->offset + i]` in the upvalue ops
   (vm.c:2566-2612). They are detached into owned arrays by `bender_env_detach`
   (fiber.c:835-862) when a frame pops normally (fiber.c:1014) or lazily when
   the fiber is finished (`bender_env_maybe_detach`, fiber.c:893-908; GC
   gc.c:440).
3. **The interpreter's cached `stack` register is reloaded after any operation
   that may grow the stack** (the existing restore discipline around
   calls/funcframe).
4. **A C function's `argv` points into `fiber->data` and is invalid after any
   callback that can grow the stack** (the inherited Janet rule).

### 2.3 What changes

* **Shrink (new).** Only for a **parked** fiber: status pending, `suspend_mode
  == 0`, shared stack, no C frame. Invariant 4 forbids shrinking while a C frame
  is live; a parked shared-stack proc never has one. Do it at the owner's GC:
  when `capacity > 4 × max(stacktop, 32)`, realloc down to `max(2 × stacktop,
  32)`. This is Go's "shrink to half at GC" rule, and it is O(1) per parked
  fiber visited.
* **Pooled buffers (new).** Value stacks come from per-lane size-class free
  lists (§4) instead of `malloc`: classes 32/64/128/256/… slots. Growth beyond
  the pool class falls back to realloc. Release returns to the class list.
* **Initial size.** Keep **32 slots (256 B)**. Removing the dispatcher wrapper
  closure (`(fn [] (setdyn :proc-cross-pid …) (entry))`, boot.ben ~3795-3799)
  takes one frame off every proc's first call chain, so 32 slots covers a
  parked `(fn [] (proc/recv))` with no regrowth. A `BENDER_PROC_STACK_SLOTS`
  knob allows 16 for density experiments, but the clamp in `fiber_alloc` is
  shared with every fiber kind, so it would have to become a parameter rather
  than a constant.
* **The native stack does not change.** Copying a *native* stack (the real Go
  model) is unnecessary because procs never park with C frames, and it is
  unsound because C frames hold raw pointers.

---

## 3. Memory: today, the 2 KB budget, and the 1.31 KB figure

### 3.1 Reconciling 1.31 KB

The "1,000,000 procs in 1.31 GB" figure (lanes-and-captured-state.md:205-216)
counts bytes per proc **spawned**, with completed procs' pages recycled. The
same doc corrects itself at :218-239. The numbers that apply to a *live* set:

| measurement | B / live proc | source |
|---|---:|---|
| parked fan, before hybrid cursor | 5,856 | lanes-and-captured-state.md:229-233 |
| parked, after hybrid cursor `35befbb2` | **2,847** | proc-spawn-scaling.md:540-549 |
| wave @500K (1,523 MB) | ~3,000 | proc-spawn-scaling.md:549 |
| Erlang, same basis | 1,709 | ibid. |

The 2 KB requirement is therefore about **2,847 → ≤ 2,048 B**, not about 1.31 KB.

### 3.2 Today's per-proc objects (arm64, routed spawn)

From the gcalloc census (proc-spawn-scaling.md:593-637) checked against the
structs:

| object | bytes | allocator | note |
|---|---:|---|---|
| `BenderFiber` | ~400 (392 + `census_idx`) | slab → **512 class** (classes gc.c:1195: …384, 512) | ~112 B class slack |
| value stack | 256 | malloc (fiber.c:544) | 32 × 8 B |
| `BenderProcess` abstract | 64 head + 80 = 144 → 192 class | slab | head at bender.h:1241-1266 |
| sup channel | 64 + 176 = 240 → 256 class | slab, **eager** `bender_channel_make(8)` in spawn impl | only for the late-monitor rule (suite-proc test 11) |
| mailbox | ~240 + rings | **malloc**, lazy threaded channel (`bender_proc_ensure_mbox`, proc.c:1651; `bender_channel_make_threaded_c`, ev.c:2223) | pthread mutex is 64 B on macOS. First push allocates rings of 4 (ev.c:334-341): 32 B items + 128 B pending |
| env table + data | 48 + ~64 | slab | created only for `:proc-self` (spawn impl) and `setdyn :proc-cross-pid` |
| tuples ×6 | 384 | slab | pid, spawn msg, cross-pid, marshal copies |
| functions ×3 + funcenvs ×3 | 224 | slab | entry, dispatcher wrapper, marshal copy |
| funcdef | 169 | slab | **now removed by the code cache** (929d50fe) |
| pending-reader node | 24 + malloc header | malloc (ev.c:134-146) | per park |
| `serials` + `lane_local` entries | ~64 | two Bender tables | never pruned |

### 3.3 Target layout (≤ 2 KB, ~1.1 KB expected)

| object | target | how |
|---|---:|---|
| G struct (`BenderFiber`) | **≤ 368 B → 384 class** | Move the cold fields into a lazily allocated `BenderFiberExt`: native-stack fields (4×8), swap-suspension `saved_*` (≈40 B), `ev_stream`/`ev_state`/`ev_callback` (24 B). Shared-stack proc fibers never touch them. Reorder the int32 fields to remove ~5 pads |
| value stack | 256 | pool class 32 |
| `BenderProcess` with **embedded mailbox** | 64 + ~112 = 176 → **192** | mailbox = `{head, tail, count, cap, parked, flags}` (~32 B) replaces the threaded channel |
| sup channel | **0** | Lazy. The late-monitor rule is served from `proc->done` + `exit_reason`: `proc/monitor` on a dead proc synthesizes `[:down tag reason]` |
| env table | **0** | `proc/self` already uses `fiber->proc` (`cfun_proc_recv` fast path, proc.c:~2280). `:proc-cross-pid` becomes a C field |
| closure | ~96 | 1 function + 1 funcenv; the def is shared through the code cache |
| pid-directory slot | 8 | §7 |
| **sum** | **~1,000** | plus 10-20% slab slack ≈ **1.1-1.2 KB**, with ~0.8 KB headroom for payload |

Going below ~400 B needs the fiber folded into the proc; that is out of scope
(proc-spawn-scaling.md:586-591).

---

## 4. Per-lane pools

### 4.1 Where procs die, and where memory is actually freed

* **Completion:** `bender_loop1` (ev.c:~2546-2566) removes the fiber from
  `active_tasks`, sets `mbox->proc_alive = 0`, then runs one scoped
  `bender_collect_fiber_minor` (ev.c:2565). After that it pushes the sup event
  `make_supervisor_event` (ev.c:859-869, pushed at ~2601) for plain sup
  channels. That event tuple **carries the fiber object itself**.
* **Kill:** `cfun_proc_kill` (proc.c:2336) → `bender_cancel` → the same
  completion path.
* **Lane stop:** `:stop` → `proc/try-send :lane-stop` to every serial
  (boot.ben ~3886).
* **Memory release:** only in the sweep, in `bender_deinit_block` case
  `BENDER_MEMORY_FIBER` (gc.c:778-812). It dec-refs the ev state, runs
  `bender_ev_chanpends_deinit`, splices `heap_lists[]` onto `sweep_pending`, and
  calls `bender_census_remove`.

### 4.2 What blocks recycling today

1. **Nothing ever becomes unreachable.** The Bender `serials` table
   (boot.ben ~3785, ~3800) and the C `bender_lane_local` table
   (`cfun_proc_lane_register`, proc.c:1066) hold every proc ever spawned on the
   lane. The sweep never sees them.
2. **The fiber escapes** through:
   * the sup event `[:ok fiber task-id]`;
   * the monitor reaper (boot.ben ~3852, `(fiber/last-value fib)`);
   * `fiber/current`, `ev/all-tasks`, stack traces;
   * attached `FuncEnv`s of errored or killed fibers (`offset > 0` until
     detach).
3. **A lane-0 local handle is the `BenderProcess` object itself**, so user
   arrays hold it.
4. **The per-VM named registry** (`bender_vm.proc_registry`) is pruned only
   lazily on `whereis`/`register`.
5. **`sched_id` and `gc_owner` are identity tokens:**
   * stale `BenderTask`s, pending registrations and timeouts compare
     `sched_id` (ev.c:282, 1494, 2535);
   * slab page ownership and the xfb buckets key on `gc_owner`.

### 4.3 Design

```c
typedef struct BenderProcPool {          /* in BenderVM, one per lane */
    BenderFiber   *g_free;   uint32_t g_n, g_hi;   /* dead G structs, via ext link */
    BenderProcess *p_free;   uint32_t p_n;          /* proc+mailbox structs */
    Bender        *stk_free[6]; uint32_t stk_n[6];  /* value stacks: 32..1024 slots */
    uint32_t batch;          /* refill size, default 32 */
    uint64_t hits, misses, refills, trimmed;        /* proc/lanes-stats */
} BenderProcPool;
```

* **When a G is recycled.**
  * **Default, always safe:** at sweep. The `BENDER_MEMORY_FIBER` deinit path
    pushes the struct onto `g_free` instead of releasing its slab slot. This
    only happens after the existing deinit steps:
    1. `chanpends_deinit`;
    2. the `heap_lists` splice;
    3. `census_remove`;
    4. ev refcount.

    The slab freelist would otherwise recycle the slot anyway; the pool adds no
    unsafety and only skips re-initialization and slot-class churn.
  * **Eagerly, at completion:** only the **value stack** and the **mailbox
    nodes**, and only for **DEAD** (normal) completion. In that case every frame
    has popped, so every env is detached. Errored or killed fibers keep their
    stack for traces (debug.c reads `fiber->data`) until sweep. After eager
    release, `fiber->data = NULL; capacity = 0`. GC already skips frames of
    terminal fibers (the "BUG 2" guard in `bender_mark_fiber`, gc.c:~640-660).
* **Batch refill:** when `g_free` is empty, allocate `batch` G structs
  back-to-back from fresh 384-class slab pages, plus one 8 KiB chunk carved into
  32 × 256 B stacks.
* **Trim at GC:** at each lane major, release `max(0, n - max(batch, g_hi/4))`
  entries, where `g_hi` is the high-water mark since the last major. That
  bounds the pool to ¼ of peak live G's.
* **Reset on reuse:**
  * **Fiber:**
    * reset: `flags`, status NEW, `frame = 0`, `stackstart/stacktop`, `env = NULL`,
      `child = NULL`, `last_value`/`in_value`/`out_payload`/`interrupt_value = nil`,
      `resume_ctx = NULL`, `suspend_mode = 0`, ext `NULL`, `supervisor_channel = NULL`,
      `interrupt_requested = 0`, `stack_overflowed = 0`, `heap_strict = 0`,
      `proc`, `nursery_cur[] = NULL`, gc counters 0, `census_add`;
    * **keep `sched_id` monotonic, never 0**, so stale tasks can't match;
    * **take a fresh `gc_owner`** (`bender_fiber_init_owner`), so old pages
      and xfb buckets cannot attribute to it;
    * assert `heap_lists[] == NULL && chan_pends == NULL`.
  * **Proc:**
    * new pid (§7); mailbox drained (payloads freed); `stash = monitors = NULL`;
      `exit_reason = nil`; `done = trap_exit = killed = isolated_heap = remote_killed = 0`;
    * the named-registry entry was already removed at death (below).

### 4.4 Deregistration: what makes pooling possible, and what not to repeat

The failed attempt was an **amortized O(live) sweep** of `serials` every 256
spawns: it paid N/256 × O(N) on a chain where nothing dies
(proc-spawn-scaling.md:87-98). Pooling needs **event-driven, O(1)
deregistration at the death boundary**:

* Each proc carries its **directory slot index** (§7). The completion hook frees
  the slot: bump the generation, push the index onto the origin shard's free
  stack, then remove the per-lane `slot → BenderProcess*` mapping. No table is
  scanned.
* The Bender `serials` table disappears with the C-level dispatcher (§11 P2);
  `lane_local` becomes the slot array.
* Named registry: the completion hook removes `name → proc` if `proc` owns the
  name. This needs a back-pointer `proc->reg_name`.
* With the above, a finished proc is unreachable as soon as user code drops its
  handles and the sup event is gone. The sweep then feeds the pool.

---

## 5. Run queue

### 5.1 Today

`bender_loop1` (ev.c:2509-2665):

* calls `bender_expire_timeouts` **once at entry**;
* then `while (spawn.head != spawn.tail)` runs tasks FIFO (ev.c:2528);
* polls kqueue/epoll **only after the queue drains, or after a quantum
  expiry `break`s** (ev.c:~2573-2594).

The quantum is refilled on every resume (`quantum_remaining =
BENDER_QUANTUM_BUDGET`, vm.c:3472). So **a same-lane ping-pong of short procs
never empties the queue and never exhausts a quantum.** Timers, the self-pipe
(cross-lane wakeups) and I/O then starve on that lane. This is from reading the
code; the P0 test in §11 confirms or refutes it.

### 5.2 Design

```c
typedef struct BenderRunq {
    BenderTask  ring[256];  uint32_t head, tail;  /* owner-only: no atomics */
    BenderTask  runnext;    int has_runnext;      /* direct-handoff slot */
    BenderQueue overflow;                          /* local unbounded spill */
    uint32_t    schedtick;
} BenderRunq;
```

Live G's are never stolen by pointer (§8), so the local ring is
**single-threaded** and needs none of Go's `runqsteal` CAS machinery. Only the
G-spec deque (§6) and the inbox are concurrent.

`schedule()`, which replaces the body of `bender_loop1`:

1. If `schedtick % 61 == 0`: expire timers, drain up to 64 inbox items, and
   `poll(0)`. This is Go's global-queue fairness tick, and it fixes §5.1.
2. If `runnext` is set, run it and **inherit the remaining quantum**: do not
   refill at vm.c:3472 when resuming from `runnext`. This is Go's `inheritTime`,
   and it stops a ping-pong pair from monopolizing the P. When the shared slice
   expires, the current G goes to the ring tail.
3. Pop from the local ring, then the overflow queue.
4. Materialize one G-spec from the own pending deque (bottom).
5. Drain the inbox (cross-lane messages, spawns, control).
6. `poll(0)`.
7. Steal G-specs (§6), then spin, then park (§9).

**Wakeups.** A same-lane `proc/send` to a receiver parked in `recv` puts the
receiver in `runnext`, demoting the old `runnext` to the ring tail. The wave
chain becomes LIFO direct handoff with a hot cache. A cross-lane delivery to a
parked receiver appends to the ring, so it can't jump the local queue. The
current wake path, `bender_schedule` → `bender_schedule_general` (ev.c:735-749),
also does an `active_tasks` table put on first schedule. Move that to
materialization so it is not paid on every wake.

**`recv` fast path.** If the mailbox is non-empty, return the message without
`bender_await`. Today `cfun_proc_recv` (proc.c:2269) and `ev/take` always
schedule then longjmp (ev.c:935). Fairness is preserved because the quantum
still counts down, and a receiver that loops on a full mailbox hits the budget.

---

## 6. Stealing, phase 1: unstarted procs (G-specs)

### 6.1 What is broken in today's `:steal` (`bender_proc_spawn_routed`, proc.c:~834-866)

1. **Wrong push mode.** The overflow push uses mode **2**,
   `bender_channel_push(bender_lane_overflow, spawn_msg, 2)` (proc.c:842).
   Mode 2 returns 1 only when the queue is **past its limit**
   (`bender_channel_push_with_lock`, ev.c:~1738-1744) and 0 on a normal enqueue
   (ev.c:~1826). The `pr != 0` branch therefore almost never runs, and the code
   falls through to the ctl path **after the message was already enqueued**.
   * The task can spawn twice.
   * `overflow-pushed` stays 0.
   * The code itself notes the branch is broken (proc.c ~628-633 in the batching
     header).
2. **Blocking-mode pop.** `cfun_proc_lane_pull` pops with `is_choice = 0`
   (proc.c:1470). On empty, that registers the dispatcher's root fiber as a
   pending reader (`bender_channel_pop_with_lock`, ev.c:~1880-1898) and returns
   0. A **stale pending reader** is left on the overflow queue, and later pushes
   are handed to it (`bender_thread_chan_cb` resend path, ev.c:1487+).
3. **Stale handle lane.** The returned handle names the spawn-time lane
   (proc.c ~834-839 comment). The thief registers the serial only locally, so
   sends via the handle hit the old lane and are silently dropped.
4. **Wrong trigger.** "High water" is coded as `channel_count(ctl) >= 1`.

### 6.2 Design

* **Per-P pending-spawn deque (Chase-Lev).** The owner pushes and pops at the
  bottom; thieves CAS the top and take half (Go's `runqsteal`, half rule).
* **Entry:**
  ```c
  typedef struct { uint64_t pid; int32_t cap; uint32_t def_gid;
                   uint8_t *bytes; int32_t len; uint8_t affine; } BenderGSpec;
  ```
  The bytes are malloc'd, as `bender_chan_pack`'s transit buffers already are
  (ev.c:1049-1069), so no heap is touched cross-thread.
* **Lazy materialization:** the owner unmarshals a G-spec only when its local
  runnable count drops below 2 × batch. That also bounds the memory spike when
  1M spawns land on one lane.
* **Affinity:** a spawn placed by `bender_proc_find_pid_lane` (proc.c:532, the
  captured-handle rule) is marked `affine`. Thieves skip affine specs unless the
  victim's backlog exceeds a threshold (default 4096). Without this, stealing
  would scatter the wave chain across lanes and pay cross-lane hops (the 2958 →
  6748 ms regression recorded at proc.c:~548-553).
* **Code cache:** 929d50fe's REF ids are per lane-ctl, only acknowledged ids are
  sent, and a REF miss is fatal (proc-lanes.md:156-189). A stolen spec carries
  REFs the thief never acknowledged, so both of these are needed:
  * **A process-global def store:** `def_gid → {refcount, serialized def
    bytes}`, malloc'd and immutable. The producer keeps the bytes it already
    builds for DEFINE.
  * **A per-lane consumer table keyed by `def_gid`.** A miss **installs from the
    store** (one unmarshal + `bender_verify`) instead of aborting. The
    "REF only after ack" rule stays as the fast path for the owning lane's ctl.
    This changes an invariant of 929d50fe, so coordinate with the code-cache
    owner before starting.
* **`:steal` repair before any of this (P0):** use mode **3** (try; 0 =
  accepted), pop with `is_choice = 2` (try), drop the double path, and make the
  handle resolvable through the directory (§7). Until then, ship P0 with
  `:steal` refusing to enable.

---

## 7. Location-independent pids

> **Implemented (P1).** The directory, handle identity by pid, O(1)
> deregistration in the completion hook, the pool-restart sweep and the
> deprecated tuple numbering are in place (proc.c "pid directory",
> `bender_proc_retire`; tests in `test/suite-pid-directory.ben`). Deviations
> from the sketch below: shards are mutex-guarded (allocation and free)
> rather than an owner free stack plus an MPSC return stack; a routed spawn
> allocates from the target lane's shard; the slot keeps the previous
> generation's exit kind while free (late monitors); the slot is one 64-bit
> atomic word {gen, lane, exit kind}; shard 65 holds procs of VMs that are
> neither a lane nor the main VM (ev/thread), which are never routed; one
> lane pool per process. Review fixes and their tests: `test/suite-pid-*.ben`.
> No rollback flag. Not done: named-registry eager removal at death.

Today handle identity is `(lane, serial)`:

* `bender_procat_compare` / `bender_procat_hash` (proc.c:1826-1841) use both.
* The handle also carries `ctl` as a **raw pointer with an unmatched incref**
  (`bender_procat_marshal`, proc.c:1767). That leak is the release NO-GO in
  lanes-release-decision.md:3-15.
* Serial namespaces collide: routed spawns take serials from the **main VM's**
  counter, while lane-local spawns and `proc/self-pid` take them from the
  **lane's** counter (`bender_proc_next_serial`, proc.c:1861, is per-VM). Both
  land in one `lane_local` table.

**Decision: an immutable 64-bit pid plus a sharded directory.** This is the
BEAM process-table shape, not home-lane forwarding.

```
pid = origin_lane:8 | slot:24 | generation:32        (immutable, never reused as a whole)

shard[origin] : BenderPidSlot slots[2^24]   (reserved VA, committed on demand)
BenderPidSlot { _Atomic uint32_t gen; _Atomic int16_t lane; uint16_t flags; }  // 8 B
per-lane local map: slot -> BenderProcess*   (dereferenced only when slot.lane == self)
```

* **Allocation:** only the origin lane allocates slots, from its own free stack.
  Deaths on any lane push the freed index back through an MPSC stack.
* **Send:** if `slot.gen != pid.gen`, the proc is dead and the send is dropped
  silently (Erlang parity, the existing `proc_alive` rule). Otherwise use
  `lane = slot.lane`: self means local map plus mailbox push; anyone else means
  that lane's inbox.
* **Migration/steal:** the thief or destination stores the new `lane` with
  release semantics. Messages already in the old lane's inbox are **forwarded
  once**: the old lane re-reads the slot. Per-sender FIFO holds because forwarding
  preserves inbox order and the sender's later messages read the new lane.
* **Compare/hash use `pid` only.** `proc/lane` becomes a **location hint** that
  may change. Handles stop carrying `ctl`, since the lane index selects the
  inbox, which **removes the refcount leak structurally.**
* **Directory vs forwarding.** Forwarding needs tombstones on the home lane with
  no knowable lifetime (any handle copy may still exist), plus multi-hop chains
  after repeated moves. The directory costs 8 B per proc and one acquire load per
  send.
* **Code cache:** nothing is keyed by lane in the pid. Defs travel by `def_gid`
  (§6).

---

## 8. Stealing, phase 2: live and parked procs

Evaluated against the collector as it is:

* Per-VM `BenderSlabState` (gc.c:1246-1300) with a page directory, per-class
  freelists and the xfb remembered set.
* Per-fiber `heap_lists[3]` (bender.h; spliced at free, gc.c:793-812).
* Page `owner`/`mixed`/`isolated` (gc.c:1213-1241).
* The **hybrid shy cursor**, which deliberately packs small procs onto
  **shared, owner-0 pages** (proc-spawn-scaling.md:522-569).
* Per-VM symbol interning (`bender_vm.cache`, symcache.c:41-49).
* Strict procs (P3.3) and the per-proc major (`bender_collect_process`,
  gc.c:3278; roots via `bender_mark_proc_shared`, gc.c:3142).

| option | blocked by | verdict |
|---|---|---|
| **(a) per-proc arenas** (per-proc-gc-independence.md §3) | A 4 KiB page minimum per proc contradicts **≤ 2 KB** and undoes the hybrid cursor's 2.09× memory win. Moved objects still hold **keyword/symbol pointers interned in the source VM**, and keyword `=` is pointer identity. Inbound refs from source-lane objects (registries, stashes, xfb) would dangle into a foreign heap | Not for migration. Possibly for large strict procs later |
| **(b) page-ownership transfer over a shared page allocator** | Small procs live on **mixed/shared pages** with other procs' objects, so there is no page set to hand over. The same interning and inbound-ref problems as (a). Every lane's page directory and freelists would need locks | **Rejected** |
| **(c) strict/isolated procs only, at a recv safe point, via ownership-list transfer** | Strict pages are pure, which helps. But isolated spawn **proto-chains the env to the spawner's live env** (`inherit_full = isolated` in `cfun_proc_spawn_impl`). It still needs a keyword/symbol re-intern pass, a funcdef remap (code cache) and zero inbound heap refs (needs §7 pids everywhere). The result is a relocation plus fix-up walk over the proc's lists, which is a copy in all but name, with new soundness obligations in the subsystem with the UAF history | **Defer.** Possible optimization after (d) |
| **(d) marshal-copy of the fiber** | `marshal_one_fiber` exists (marsh.c:379) and refuses C frames (marsh.c:397). A proc parked in `recv` on the shared stack has none. Unmarshal re-interns symbols and resolves defs (code cache), so per-VM identity is fixed by construction. **Only one rule is new:** the reachable graph must be self-contained | **Achievable with per-lane GC kept** |

**(d) in detail: cooperative migration.**

* **Portable procs:** set a `portable` bit at spawn only for routed spawns (the
  closure was marshalled, so it had no mutable captures, by the rule in
  `bender_proc_spawn_routed`, proc.c:~775-781). Clear it on:
  * `proc/register`;
  * storing a non-threaded channel or a lane-shared table into a proc-local
    container (barrier hook);
  * running a def whose constants include a mutable object (a flag cached per
    def at install, since the code cache shares constants lane-wide,
    proc-lanes.md:199-203).
* **Protocol:**
  1. **Trigger:** the sysmon detects sustained imbalance (§9). Nobody steals
     live G's.
  2. **Request:** the busy lane picks up to K portable procs parked in `recv`.
  3. **Freeze:** it marks their slots `MOVING`.
  4. **Marshal:** it marshals `{fiber, mailbox contents, monitors, trap_exit}`
     into one buffer.
  5. **Hand over:** it pushes the buffer to the target lane's inbox.
  6. **Retire the source:** it frees the source objects (they become garbage)
     and leaves `slot.lane` unchanged.
  7. **Destination:** it unmarshals, assigns local map entries and stores the
     new `slot.lane`.
  8. **Late messages:** messages that arrived at the old lane during the move
     are forwarded once.
* **Cost:** about the 1.089 µs/closure marshal measured for spawn
  (proc.c:~575-584) scaled to a parked proc's ~1-2 KB graph, i.e. a few µs per
  proc. That suits **ms-scale rebalancing**, not Go-style fine-grained stealing.
* **Prerequisites:** §7 pids (no inbound heap pointers), the dedicated mailbox
  (P2), a monitor model keyed by pid (reapers currently live on the home lane,
  boot.ben ~3852), and lazy sup (P3).

---

## 9. M/P decoupling, idle and wakeups

* **TLS dependence:**
  * `BENDER_THREAD_LOCAL BenderVM bender_vm` is a TLS **struct**
    (state.c:34, state.h:415) with ~1,140 `bender_vm.` sites in src/core.
  * Other TLS statics: proc.c 27, vm.c 19, gc.c 6 (mark `depth`, `env_queue`,
    `bender_gc_epoch`), marsh.c 3 (code-cache hand-off), fiber.c 1 (the
    growstack signal path).
  * `#define bender_vm (*bender_vm_tls)` is mechanical, but it adds a load to
    every access, and every static must move into the VM.
* **The deeper blocker:** a G blocked in a C call is running *on the lane's
  single shared native stack*. A second M running that P needs a different
  native stack, and the blocked call returns into an interpreter that touches the
  heap. It would have to re-acquire the P, which is a global-lock design.
* **What already exists:** `bender_ev_threaded_call` (ev.c:3489) moves blocking
  work to the thread pool and resumes the fiber through the poller. That is the
  handoff, with the *work* moving instead of the P.
* **Verdict:** **defer M/P decoupling.** Document `ev/threaded-call` (or a thin
  `proc/blocking` wrapper) as the rule for long FFI calls.
* **Spinning, then park (feasible now):**
  * An idle P spins with backoff for up to `BENDER_SPIN_US` (default 50 µs),
    checking its inbox, its deque and one random victim's deque.
  * At most `busy/2` Ps spin (Go's rule).
  * It then sets `sleeping = 1` (seq-cst), re-checks, and blocks in kevent or
    epoll.
* **Wake handle:** replaces the self-pipe (setup ev.c:2713-2737, drain
  `bender_ev_handle_selfpipe` ev.c:2739; one 48-byte `write()` per post,
  `bender_ev_post_event` ev.c:3355). Use EVFILT_USER on kqueue (TODO at
  ev.c:3162) and eventfd on Linux. A sender signals **only if** it reads
  `sleeping == 1` after publishing (Go's `wakep`), so a busy lane gets zero
  syscalls. Signals and the thread-pool completions keep the pipe; it becomes the
  rare path. This also removes the 341-event pipe-capacity aborts
  (`bender_proc_spawn_routed` flow-control comment, proc.c:~795-811).
* **sysmon:** one thread per process sampling each P every 10 ms: runq length,
  pending specs, a running-too-long check (§10) and the imbalance trigger (§8).

---

## 10. Preemption

* **Keep:** `BENDER_QUANTUM_BUDGET 200` polls at calls and back-edges
  (`vm_poll_condition`, vm.c:446-447; state.h:437-441; on by default vm.c:3801-3810;
  requeue plus break to poll in `bender_loop1`, ev.c:~2573-2594).
* **Add charging:** `bender_quantum_charge(n)` lowers `quantum_remaining`; the
  next poll yields.
  * Marshal and unmarshal: 1 unit per 256 B.
  * Table and array rehash or resize: 1 per 64 slots.
  * The code-cache producer probe and consumer install: 1 per def byte/256.
  * GC work done on behalf of the running G: 1 per 1,000 marks, the way BEAM
    counts GC in reductions.
  * C functions cannot yield mid-call, so the charge lands at the next poll.
    That is good enough to stop a marshal-heavy G from starving a lane.
* **Time-based preemption (needed for code that never polls):** native/AOT loops
  that skip `bender_native_poll`, and long C calls.
  * Use a **cooperative** flag, not signals. The sysmon sets
    `vm->preempt_requested` if a G has run more than 10 ms. That flag is checked
    in `vm_poll_condition` beside `auto_suspend`, which already does a relaxed
    load there.
  * It must be a **separate flag**, because a nonzero `auto_suspend` means
    *quiesce/unwind*, not *requeue* (state.h:106-116).
* **Async signal preemption is not sound here:** at an arbitrary instruction the
  VM registers are not committed to the fiber, GC is not precise for C frames,
  and the shared native stack is in use. Long C calls stay unpreemptible by
  design and go to the thread pool.

---

## 11. Phased plan

Every phase:

* **Bench set:**
  * `bench/cross-runtime/wave.ben` + `wave-fenced.ben` at 100K/500K/1M, 3 reps,
    rotated;
  * `bench/agents-lanes.ben` (parallel fan-out) + `bench/lanes-comms.ben`
    (same/cross ping-pong);
  * a new `bench/cross-runtime/ring.ben` (N procs in a ring, M tokens, written in
    P0);
  * `bench/proc-footprint.ben parked` at 100K/300K (marginal B/proc) plus pool
    counters.
* **Method rules:** proc-spawn-scaling.md:684-710 (curves, not points; attribute
  by collection kind and by collecting fiber; `BENDER_NO_PROFILE=1`; swap
  checked).
* **Suites:** under `BENDER_LANES` unset/0/2 (`make test-lanes-matrix`).

| phase | scope | failing → passing tests | bench gate | risk | rollback |
|---|---|---|---|---|---|
| **P0 observe + repair** | Per-lane stats in `proc/lanes-stats`: occupancy, runq length, inbox depth, wakes, polls. Cache the `getenv("BENDER_TRACE_PID")` calls on the send/lookup path (proc.c:984-1099, 2160-2167). Fairness tick in `bender_loop1` (poll every 61 tasks). Fix `:steal` (mode 3, try-pop, no double path) or refuse to enable it | (1) **new** timer-under-ping-pong: two procs ping-pong while `(ev/sleep 0.01)` must finish within 100 ms; *expected to fail before*. (2) `suite-lane-steal`: body count == spawn count, `overflow-pushed > 0`, stolen proc answers a send | wave unchanged ±5%; lanes-comms same-lane ping-pong ≤ before | low | `BENDER_SCHED_FAIRTICK=0`; `:steal` stays opt-in |
| **P1 pid directory + deregistration** | §7 pid and sharded directory. Handles drop `ctl`. Compare/hash on pid. One serial namespace. O(1) deregistration in the completion hook. Named-registry eager removal | (1) the lanes-release ctl-refcount probe: 1,000 handle copies → 0 extra claims after 2 GCs. (2) a lane-local and a routed spawn colliding on a serial are both reachable. (3) spawn 200K short-lived procs on a lane, then 2 majors: registry count == live, RSS flat. (4) `(= h h')` and `hash` stable across lanes | wave ≤ +5%; footprint ≤ before | medium: identity change touches every handle path | None (decided after review): no `BENDER_PID_DIRECTORY` flag; the identity change is structural and accepted |
| **P2 mailbox + C inbox + runq** | Roadmap items: dedicated mailbox (embedded, no mutex same-lane, MPSC cross-lane, no gcroot on park) and a C-level dispatcher (inbox drained by `schedule()`, no Bender `serials`). §5 runq with `runnext` and quantum inheritance. `recv` fast path. EVFILT_USER/eventfd wake with the `sleeping` flag | (1) FIFO-order wake of 250K parked procs: per-wake time flat (fails before, from linear `bender_gcunroot` gc.c:3562). (2) yields/recv == 0 when the mailbox is non-empty. (3) zero pipe writes for cross-lane sends to a busy lane (counter). (4) per-sender FIFO across lanes | wave ≤ 0.6 µs/hop post-construction (from ~1.5); lanes-comms cross-lane ≤ 2× same-lane; ring and agents-lanes throughput ≥ before | medium-high: GC rooting of parked fibers moves from `vm.roots` to proc → slot | `BENDER_MBOX=channel` keeps the threaded-channel mailbox; `BENDER_WAKE=pipe`; `BENDER_SCHED_RUNNEXT=0` |
| **P3a/P3b lazy GC attachment** (§16) | P3a: completion minor only for attached procs. P3b: defer per-proc filing, move GC fields to a lazily allocated `BenderFiberGC`, count unattached allocation toward global young bytes | §16.7 | completion-minor CPU ↓; fiber slab class ↓ | medium | `BENDER_GC_LAZY_ATTACH=0` |
| **P3 2 KB + pools** | Lazy sup (late monitor from `exit_reason`). No env table or cross-pid `setdyn` (dispatcher now C). Fiber ≤ 368 B (cold ext). Embedded mailbox sizing. §4 pools, batch refill, trim, eager stack release on DEAD. Stack shrink at GC | (1) `proc-footprint parked` ≤ 2,048 B marginal at 300K (fails before: 2,847). (2) suite-proc test 11 (late monitor) still passes with lazy sup. (3) reuse: stale `BenderTask` with old `sched_id` never runs; a stale handle to a recycled slot reads dead; a registry name never resolves to a recycled proc. (4) pool hit rate > 90% in spawn-exit-scaling | spawn µs/spawn ≤ before; wave ≤ before; footprint ≤ 2,048 B | medium: reset completeness is the hazard | `BENDER_PROC_POOL=0`; `BENDER_SUP_EAGER=1` |
| **P4 steal G-specs** | §6 Chase-Lev pending deque, lazy materialization, affinity flag, global def store (coordinate with the code-cache owner), spin-then-park, sysmon (stats only) | (1) **new** imbalance test: all spawns routed to lane 1 with 1 ms CPU bodies → every lane's occupancy > 0 and wall time ≤ 1.5× ideal (fails before). (2) a thief resolves a REF from the global store without the fatal miss. (3) a stolen proc is reachable via its original handle | agents-lanes skewed variant ≥ 3× before on 11 lanes; wave unchanged (affine specs not stolen); idle CPU < 2% with 11 parked lanes | medium | `BENDER_STEAL=0`; `BENDER_SPIN_US=0` |
| **P5 preemption** | §10 charging plus the `preempt_requested` flag set by sysmon | (1) a marshal-heavy G next to a ping-pong pair: ping-pong p99 latency < 2 ms (fails before). (2) a native loop without polls is preempted within 20 ms | wave and ring overhead ≤ 2% | low | `BENDER_PREEMPT_CHARGE=0`, `BENDER_SYSMON=0` |
| **P6 migration (research)** | §8(d) for portable procs parked in recv; sysmon trigger | (1) migrate 10K parked procs mid-traffic: exactly-once, per-sender FIFO, monitors fire. (2) a non-portable proc is never moved | imbalance test recovers ≥ 80% of P4's gain for procs spawned *before* the imbalance | high | `BENDER_MIGRATE=0` (default off) |
| **Deferred** | M/P decoupling, blocking-call P handoff, (c) strict ownership transfer | — | — | — | — |

---

## 12. Ordering against the roadmap

1. **Code-cache fixes (in flight, agent 3c0139ad) land first.** P2 rewrites the
   lane dispatcher in boot.ben that `defproc` and the cache also touch. P4's
   global def store changes the cache's REF-miss invariant.
2. **P1 (pids) is what fixes the handle ctl leak.** Do it before any default-on
   attempt, since that leak is the documented NO-GO.
3. **P2 bundles "dedicated mailbox" and "C-level dispatcher".** Neither is
   useful without the other once the scheduler drains the inbox.
4. P3 needs P1 (deregistration) and P2 (no Bender `serials`, embedded mailbox).
   Inside P3, **lazy GC attachment (§16) goes first** as P3a/P3b, because it
   shrinks the fiber struct that the pools then recycle. P3b must follow P2's
   removal of `vm.roots` parking, because it moves small procs' garbage onto
   global minors.
5. P4 needs P1 (handles survive a steal) and P2 (inbox and wake handle).
6. P0 and P5 are independent. P0 should land first; its stats gate every later
   phase.

---

## 13. Invariants (new or now load-bearing)

1. Only a P's own thread dereferences objects in its heap. Cross-lane traffic is
   malloc'd bytes, pids or threaded abstracts.
2. A pid is immutable. `slot.gen` changes only at death. `slot.lane` changes
   only through steal/migrate with release ordering. Senders acquire-load it.
3. `sched_id` is monotonic for the life of a pooled G struct. `gc_owner` is
   fresh on every reuse.
4. A pooled G has empty `heap_lists`, empty `chan_pends`, no census entry and
   `data == NULL` or a pool-class buffer.
5. A value stack is shrunk only when its fiber is parked with no C frames
   (`suspend_mode == 0`, shared stack).
6. `runnext` inherits the quantum; the ring refills it.
7. A spec marked `affine` is stolen only above the backlog threshold.
8. Inbox order is preserved by forwarding (per-sender FIFO).
9. No registry, stash or monitor holds a `BenderProcess*` for another proc;
   they hold pids. This is what makes (d) migration and pooling safe.

---

## 14. Do not repeat (from proc-spawn-scaling.md and lane history)

* **O(live) amortized scans of `serials` or any registry** (5× regression,
  :87-98). Deregister at the death event in O(1).
* **Aging pages inside the scoped fiber minor**, and re-enabling the table
  old-clean skip without a promotion story (58× worse, :101-127).
* **A fixed clamp on the scoped-minor trigger**, or scaling it by the live
  `block_count` instead of the `gc_minor_blocks` snapshot (:129-178;
  vm.c:310-355).
* **Reaching for the proc mark depth cap for a breadth problem** (:242-245).
  The dispatcher's `serials` fan-out is breadth.
* **Trusting a single point or a total.** Attribute by collection kind and
  collecting fiber, with `BENDER_NO_PROFILE=1` (:684-710).
* **Undoing the hybrid shy cursor** (`35befbb2`) by giving every small proc a
  private page, e.g. via arenas (:522-569).
* **"Drain less often" variants of the self-pipe flow control.** They move the
  cost into the push without reducing event production (proc.c batching header,
  ~575-590).
* **Loop-level batch-flush predicates.** They collapse the batch to ~1
  (7,224 ms at 200K, proc.c ~612-620).
* **Deferring the closure marshal past spawn time.** It breaks capture snapshots
  (proc.c ~592-598).
* **Rooting parked fibers in `vm.roots`** with `bender_gcunroot`'s linear
  top-down search (gc.c:3562). It only works for LIFO wake orders.

---

## 15. Decisions the user must make

1. **Stealing semantics.** With per-lane GC kept, live procs can move only by
   cooperative marshal-copy: coarse, ms-scale rebalancing of *portable* procs.
   Fine-grained Go-style stealing applies only to unstarted spawns. The
   alternative is a shared heap, which contradicts the requirement.
2. **Pid identity change (P1).** `proc/lane` becomes a hint that can change.
   Handle compare/hash use the pid. Legacy `[:pid lane serial ctl]` tuples are
   deprecated.
3. **Lazy supervisor channel (P3).** The `:down` event of an unmonitored proc
   is synthesized from `exit_reason`. Sup events stop carrying the fiber object,
   so `fiber/last-value` of the dead fiber is no longer reachable through them.
4. **Affinity vs stealing default.** Should captured-handle (chain) spawns be
   stealable at all? The proposed default is "only above a 4096 backlog".
5. **Blocking FFI rule.** With M/P decoupling deferred, long C calls must use
   the ev thread-pool offload or they stall their lane.
6. **2 KB vs below 1 KB.** ~1.1 KB is reachable without structural surgery.
   Going under ~400 B needs the fiber folded into the proc.

### Resolved decisions

The user made these choices after reviewing the design:

1. **Stealing:** unstarted spawns are stolen cheaply. Live procs move only by
   cooperative marshal-copy (P6), and only portable procs parked in `recv`.
   P6 is research and stays off by default.
2. **Pid identity:** use directory pids (origin lane | slot | generation).
   `proc/lane` becomes a hint, and legacy `[:pid ...]` tuples are deprecated.
   This also removes the handle ctl refcount leak.
3. **Lazy `:down`:** the event is synthesized from `exit_reason` and no longer
   carries the dead proc's fiber.
4. **Affine spawns:** these are captured-handle chains. They are stealable
   only when the victim lane's backlog exceeds 4096.
5. **Blocking calls:** M/P decoupling stays deferred. Long blocking C/FFI
   calls must use the ev thread-pool offload. Document this rule, and charge
   or warn on long C calls in P5.
6. **Footprint:** target ~1.1 KB per live parked proc first, then measure
   before considering folding the fiber into the proc.

---

## 16. Evaluation: lazy per-proc GC attachment (user proposal for P3)

**Proposal.** A new proc allocates with no per-proc GC bookkeeping. Crossing a
threshold "attaches" it: ownership tracking plus scoped minors and majors. When
an unattached proc dies, its memory is either bulk-freed or handed to the lane
GC.

**Short verdict.**

* **Feasible, and about half of it already exists.** The hybrid shy cursor
  (`35befbb2`) already defers the *pages*: a fiber gets private pages only after
  allocating 4 KiB.
* The rest, deferring the *bookkeeping* (per-proc lists, nursery and counter
  fields, the completion minor), is a sound and moderate change. That is
  **Option C** below.
* **Bulk region free without tracing is not sound for ordinary procs.** Too many
  stores into foreign objects bypass the write barrier. Unattached procs must
  hand their garbage to the lane GC instead.
* **The win is mostly CPU at proc death**, plus a modest **~130-320 B** of
  memory per proc. It is not a large memory win.

### 16.1 What "attached" costs today

**Per allocation.** Every birth goes through `bender_slab_alloc`
(gc.c:1626-1802) and `bender_gcalloc` (gc.c:2632-2741). The per-proc part is:

* choose `req` (`gc_alloc_ctx` or `bender_vm.fiber`);
* read `req->gc_owner`;
* add to `gc_nursery_bytes` and `gc_total_bytes`;
* make the cursor choice (`constructing`, `page_shy`, own `nursery_cur[class]`);
* file the object on `eff->heap_lists[kind]` rather than a global list, which is
  the same one pointer prepend.

Those are a handful of predictable instructions. **Deferring them saves
almost no per-allocation CPU.**

**Per proc, memory.** The GC fields in `BenderFiber` (bender.h:1081-1145):

| field | bytes |
|---|---:|
| `gc_owner` (+ pad) | 8 |
| `nursery_cur[8]` | 64 |
| `gc_nursery_bytes`, `gc_minor_blocks`, `gc_total_bytes` | 24 |
| `heap_strict` (+ pad) | 8 |
| `heap_lists[3]` | 24 |
| `census_idx` | 8 |
| **total** | **136** |

On top of that:

* a census array slot: 8 B, amortized ~12 B (`bender_census_add`, gc.c:2313);
* no private pages for a proc under 4 KiB (the hybrid cursor);
* xfb entries only on cross-owner table or array stores (`bender_gc_barrier`,
  gc.c:2431-2630).

Object headers (16 B × ~18 objects/proc) are inherent and not attachment state.
So of the **2,847 B** live footprint, **≈ 150 B (~5%) is GC attachment state.**
The rest is the fiber's other fields (~264 B), slab class rounding of the fiber
(400 B → 512 class), the 256 B value stack, the proc abstract (144 → 192), the
sup channel (240 → 256), the mailbox (~240 B malloc + rings), tuples, closures,
env tables and page slack (§3.2).

Moving the 136 B into a lazily allocated `BenderFiberGC` takes the fiber from
400 B (512 class) to ~264 B (384 class): **−128 B per proc**. Combined with the
§3.3 cold-field split it reaches ~168 B (192 class): **−320 B per proc in
total**, with ~128-192 B of that due to lazy GC attachment.

**Per proc, CPU.** Every proc completion runs `bender_collect_fiber_minor`
(ev.c:2565; gc.c:3069-3222). For a small proc:

* **`bender_proc_minor_has_candidates`** (gc.c:3045) walks the proc's lists.
  Objects on shy pages read owner 0 and objects on shared construction pages
  read the *first* constructing claimer's owner (gc.c:1734-1765), so the walk
  usually finds nothing. It then runs **`bender_proc_minor_clear_stamps`**,
  which is a second walk plus `bender_sweep_drain_pending`.
* **When candidates exist,** for example the first claimer of a construction
  page, it runs a full scoped minor:
  * marking: `bender_mark_fiber`, `top_dyns`, `profile_table`, the named
    registry, `bender_ev_mark_shallow`, and the xfb bucket;
  * an owner-filtered sweep of the proc's lists.

That is **one collection per death**. The recorded sizes:

* 29-135 marks each on the routed wave (proc-spawn-scaling.md:224-230);
* 4,148 of 4,151 samples in `bender_collect_fiber_minor` for the lane-off
  placement (phase4-comparison.md:255-259).

Only a P0 probe can say how large this share of the 1.5 µs/hop wave is.

**Strict procs** are different by construction: they keep private pages
(exempt from the hybrid cursor, gc.c:1690-1696, 1720-1725) and pay the
export-rule barrier. **They must stay attached from birth.**

**Conclusion for §16.1:** the win is mostly CPU, from skipping the per-death
scoped collection and its list walks. The secondary memory win comes from
shrinking the fiber into a smaller slab class.

### 16.2 The escape problem

Bulk free at death without tracing is sound only if *no* object of the proc is
reachable from outside it. Escape vectors, with what records each one today:

| vector | shared or copied? | recorded? |
|---|---|---|
| sup event `[:ok fiber task-id]` (`make_supervisor_event`, ev.c:859-869) | shares: fiber → `last_value` graph | no barrier (C tuple build at completion) |
| monitor reaper `(fiber/last-value fib)` (boot.ben `:proc-monitor`) | shares | no |
| `fiber/current` stored anywhere | shares (fibers are always global, but they reach the stack and `last_value`) | only if stored into a table or array |
| closure or value stored into a lane-shared table or array (mutable capture → local placement; captured `var` boxes) | shares | **barrier**, but only if the container page has an owner: `own_o == 0` returns early (gc.c:2520-2521) |
| named registry `proc/register` | shares (proc handle) | **no barrier** (marked as a C root instead; gc.c:3137-3144) |
| plain `ev/chan` between same-VM fibers | **shares by reference** (no pack: `bender_chan_needs_pack` is only for threaded or isolated, ev.c:~1045) | no (C queue) |
| `ev/ichan`, `ev/thread-chan`, proc mailboxes (threaded) | **copy** (marshal) | n/a |
| resume values (`bender_schedule(other, v)` from a plain-channel handoff) | shares | no (ev queue is a C root) |
| dynamic bindings via `:proc-inherit-env` / isolated `proto` chain (`cfun_proc_spawn_impl`) | shares the spawner env | barrier on puts into it |
| exit/error value → `exit_reason`, stack traces | shares | no |

The barrier is called only from table, array, value and profile stores (call
sites in array.c ×4, table.c ×9, value.c ×3, ev.c ×3). The VM's upvalue stores,
C queues and C registries are deliberately unbarriered: they form the
"roots-free design's explicit pin set", marked as C roots (gc.c:3123-3169).

**So no existing mechanism proves "nothing escaped" for an ordinary proc.**

* **Strict procs come closest.** The export rule panics on strict→shared table
  and array stores (gc.c:2511-2514) and on strict values pushed into
  non-copying channels (`bender_channel_push_with_lock`, ev.c:~1659-1700). Even
  so, `last_value` and the exit reason still escape through the completion
  path.
* **A per-region escape bit would need a hook at every unbarriered C sink**
  (ev queue, channel rings, registries, sup events, `exit_reason`, upvalues).
  That is an audit of the whole C surface, in the subsystem whose bug history is
  precisely missed edges. See known-issues-fiber-child-minor.md (fixed
  `b4a28cb1`): a cross-owner edge was recorded under the wrong bucket, and a
  completion minor swept live parent data.

**The fallback is the design.** An unattached proc's objects are filed on the
lane's **global** lists from the start, on owner-0 (shy or host) pages. Death
does nothing GC-specific; the next global minor reclaims whatever is
unreachable. This matches what happens today to any object a dead fiber still
had on its lists: they are spliced to `sweep_pending` and drained into the
globals at fiber free (gc.c:793-812). "Merging an escaped region at death" then
costs nothing, because there is no region to merge. The price is that death
garbage waits for a global minor instead of being freed at completion.

**Hazard to verify in P3a (not proven).** `bender_gc_barrier` records nothing
when the container's page reads owner 0 (gc.c:2520-2521). The scoped sweep is
safe only while the storing fiber can still reach that container from its own
roots. One transient path breaks that:

1. An attached proc takes a shared-page table `T` off a plain `ev/chan`.
2. It stores a young own object into `T`.
3. It drops `T`.
4. It runs a scoped minor, which would sweep the object while `T`'s other
   holder still references it.

Lazy attachment *reduces* this exposure, because fewer procs run scoped minors.
The test list below adds this case regardless.

> **Confirmed and fixed (P0).** `test/suite-gc-owner0-barrier.ben` (§16.7
> test 4) reproduced it on the unfixed collector. Both T variants failed: T
> born on a shy page (owner 0), and T pinned shared with `debug/pin-page`,
> which is the code-cache pinning transition. The attached consumer's scoped
> minor freed all 1,000 stored values while the holder still referenced T,
> and the holder then read corrupted entries.
>
> The test had to run in a child process with `BENDER_NO_PROFILE=1`. In
> process, two scoped-minor roots reached the holder and hid the bug:
>
> * the PGO profile table, whose function keys reach stack envs;
> * a parked reader of a channel the consumer can reach.
>
> The fix is in `bender_gc_barrier`. A store of a **young** value on an owned
> page into a container on an owner-0 page now records the container in the
> **value owner's** xfb bucket, with immediate repeats skipped. The owner's
> scoped minor and per-proc major then mark the container. The main xfb array
> is untouched, since global collections mark from real roots, and buckets
> still reset at every major.
>
> Cost: one bucket entry per distinct consecutive shared container that a
> fiber stores its own young values into, between majors.

### 16.3 Region shape

| option | fit with slab + hybrid cursor | verdict |
|---|---|---|
| **A** per-proc bump chunk carved from shared pages | Slab pages are single-size-class: `class_index` per page, slot recycling by page class, `bender_slab_page_for` + magic, the minor skip on page age and dirty bits, barrier page ownership (gc.c:1213-1300, 2391-2412). A variable-size bump chunk needs a **new page kind** that every one of those paths must understand. It also needs either a no-trace free (unsound, §16.2) or per-object liveness inside chunks, which is a second allocator. Sub-page chunks do avoid the 4 KiB minimum that sank per-proc arenas | **Reject** |
| **B** today's slab plus a "first object" marker, death sweeps the proc's contiguous run | There is no contiguous run. A proc's objects spread over up to 8 class pages, interleaved with other procs' objects on shy and construction pages. The proc's own list (`heap_lists`) is already the exact set B would try to reconstruct | **Reject** (adds nothing over lists) |
| **C** keep lists, but create them only at attach; unattached procs file globally | **Matches the existing design.** The hybrid cursor's own soundness argument carries over unchanged: a scoped sweep only frees blocks on the sweeping fiber's own lists *and* owner-pure pages. Objects born before attach sit on global lists on owner-0 pages, so no scoped sweep can ever free them early; sparing is always safe. Cached funcdefs are already pinned shared (`bender_gc_pin_funcdef_shared`, gc.c:1607-1624) | **Adopt** |

**Option C, concretely:**

* **New struct.** `BenderFiberGC { gc_owner; nursery_cur[8]; gc_nursery_bytes;
  gc_minor_blocks; heap_lists[3] }` is allocated (pooled) at attach.
  `BenderFiber` keeps `gc_total_bytes`, `heap_strict`, `census_idx` and a
  `BenderFiberGC *gcx` pointer.
* **Attach trigger.** `gc_total_bytes >= BENDER_SLAB_PAGE_SIZE`, which is the
  hybrid promotion point, so attach and private pages happen on one event. Also
  attach at birth for `heap_strict`. Spawning children or stack growth are not
  GC-relevant triggers.
* **Unattached allocation:**
  * pages: the shy cursor, as today;
  * filing: global lists, i.e. `eff = NULL` for filing in `bender_gcalloc`;
  * accounting: **count it in `bender_vm.gc_young_bytes`**. Today proc fibers
    are excluded (gc.c:1789-1800), so without this change global minors would
    never be triggered by proc churn and death garbage would wait for a major.
* **Construction.** `gc_alloc_ctx` births of an unattached child also file
  globally. That changes what A3 of `test/c/test-gc-proc-minor-no-candidates.c`
  pins, and the test must be updated deliberately rather than worked around.
* **Completion.** Skip `bender_collect_fiber_minor` when `gcx == NULL`
  (ev.c:2565).
* **Attached procs** behave exactly as today.

### 16.4 Interaction with other phases

* **Pools (P3):**
  * Unattached G structs need no GC-field reset beyond `gcx == NULL`.
  * An attached proc's `BenderFiberGC` returns to its own pool at fiber free,
    after the `heap_lists` splice.
  * Invariant 3 (§13), a fresh `gc_owner` on reuse, moves into `gcx`
    allocation.
* **Lazy `:down` (P3):** removes the largest unbarriered escape (sup event →
  fiber → `last_value`). It does not make region free sound, because
  `exit_reason` and plain channels remain.
* **Migration (P6):**
  * An unattached proc has no owner id, xfb bucket or private pages to
    re-establish on the destination. Marshal-copy is unchanged; the destination
    simply starts unattached.
  * Not simpler in the deep sense: copy is still needed for keyword interning
    and funcdefs (§8).
* **Code cache:**
  * Defs are installed on the lane in the dispatcher's context and pinned
    shared at install. Under C they are never filed on an unattached proc's
    lists, because unattached filing is global anyway.
  * Rule to keep under any shape: **def installation never allocates under a
    proc's `gc_alloc_ctx`.** Option A would have had to enforce this
    explicitly.
* **Global minors (P2 dependency):**
  * Moving small procs' death garbage onto global minors is cheap only after P2
    stops rooting every parked fiber in `vm.roots` (ev.c:1897, 1758). Today a
    global minor walks all parked fibers (gc.c:2686-2730).
  * The trigger is proportional to the live set (vm.c:365-366), so the cost is
    amortized. Still, **measure P3b only after P2.**

### 16.5 Precedent

* **Erlang:**
  * A per-process heap is freed wholesale at death **because every message and
    spawn argument is copied.** Shared data is off-heap: refcounted binaries,
    the literal area.
  * Heap fragments (m-bufs) hold messages that couldn't be placed directly and
    are merged at the next GC.
  * Carries over: bulk free requires total copy semantics. Bender has it only
    for strict procs and threaded or isolated channels, not for plain `ev/chan`
    or mutable captures. "Merge later at GC" is exactly Option C's
    global-lists fallback.
* **Go escape analysis:**
  * Compile-time proof sends allocations to the stack, freed wholesale at
    return; everything else goes to the GC heap.
  * Carries over as a future compiler or AOT item: allocation sites proven not
    to escape the proc could bump-allocate into a proc region freed at death,
    with everything else on the lane GC. Not a runtime mechanism.
* **MLKit and Cyclone regions:**
  * Sound because region lifetimes are statically inferred (MLKit) or checked
    by types (Cyclone).
  * MLKit later combined regions with a tracing GC because pure regions leak.
  * Carries over: a dynamic language gets regions only with a GC fallback for
    escapes. That is again Option C, plus a possible later
    escape-analysis-fed region for proven-local sites.

### 16.6 Verdict

* **Feasible: Option C (deferred bookkeeping + global filing until 4 KiB), in
  two steps:**
  * **P3a:** skip the completion minor for procs below the threshold; a
    one-condition change at ev.c:2565, measurable alone;
  * **P3b:** global filing for unattached procs, global young accounting, and
    the `BenderFiberGC` split.
* **Not feasible:** a no-trace region free for ordinary procs (§16.2), and the
  A/B region shapes (§16.3).
* **Expected gains (estimates, P0 probe required):**
  * **Memory:** −128 B per proc from the fiber slab class (512 → 384); −320 B
    with the §3.3 cold split. About 5-11% of 2,847 B, or a quarter of the
    ~1.1 KB target budget.
  * **CPU:** removes one scoped collection (or two list walks) per death of a
    small proc. Expect **~0.1-0.5 µs per death**, i.e. up to a third of the
    wave's 1.5 µs/hop, where every hop is also a death.
  * Spawn CPU is essentially unchanged (filing and owner init are trivial).
* **Costs:**
  * more global-minor work: amortized, proportional trigger;
  * delayed reclamation of small procs' garbage until the next global minor;
  * possible RSS growth if global young accounting is wrong.
* **Risks:**
  * **medium**, because this is the subsystem with the UAF history;
  * the change only ever *removes* scoped freeing (sparing is safe), so the
    early-free risk concentrates at the **attach transition** and in any code
    that assumes `heap_lists` exists;
  * the main non-UAF risk is **accounting:** a missed `gc_young_bytes` increment
    shows up as memory growth, not a crash.
* **Placement:** first in P3 (P3a, then P3b), after P0's GC probe stats and
  after P2 (no `vm.roots` parking).

### 16.7 Tests, benchmarks, kill switch

**Tests (failing before → passing after):**

1. **Completion-minor count.** 200K procs that allocate < 4 KiB and exit:
   `work_gc_fiber_minor` (or a new `proc/lanes-stats :completion-minors`) is 0
   after, ≈200K before.
2. **Attach transition.** A proc allocates 3.9 KiB and stores a fresh table
   into a captured array. It then allocates past 4 KiB (attaches), runs 3
   scoped minors, and exits. The stored table is intact after 2 global
   collections. *Guard: must pass before and after.*
3. **Escape vectors (one per row of §16.2).** The proc allocates a value, lets
   it escape (sup event or late monitor, `fiber/current` stored in a shared
   table, `proc/register`, a plain `ev/chan` to another local fiber, a resume
   value, `:proc-inherit-env` `setdyn`, an error value). After death plus 3
   global minors and a major, the value reads intact. *Guard.*
4. **The owner-0 container hazard (§16.2).** Attached proc, shared-page `T`
   taken from a plain `ev/chan`, store, drop, scoped minor, read `T` from its
   other holder. **If it fails before P3, it is a separate bug to fix first.**
5. **Fiber size.** `sizeof(BenderFiber)` ≤ 368 (384 class) with
   `BenderFiberGC` split out. `proc-footprint parked` marginal drops ≥ 120 B.
6. **No unbounded growth.** `bench/spawn-exit-scaling.ben`, 1M short procs:
   peak RSS ≤ before + 10% (proves the global young accounting).
7. **Existing gates under `BENDER_GC_VERIFY=1` and an ASAN build:**
   `suite-process-heaps` (:108 and :139), `suite-gc-minor`, `suite-gc-stress`,
   `suite-gc-slab-pages`, `suite-fiber-capture`, `suite-proc`,
   `test/c/test-gc-proc-minor-no-candidates.c` (A3 updated deliberately for
   global construction filing), `suite-gc-proc-minor-no-candidates.sh`.

**Benchmarks:**

* wave and wave-fenced at 100K/500K/1M;
* `bench/spawn-exit-scaling.ben` and `bench/spawn-only-chain.ben` (spawn curve
  must stay ≤ `N^1.11`);
* `bench/agents-lanes.ben`;
* `bench/proc-footprint.ben parked`;
* GC attribution by collection kind and collecting fiber
  (`tools/gc-spawn-probe.patch`), not totals (§14).

**Kill switch:**

* `BENDER_GC_LAZY_ATTACH=0` attaches at birth, i.e. today's behavior.
* `BENDER_GC_LAZY_ATTACH=minor-only` enables only P3a.
* The threshold is tunable with `BENDER_GC_ATTACH_BYTES`, which defaults to the
  slab page size.
