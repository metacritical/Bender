# Quiet continuation: closed desktop JIT experiment

AI-authored scratch prototype under user direction. It is **not** a desktop JIT
feature or an embedding API. It only admits the fixed 100,000-term
reciprocal-squares invocation `(1, 100001, 0.0)`. The runner builds a fresh
private host and a live-emitted Darwin/arm64 DSO. It patches only scratch
copies of the runtime and emitted C. This guide describes the untimed
differential; see [the matched warm-call timing procedure](TIMING.md) for
the separate witness-free binary. Neither is the independent
quantum-cost floor screen.

```sh
make desktop-jit
python3 -I bench/micro/desktop-jit/quiet-continuation/run.py
```

The controller writes the exact original and patched C, private host and DSO,
arm64 disassembly, per-arm traces, hashes, and a receipt under
`build/quiet-jit-*`. The untimed proof accepts the unchanged source trees of
archived `890c88608` and published `20cdf77a5` only. See the
[archived replay receipt](replay-receipt.json) and the
[published-base replay receipt](published-replay-receipt.json).
There are four reference/experimental paths: independent interpreter, quiet disabled
(same DSO), quiet renewal on the fiber trampoline (fresh try/VM/executor), and
quiet continuation inside the existing executor activation.

| 100k closed invocation | Logical parks | Fiber-to-host park returns | Physical VM / native executor entries |
|---|---:|---:|---:|
| Interpreter | 502 | 502 | 503 / 0 |
| Quiet disabled | 502 | 502 | 503 / 503 |
| Trampoline renewal | 502 | 8 | 503 / 503 |
| Native carry | 502 | 8 | 9 / 9 |

The native arms agree on all 502 original latch retries and the final value
bits `3ffa519be5fbb345`. The carried arm skips 494 full VM/executor entries.
The Apple Clang 21 arm64 disassembly retains accumulator `d8` and index `x23`
in callee-saved registers across the helper, retry, and fresh poll-view
acquisition; the published boxed slots are not reloaded on that branch.
Work remaining includes the actual queue turnover, frame stores, all 503
structural validations, fresh view/strip reservation, latch retries, and all
eight fairness rollovers. The witness itself adds counters and an in-memory
trace copy; it is not a timing binary. The shared logical trace for all three
native arms had SHA-256
`96029e583be6dbd3969f675ec941ca300aa2dc45c2a6195fb22d3da11a5cf4bf`.

## Narrow proof

- **Ownership is an invariant, not a queue-length inference.** A fresh host
  owns one VM, no lanes, external callbacks, debugger, foreign producers,
  profiling, plugins, or guest entry point apart from the two fixed functions.
  The second function is used only by the refusal witnesses. The emitter runs
  in a different process and the compiler exits before the host starts. The
  host warms the fixed function on the interpreter, checks the private DSO
  layout/ownership, validates the descriptor and registers it on that definition
  before creating its measured fiber. No AOT image or registry/attachment
  publication occurs; the runtime also gates on registry generation,
  code-mutation epoch, private dispatch, and v2 attachment state. The admitted
  code and real queue operations never call guest code, invoke a finalizer,
  allocate, or allow another thread to access the VM. An embedding host or an
  externally instrumented process does not satisfy this proof.
  On `20cdf77a5`, the v2 registry is dormant and has no VM try/switch recovery
  hooks or attachment fast count. The scratch guard checks for a live or
  parked activation, then uses the existing registry mutex with `trylock`;
  contention or any record, private spec, or attachment forces the real
  path. This imports no v2 or GC implementation from the archive. The
  archived branch retains its original fast-count guard.
- **Exact unit and guards.** The transformer pins the digest of the original
  live-emitted C and checks the exact insertion points. The 11 bytecode words
  contain no calls, GC points, environment accesses, or constant loads; there
  are no live constants or captured environments. The native descriptor is
  proven again at every proposed logical resume epoch, using the actual VM
  validator before consuming the wake. A failed proof returns with the
  original epoch and unretired latch. An accepted park records the old epoch;
  the new verified epoch becomes current only for the resumed turn. The
  production strip initially checks number types, FPCR, the integral index
  and bound and the finite-sum range. For this fixed invocation index and bound
  then remain positive exact integers at most 100001, all squares are below
  `2^53`, all divisors are nonzero, and the positive sum is bounded by 100000.
  Neither the queue operations nor validation can mutate those values, change
  FPCR, or move the frame. No poll view or reservation survives a logical
  turn. The retry uses the ordinary runtime poll; only after it passes does
  the strip reacquire its view and reserve against the live flag and credits.
