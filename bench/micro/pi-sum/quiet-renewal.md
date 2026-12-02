# Pi sum: eliminate quiet host round trips, keep the quantum

AI-authored **closed-fixture AOT prototype**. The earlier bounded driver
reused a scheduler C frame but still returned to the host after every
quantum. This experiment removes that return when the designated root
fiber would immediately be selected again. It is not an installed
scheduler policy or a JIT.

| Actual count, one process = one warm-up + seven timed pi calls | Bounce | Quiet renewal |
|---|---:|---:|
| Logical 200-credit quantum yields | 201,025 | 201,025 |
| Renewals on the running fiber's stack | 0 | **197,708** |
| Physical returns to scheduler at an interrupt | 201,025 | **3,317** |
| Actual host→fiber / fiber→host context switches | 201,026 / 201,025 | **3,318 / 3,317** |
| Actual `run_vm` entries | 201,026 | **201,026** |
| Actual entries into the native trampoline | 201,033 | **201,033** |

The final `os/exit` runs on the fiber, hence one more switch in than out.
Per kernel, physical interrupt returns dropped from **25,128 to 415**.
This is not a larger timeslice: each logical yield still parks at the
original unretired latch and retries it on the first fresh credit.

## How the experiment works

1. A private entry in the trusted pi image identifies the driven root. The
   bounded scheduler grants authority only while it is actually dispatching
   that root. The known scalar executor tags only its **terminal strip
   poll**, after all frame writes and only if the final credit was spent.
   Function name, `INTERRUPT` alone and an empty queue are not authority.
2. The native executor and VM return normally to the **fiber trampoline**.
   After `bender_restore` and publication of signal, payload and status,
   the prototype tests the single-use tag against the current def/PC. It
   declines on pending quiesce, an attached inbox, listeners, timers,
   another runnable task, a fairness check due, nested/child/shared stacks,
   async callback, pending fiber interrupt, stack overflow and other
   unsupported state. Fairness rollover always takes the ordinary path,
   whether or not the clock will ultimately require an event poll.
3. In an admitted turn, reuse the actual suspend flag/refcount pair, queue
   push/pop and schedule ID. Update wake, depth, run count and fairness
   state, restore the 200-credit budget and resume as `ALIVE`. Instead of
   switching to the idle host stack and back, go through a **fresh try and
   `run_vm` entry on the same stack**. Native epoch, revalidation, entry
   dispatch and retry of the original latch still happen.

This contract is for the known single-owner programs in the fixtures.
An embedding host, signal callback, foreign producer or debugger can
introduce observations a queue snapshot cannot exclude. The probe is not
a general-purpose admission rule. No production API was changed.

## Timing and validation

| Matched arm | Warm kernel, ms | Whole eight-call process, ms |
|---|---:|---:|
| Previous integrated AOT driver | 7.887 | 70.8 |
| Quiet renewal prototype | **5.936** | **56.1** |
| Julia | 4.349 | 436.5 |

Six balanced three-arm blocks: candidate/previous paired geometric time
ratio **0.789** (exploratory 95% log-*t* interval 0.689–0.904), and
candidate/Julia **1.437** (1.238–1.669). A cleaner causal check used the
**same** experimental executable in 12 alternating pairs: **7.896 ms off,
5.880 ms on**; ratio **0.744** (0.739–0.750), faster in 12/12 pairs.
All 294 timed answers across these panels were `1.6448340718480652`.
The counting/trace builds were not timed.

* Logical-park streams for on and off were byte-identical and matched the
  earlier 40,205,176-byte reference: scheduler ID, original PC, frame
  bounds, remaining credits and the typed contents of all ten slots.
  All six executor counters and all 23 native per-PC retirement counts
  matched (319,823,029 recorded retirements, no overflow).
* With a fairness check due every turn, or using only the public driver,
  there were zero renewals. In cooperative mode the enabled witness
  recorded neither quantum returns nor renewals. Public single-step,
  queued-GC and interrupt/ack/resume checks passed. A runnable peer and
  its timer made progress during **8/8** pi calls with renewal enabled.
* An injected quiesce plus self-pipe event after three successful renewals
  forced a real return. Its acknowledgement executed on the host, saw the
  parked fiber, and the root subsequently finished with the exact result.
  This is a deterministic boundary test, not a proof against all races.

**What remains:** the ~25k **VM/native re-entries**, now distinguished from
host returns. Any attempt to remove them must first prove it can preserve
resume-epoch validation, live debug/attachment checks, the original latch
retry, scheduling observability and interrupt priority. Keep the current
trampoline version as its differential reference.

[Raw blocks, build hashes, counters, peer and replay checks](results-2026-12-02/quiet-renew.json).
Reproduce from the repo root with the retained trusted matched pi and peer
images and the `2447439f1`-series executor-enabled amalgamation:

```sh
python3 -I bench/micro/pi-sum/quantum-renewal.py "$PI" "$NEW_OUT"
python3 -I bench/micro/pi-sum/renewal-check.py "$NEW_OUT" --peer "$PEER"
python3 -I bench/micro/pi-sum/renewal-interrupt.py "$NEW_OUT"
```

### Julia comparison detail

On this host Julia's native listing retained both arithmetic loops, but
moved the `Ref{Float64}` store to **after** the outer loop, whereas Bender's
array writes can be observed between passes. A separate Julia-only control
forced a volatile scalar store on each outer pass. Assembly verified the
store moved inside the outer backedge, with the same ordered arithmetic
and exact answer. In 16 alternating warmed pairs the original took
4.517 ms and the forced-store version 4.510 ms (paired ratio 0.998,
interval 0.984–1.011). Store motion is a real work difference, but did
not explain the millisecond gap in this control. [`store-control.jl`](../julia-codegen/store-control.jl)
and [listings and samples](results-2026-12-02/julia-store-control.zip).
