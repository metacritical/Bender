# Guarded recursive self-call proof

AI-authored, untimed experiment under user direction, based on `e4a091676`.
This is a scratch AOT-compiled frame executor for the actual compiled
`fib` definition, not a compiler feature or a production change. It uses
neither C recursion nor frame elision. Quicksort remains VM-only.

## VM census and poll budget

`census.ben` runs the unmodified benchmark definitions. One `fib(20)`
returns `6765`: the VM profiler counted 21,891 frame entries (one root,
21,890 recursive pushes), with 10,946 base cases. The generation-3 bytecode
loads the live function with `lds 1` at PC 0 and has two fused self-calls:

| PC | Word | Successful self-calls | Retries at quantum 200 | Poll attempts |
|---:|---|---:|---:|---:|
| 5 | `call1 4 1 3` | 10,945 | 58 | 11,003 |
| 7 | `call1 5 1 3` | 10,945 | 51 | 10,996 |
| | **Total** | **21,890** | **109** | **21,999** |

The successful counts are from `debug/profile-start`/`stop`. The retry trace
is from a separate same-input VM fiber and the native proof fiber: no outer
benchmark driver or profile observer in that trace. The only polls inside
this function are these calls. A budget of 200 lets 199 polls pass; the
200th parks the *unexecuted* call for retry. The deepest observed parked
chain was 18 frames. At budget 1, retrying without a fresh budget cannot
make progress; the `fib(10)` case forces two such parks and a real
`auto_suspend` park before letting budget 2 complete. Its 178 parks
split 90/88 across PCs 5/7; one of the PC 5 parks is VM capacity fallback.

The older [timed panel](../../aot/README.md) reports 0.0253 ms for Julia
and 0.519 ms for the VM. Dividing by 21,890 gives approximately 1.16 ns
and 23.7 ns per recursive edge respectively **if all** elapsed time were
assigned to the edges, before accounting for arithmetic or returns. This
is a budget illustration, not an isolated edge cost, a predicted speedup,
or a new timing result.

## What a call has to preserve

- Plain `JOP_CALL` ([`vm.c`](../../../../src/core/vm.c)) checks the pending
  native-stack overflow flag first, polls once, then compares the already
  prepared `stacktop` against `maxstack`. An interrupt commits the call PC
  with `RESUME_NO_SKIP` and `RESUME_NO_USEVAL`: pending arguments stay on
  the stack and only the call retries, not its earlier `PUSH` instructions.
  A Bender function call can then trace, commit the caller PC, install a
  normal `bender_fiber_funcframe`, check GC and dispatch at callee PC 0.
  `maxstack` checks pending argument extent, not the subsequent callee's
  slot extent. The red-zone fault path is distinct from this slot limit.
- Fused `CALL_1` ([`vm_superops.h`](../../../../src/core/vm_superops.h))
  reads its argument and does the same native-stack check and poll **before**
  pushing. If it parks there is no new pending argument. Its Bender
  function fallback pushes exactly one value, then jumps into `JOP_CALL`
  just after the poll. This also handles a preexisting argument list or
  a push that crosses `maxstack`; the interpreter retains the ordinary
  error and trace ordering. A native path cannot pretend this is a plain
  call and leave the fused argument on the stack on failure.
- The executor checks the exact words and shape via the stock registry
  verifier, uses the actual frame function for `lds`, and keeps every
  write in the normal fiber slots. Arithmetic uses unboxed `int32_t` only
  for guarded small exact nonnegative values, and wraps results as the
  VM does. Invalid types, fractions, negative values or out-of-range
  operands exit at the unexecuted operation instead of assuming the
  source hint is a type check. Return sites use the stock flat
  trampoline, which writes the caller's result slot and keeps the
  saved call PC visible through the return GC gate.
- A native self-edge requires the live callee to be the *same function
  instance*, an empty pending argument list, and room for the one
  prospective push without resize or `maxstack` overflow. The executor
  stages only that slot in reserved space immediately before calling
  `bender_native_call_enter`. Refusal happens before its poll; an
  interrupt consumes the real poll but neither changes frames nor calls
  a callback. Both cases restore `stacktop` before exposing the fiber
  or returning at the original `CALL_1`. On success the stock helper
  commits the caller PC, installs the real callee frame and runs the GC
  gate. It can relocate the value stack, so no cached slot pointer is
  used afterwards. The stock trampoline retains its 64-transition cap.

## Differential receipt

At quantum 200 the scratch executor installed 10,944/10,945 frames at
PC 5/7 (one VM fallback for full staging capacity), and the stock native
return path popped all 21,890 recursive frames. Each resume compared the
signal, result bits, remaining budget, call-count identity and, on every
park, the full real frame chain: saved PCs, flags, all slots and any
pending arguments. Selected parks also ran GC and compared `debug/stack`
output including source coordinates and live `n`/`fib` locals.

The adversarial cases cover repeated retry with a non-nil resume value,
cooperative interrupt, limit overflow *after* a park, existing pending
args leading to an arity error, stack capacity fallback, a changed live
callee, breakpoint/revalidation, disabled continuation, profile fallback
and out-of-domain numeric inputs (`-0.0`, `-4`, `1.75`, `4.5`, `21`).
The full `fib(0..20)` vector matched the existing independent vector
receipt bit-for-bit.