- **Actual park and retry.** The original terminal strip publishes slots 3–8;
  the unchanged arguments are already in slots 0–2. The helper commits the
  actual frame PC to 9 before testing renewal or making the park visible to
  the scheduler. The witness copies all nine boxed slots from that frame, not
  from executor temporaries, and authenticates quantum exhaustion from the
  terminal poll's `1 → 0` credit transition.
  A quiet wake reuses the real suspend refcount, plain nil/OK queue push/pop
  and `sched_id`, wake/task and occupancy bookkeeping. The immediate retry
  uses the exact generic latch poll, consuming one newly granted credit
  only if no interrupt is pending;
  edges and op counts include the retry, and the existing retirement census
  retains its convention that generic `L9` does not increment it. Physical
  executor entries never count a carried continuation.
- **No native chain budget extension.** This unit never returns
  `BENDER_NATIVE_FRAME` or chains to a caller: on the only return, the
  entrance frame sends control to normal VM return. The native trampoline
  spends chain budget only on frame transitions, not on these latch polls.
  The single live try/`run_vm`/executor activation has bounded C depth and no
  v2 activation or unwind state to transfer. The normal interrupt and return
  paths still restore/park its real registers. Each retry has the same
  `RESUME_NO_USEVAL` / `RESUME_NO_SKIP` behavior, then clears the resume bits.
- **Fall back before skipping a turn.** The existing pi quiet-renewal guards
  are adapted for the active try (rather than the restored trampoline).
  Pending suspension, runnable peers, timers, listeners, inbox etc. or a
  fairness rollover take the ordinary path. A fairness rollover is never
  certified just because its wall-clock test would likely skip polling. The
  scratch runtime uses the ordinary event driver, not the optional bounded
  root-driver restart counter. The quiet path never waits or acknowledges
  quiesce on the fiber. In separate runs the tests post an interrupt before
  the final credit, after the due poll, or just before polling the retry.
  The respective credit transitions are `1 → 1`, `1 → 0`, and `200 → 200`.
  In each case the normal self-pipe callback sees the actual parked fiber on
  the scheduler stack and runs GC while its frame is parked. Both the GC
  visit cycle and real global-major count must advance before rechecking
  the frame. A runnable peer and a real queued timeout are tested separately
  and must run normally.
- **Raw code edit refusal.** The witness changes a non-latch bytecode word
  without advancing the mutation epoch. Full structural revalidation must
  fail once, before a virtual enqueue or refill. The real scheduler sees
  the unretired latch with zero credits, unchanged resume/mutation epochs,
  scheduler ID, queue indices, fairness tick, wakes and run count. The
  witness restores the word on the host before normal requeue; the resulting
  execution agrees with the matching off trace.

The witness compares the original PC/word, all slot bits, full fiber and GC
flags, suspend state, remaining budget, signal/payload, scheduler ID,
turn/queue bookkeeping, logical resume epoch, and poll provenance at each
boundary. Independent physical VM,
trampoline, executor, and switch censuses distinguish actual entries from
logical turns. Refusal cases are compared with matching off runs, and a
fairness period of one must disallow all renewals. The carried arm must
actually renew. This is not a general theorem for arbitrary JIT code, dynamic
registry updates, signals from other threads, or a host with debugger support.
In particular, the check of `auto_suspend` does not exclude an asynchronous
quiesce request arriving between the last guard and virtual selection.
That race is outside the closed-host proof and unsafe to assume away in a
general deployment. The injected events are same-thread boundary witnesses,
not a race proof or authority for a production policy.

The published build emitted byte-identical C and produced the same witness
DSO as the archive. All 17 raw trace streams, all logical trace hashes, and
all count records matched the historical replay. No timing was run on the
published base.

To repeat that public-base proof after later JIT tools have changed, use
`git worktree add --detach ../jit-quiet-replay ff97c1a55` and run the
commands at the top in that checkout. It contains both the benchmark and
the pinned pre-cache runtime/emitter. Do not remove the source-identity gate.
