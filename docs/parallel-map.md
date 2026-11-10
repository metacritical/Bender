# Explicit actor-backed `proc/map`

```bender
(proc/map f input &opt {:workers n :chunk n :sequential false})
```

This explicit library API and its accompanying tests/examples were AI-authored and agent-implemented at the user's direction, using existing repository actor primitives.

Map unary function `f` over an **array or tuple**, returning a new array in input order. This API is for work the caller knows is independent. It is a library composition of existing actors/channels, not automatic compiler parallelization or a purity inference.

## Start with explicit policy

```bender
(proc/lanes-start 4) # application owns the lane pool
(def squares (proc/map (fn [x] (* x x)) [1 2 3 4 5]
                       {:workers 4 :chunk 2}))
(assert (deep= squares @[1 4 9 16 25]))
(proc/lanes-stop) # application, NOT proc/map, manages global lanes
```

Options are a struct or table; misspelled/unknown keys are errors, even on empty input:

| Option | Default | Valid values |
|---|---|---|
| `:workers` | active lane count clamped to `[1,64]` | integer `[1,64]` |
| `:chunk` | `16` | integer `[1,4096]` |
| `:sequential` | `false` | boolean |

Function/type/options are validated first. Empty input returns `@[]` without actors. A singleton, `:workers 1`, no currently active lane pool, explicit `:sequential true`, or invocation from a worker lane uses ordinary sequential `map`. It never silently starts/stops/restarts global lanes, even if BENDER_LANES autostart is configured. Nested calls inside a worker lane are sequential so a lane does not wait for work on itself.

Sequential fallback has ordinary **by-reference** callback/input/result semantics. It is **not** an isolated-copy equivalent of parallel execution. Choose independent callbacks whose values do not depend on these differences. Functions must be Bender functions (not C function values); input scope deliberately excludes generators/dictionaries/bytes.

## Independence and copying are part of the contract

**Ordered results do not imply ordered effects.** Do not rely on worker assignment, execution order or stateful callback behavior.

In parallel mode:
- Each reusable worker receives one marshalled copy of `f` before jobs. Mutable captured state is copied per worker, persists across that worker's jobs, and does not update the caller's original. Changing worker count/chunk size can change results for stateful callbacks: those callbacks violate the independent-map use case.
- Each input chunk is copied when submitted. This is not an atomic snapshot of the entire input at call entry. Do not mutate the input or its reachable data concurrently with the call. Aliasing is preserved within one encoded chunk, not guaranteed across chunks/workers.
- Results are copied back per chunk. Values returned in sequential mode are ordinary direct values instead.
- Threaded abstracts, process handles and other existing shared identity values retain their transport semantics; this API does not provide a sandbox or a general deep-isolation guarantee.
- Normal transport-supported values are accepted. Unsupported values can raise on source encoding; arbitrary user-defined abstract decoder failures have existing transport exception-safety limitations and are not made safe by this API. Do not use this API to transport untrusted bytecode/custom decoders.

## Bounded work and results

At most `min(workers, ceil(length/chunk))` owned worker actors and two private coordination tasks are created per parallel call. There are **no per-job/per-chunk task fibers**. The coordinator submits at most one outstanding chunk per configured effective worker. Task and reply capacities equal that worker count, preventing a circular “producer waiting for queue space while workers wait for result space” protocol.

Extra transit values are O(workers × chunk), plus callback copies, O(workers) actor/task/channel state and the necessarily O(n) ordered result. These are **entry-count bounds, not byte bounds**; an input/result/captured graph can be arbitrarily large. Caller input remains O(n). There is no universal profitability threshold: tiny jobs often remain faster sequentially, larger independent jobs may benefit from chunking, and oversized chunks can worsen responsiveness or skew balance. The agent-generated actual-API benchmark measured a roughly 11–12 ms small-work floor on its host; even the medium workload was about twice as slow as sequential mapping. These are host/workload observations, not portable thresholds or a performance guarantee.

## Failures and invocation lifetime

Local validation/configuration/submission encoding errors re-raise in the caller. Callback errors or remote result encoding failures can terminate the worker and are reported as a **generic `proc/map: worker failed before completing a chunk`**, not the original remote exception. No replay/retry of jobs; no exactly-once effect guarantee on cancellation. A callback may have performed effects before another worker fails.

Normal completion waits for all owned worker actors to exit before publishing the result. Cleanup closes only owned channels and requests cancellation only of owned workers/tasks; unrelated actors and caller-owned lanes remain untouched.

The coordinator/watch tasks use explicit private fibers because nested protected waits under shared-stack actor/task ancestors are unsupported by the current runtime. The caller waits outside nested guard fibers. The watcher holds the **actual invoking fiber**, not just its root. If that invocation becomes terminal (`:dead`/`:error`), it requests asynchronous cleanup even when the root catches a deadline and continues running.

**Cancellation/error cleanup is best-effort, asynchronous and cooperative.** The poll interval is not a completion-time bound if a scheduler is blocked. It does not wait indefinitely for user callbacks. A native blocking or nonreturning callback may outlive the call. Manually abandoning a nonterminal coroutine, debugger suspension, raw pending yields and other still-resumable invocations do not signal cancellation and are not detected as abandoned. Use ordinary task error/deadline/termination semantics; do not manually abandon such a call.

Existing `ev/with-deadline` can bound the caller's wait under its normal scheduler constraints. It cannot forcibly interrupt arbitrary foreign-thread native code. Caller cancellation reason is preserved; cleanup failures are not substituted for it.

### Why cleanup uses a private control write

For owned remote handles only, cleanup reads current `proc/alive?`, `proc/lane-ctl` and full-generation `proc/serial`, and tries the existing `[:kill serial reason]` lane operation with `ev/try-give`. This is narrowly encapsulated internal protocol, not new public transport API. The legacy `proc/kill` remote primitive uses a mode-0 write without a blocking wrapper; using it in library cleanup could park/create an unmatched writer continuation under saturation. Cleanup must not block.

A full control queue can refuse this cancellation request. Closed task/config/reply queues still allow cooperative yielding/returning workers to terminate, but a callback blocked elsewhere can continue. The kill receiver resolves the generation-bearing serial against the target lane registry, so stale handles cannot kill a reused process. This library does not construct handles or use foreign VM objects. Selected cleanup operations use only internal channels and keyword/numeric kill tuples; no arbitrary payload decoding/callback is deliberately run as part of cleanup. Runtime finalizer/custom decoder hazards remain separate.

## Examples / limitations

- Good: independent numeric transformations, checksums, record processing with immutable data and deterministic combination.
- Not implied safe: shared mutable writes, order-dependent IO, callbacks depending on per-worker counters, calling lane-management functions inside callbacks, or changing global lane ownership concurrently with a call.
- The API is synchronous from the caller's perspective; worker scheduling is concurrent. Parallel mode uses an existing lane pool. It does not promise a chosen lane for a job or automatic optimal chunk/lane selection.

See `examples/parallel-map.ben` and the benchmark evidence for actual API measurements. Earlier worker-pool experiments are motivation, not this API's performance guarantee. This change does not depend on held spawn streaming code or enable any runtime optimization by default.
