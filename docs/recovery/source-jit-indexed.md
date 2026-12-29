# Opt-in source JIT indexed reduction pilot

AI-authored implementation and screen, following the user's request to try
type propagation on a profiled hot loop before broadening coverage. The two
VM warm-ups on `spectralnorm.ben` found `Au` and `Atu` at original backedge
15 → 6. The [AOT control](../../bench/results/spectral-warmup-pgo/README.md)
already admitted the equivalent native strips with or without hints.

## What it recognizes and why

`BENDER_JIT_LOOPS=1 BENDER_JIT_INDEXED=1` opts in on macOS ARM64
(`make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1`). This is a narrow proof:
a head-tested loop with `PUSH2/LDC/CALL`, an array `CALL_1`, an ordered
multiply and sum, and a unit increment. Generated images also admit
`PUSH2/LDU/CALL` when the helper is in a detached environment or a verified
ancestor frame on the same fiber. A changed binding is checked on each
batch. The *live* callee has
to match a closed nine-word numeric leaf with a positive denominator on
the admitted input range. Both argument orders run. There is no lookup by
name and no assumption that profiled values prove properties of live data.
Changing the helper body makes this prototype refuse rather than widening
into arbitrary calls. No code, frame or array address is kept in the plan
cache: code is keyed by a hash plus exact loop words and frame size, and
the helper is checked again on every entry.

The launcher lowers directly to ARM64 from those bytecode checks. It
guards integral counters and array bounds, default FPCR, finite numeric
prefix values and bounded accumulator input. It checks stack headroom,
tracing, pending GC, and AOT eligibility. It shares
`bender_native_strip_call_ok` and the AOT poll-room/consume helpers.
Nothing allocates, invokes user code, grows the stack, or writes to the
array inside the region. The array and helper remain rooted VM values.
The accumulator stays in an FP register, in the original operation order
(no FMA, reassociation or division rewrite). The hex output tests cover
the sum and scratch values, changes to the helper, signed zero, a tiny
operand, and a rejected array element. A `pusha nil` witness checks the
last original `CALL_1` saved PC even when the following error does not
commit its own location.

The maximum chunk is 128 iterations. Two calls and the internal latch
consume exactly their original quantum credits. The last latch is left
to the VM. An element that fails the scan leaves its whole iteration for
the VM; the successful prefix is materialized before the latch. An
already-pending interrupt or insufficient room refuses the chunk. Like
the AOT strip reservation, an asynchronous interrupt arriving during the
chunk is observed at its next VM boundary, not sampled on each machine
instruction. The VM still owns delivery and suspension. Full profiling,
breakpoints/stepping, force-deopt, and `--no-jit` prevent entry as before.
The source pilot uses the existing 256 qualifying-backedge policy.
Generated images can also use [JIT warmup feedback](../jit.md#reusing-jit-warmup-observations)
after the same live checks. To verify both paths from a clean build, run
`make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-indexed`.
The two training runs in the source screen select
the workload externally, and each timed process recompiles on its own
observations.

## First local CPU screen

`N=600`, `1.274224131` in every run. Two built-in profile observations
preceded three measured launches per arm. These are fresh-process
measurements including launch and, for the candidate, emission, not
in-process warm-loop times or a quiet-host parity claim.

| Arm | Median process ms | Median retired instructions |
|---|---:|---:|
| `--no-jit` | 782.119 | 10,306,614,357 |
| Source indexed JIT | 38.716 | 486,947,520 |

The two profiling launches took 1,082.906 and 1,080.361 ms and are not
included above. A separate reporting run compiled two regions
(0.016 ms emit/map combined), with 119,996 entries and 14,375,490 native
inner iterations out of 14,400,000. The previous source loop JIT
reported zero entries. This experiment does not establish CPU parity
across workloads or widen eligibility to tvecs, arbitrary helper calls,
or aliased stores.

## Matched multilingual CPU screen

A later AI-run screen at candidate `5801c6b68` used fresh processes on
the same Apple M2 Pro. The first two of five launches per arm were
discarded and the following three were timed; the two discarded launches
are not persisted PGO training for the source JIT. Every one of the 65
launches matched the expected output. These are whole-process medians,
not a quiet-host qualification or the same runs as the earlier panel.

| Arm | N=600 process ms | N=5500 process ms |
|---|---:|---:|
| Bender indexed JIT (opt-in) | 40.041 | 2,184.258 |
| Bender native AOT | 25.386 | 1,289.700 |
| Julia | 308.697 | 1,749.443 |
| SBCL | 40.202 | 1,454.003 |
| C | 17.211 | 1,087.499 |
| Rust | 17.197 | 1,086.218 |
| Bender interpreter, JIT off | 780.288 | not run |

Offline build timings were 910.474 ms for Bender AOT, 346.916 ms for C,
644.632 ms for Rust, and 30.345 ms for SBCL. Full-size indexed native
iterations were 1,209,779,488 of 1,210,000,000; emission and mapping
were 0.021 ms in the separate coverage run. These are not measurements of
the later guard correction or general JIT performance.

The exact AI-authored screen runner, raw receipts, hardware details and
checksums are retained at
`~/Bender-Recovery/2026-12-17/source-jit-indexed-5801c6b68/matched-cpu/`.
Unlike the tracked functional regression below, this historical cross-language
runner currently depends on that retained artifact and installed Julia,
SBCL, Rust and Clang.

## Reproduce

Requires macOS ARM64, Clang, Python 3 and a fresh evidence path:

```sh
make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-indexed \
  ARGS='--out build/indexed-screen' </dev/null
```

Omit `ARGS` for just the focused functional checks. This opt-in pilot has
an [independent review and follow-up gate](source-jit-indexed-review.md).
Do not advertise the screen as warm-up PGO being loaded by the source launcher.