Duplicate-heavy quicksort recorded 1,769 frames (1,768 recursive calls
at PC 34, plain `call` after `push3` at PC 33). The fib descriptor refused
the quicksort definition. The VM-only sort of all 5,000 duplicate-heavy
values matched the existing whole-output receipt; it is a scope and
correctness control, not evidence for native array mutation or quicksort
lowering.

| Whole-output artifact | SHA-256 |
|---|---|
| `fib` | `fc775ac5a345e0d90fdcbf5ef18e2791e92fd5458ecf39d1a26046213d9fe5d4` |
| `duplicates.sorted` | `43937bd233f2509ea461bf7c419c00553c07e79f8fe866af03e40a335fa30ac9` |

## Production boundary and reproduction

The stock emitter does not implement `lds`, and the stock registry
rejects this descriptor even with exact matching bytecode. The runner
tests that rejection against the stock library. It then copies the
amalgamation into the scratch directory and admits `lds` only for the
single linked descriptor at PC 0, with zero environments. It does not
alter the normal build, bypass verification, or publish a descriptor.
The harness compiles the extracted real Bender definitions normally;
the C executor is compiled ahead of time and attaches against their
actual bytecode. No integrated `--aot --native` emitter claim is made.

The reuse proof is deliberately limited to callback-free speculative
argument staging on the self-edge of this descriptor. A general lowering
needs reviewed `lds` emission and admission, and either an explicit
fused-call contract that polls before materializing the argument or
equivalent proof of rollback, observability, and capacity checks for
each admitted shape. Real frame transitions, polls and GC gates remain
on the hot path. There is no evidence this closes the timing gap.

```sh
make NATIVE_EXECUTORS=1 HAS_SHARED=0
python3 -I bench/micro/aot-parity/self-call/run.py "$PWD/build/self-call-check"
```

Use a new output directory. The runner builds two untimed harnesses,
runs the census and differential assertions, and checks the hashes in
[`vector-check.json`](../vector-check.json). The parent suite is not run.

## Independent timing harness

The AI-authored timing harness is separate from the proof runner and
benchmarks only `fib(20)`. Prepare it before running a quiet-host panel:

```sh
make NATIVE_EXECUTORS=1 HAS_SHARED=0
python3 -IB bench/micro/aot-parity/self-call/timing.py prepare "$PWD/build/fib-timing"
# Later, while no other panel is running:
python3 -IB bench/micro/aot-parity/self-call/timing.py measure "$PWD/build/fib-timing"
```

`prepare` builds one scratch runtime archive and one counter-free
executor object. The same `time-fib` executable, driver, Bender source
and archive run both Bender arms; only native mode registers the
descriptor. The scratch build disables dispatcher/work telemetry,
omits the executor's probes, and removes unconditional diagnostic
increments on the exercised VM/native paths. It keeps the real poll,
chain budget, GC gates and debugger/profile fallback guards. Both arms
use the normal 200-poll quantum and resume actual interrupts. There is
no peer scheduler load in this isolated comparison.

An untimed binary links that **same executor object and runtime archive**
but taps the descriptor entry to verify 21,889 native frame pushes,
one VM call fallback, and all 109 parks. The tap is not linked into the
timing binary. Julia's timed definition is the exact line extracted
from the vendored `perf.jl`, not a substitute. A separate untimed Julia
witness adds an entry count to that definition and requires 21,891
entries, including the root. All arms run the recurrence on CLI input
`20` and validate and print `6765`. `prepare` runs these witnesses and
one untimed result check per actual timing arm; it records their evidence
and artifact hashes in `prepared.json` without reading clocks.

`measure` uses separate process launches for the two metrics:

- **Startup:** wall time from spawn to exit for one checked result.
  It includes runtime loading, Bender source compilation/optional
  registration or Julia JIT, output, and teardown. Processes are fresh;
  OS caches are not flushed.
- **Warm:** in-process monotonic elapsed time per invocation after 12
  discarded invocations. In Bender it includes all quantum resumes but
  excludes root-fiber creation and result validation/output. Each root
  starts with capacity 64, like the proof; clocks exclude print and
  result checks in Julia as well.

Default: nine serial blocks per metric, rotating all three launch
positions, with 40 warm samples per process. Report the median startup
process time and the median of per-process warm medians (not the older
panel's minimum). Use `--blocks`, `--warmups` and `--samples` to adjust.
The local `timings.json` retains the individual samples, launch order,
host load, commands and provenance. The [published receipt](timings.json)
omits local paths.

| `fib(20)` | Bender VM | Scratch native | Julia |
|---|---:|---:|---:|
| Warm, µs | 485.0 | **859.0** | 24.5 |
| Fresh process, ms | 6.684 | 6.462 | 172.738 |

The verified native version lost every warm block (1.74–1.79× VM time).
It still visits real frames, checks polls and runs GC gates; making the
arithmetic native does not remove that work. The small difference in
fresh Bender process times does not offset the warm regression. **Do not
promote this lowering or use it as the default quicksort path.**
