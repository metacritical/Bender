# One-million-fiber trampoline wave

AI-authored benchmark screen under user direction. It runs the unmodified
[`wave-fiber.ben`](../../cross-runtime/wave-fiber.ben). The script creates *N*
VM-local `ev/go` fibers and *N* upstream capacity-one channels, plus the sink
channel. One token starts at zero; each fiber takes it, increments it and gives
it to the next channel. The script asserts the exact output
`fibers=1000000 result=1000000`. This is a serial dependency chain, not a
parallelism test, a `proc/spawn` mailbox wave or a tight loop in one fiber.

## Historical cross-runtime comparison

The [December 3 mode-matrix receipt](million-hop-matrix-6e798421.json)
records four timed launches per arm at `6e798421f`. The source fibers with
the JIT hard-disabled finished sooner than both references in that run:

| Runtime | In-program total ms | Process wall ms |
|---|---:|---:|
| Bender fibers, JIT off | 1,612.5 | 1,831.2 |
| Bender fibers, auto JIT | 1,721.5 | 1,988.4 |
| Bender fibers, native image + TinyCC selected | 1,435.5 | 1,690.2 |
| Go, one P | 2,325.0 | 2,381.5 |
| Erlang, one normal scheduler | 2,936.5 | 3,108.4 |
| Rust/Tokio, current-thread executor | 614.5 | 634.3 |

This is the specific earlier Bender-over-Go/Erlang result. The audit
found zero JIT and native AOT entries: these are not native-tier speedups.
The host had memory pressure, and the ports use different channel and
scheduler semantics. The [December 16 wave](../../results/languages-4863bde4a/tables.md#million-medians)
was a separate run, also including Bender actors. Its runner did not pin
Go and Erlang to the same single-scheduler settings. It is not a paired
before/after comparison.

## Same-host rerun after automatic JIT integration

At public runtime `93cf9ba4b`, the AI-authored rerun compared the current CLI
with the exact archived `433ab2481` CLI binary on the same Mac and toolchain.
All arms used the unmodified source, lanes off, profiling off and the
ordinary root driver. The two current arms ran the **same binary**, once
with JIT auto and once with `BENDER_JIT=off`. Every launch matched the full
one-million-hop result. Medians from six position-balanced blocks:

| Metric | Archived | Current, JIT auto | Current, JIT off |
|---|---:|---:|---:|
| Spawn | 1,264 ms | 1,142 ms | 1,157 ms |
| Wave | 936 ms | 1,035 ms | 669 ms |
| Script total | 2,187 ms | 2,209 ms | 1,826 ms |
| Whole process | 2.413 s | 2.662 s | 2.119 s |
| Peak RSS | 1.68 GiB | 1.67 GiB | 1.70 GiB |

**No demonstrated end-to-end improvement.** The paired script-total ratio
for current auto vs archived was **1.017** (exploratory 95% interval
**0.985–1.049**); current auto was faster in one of six pairs. The noisier
auto/off comparison also did not resolve direction at that level. Host
swap usage rose from 9,610 to 10,734 MiB during this run and free memory
reached the 25% admission threshold. The archived runtime has other source
differences, so this comparison does not isolate specific changes either.

An untimed witness recorded **zero JIT compilations and zero native JIT
entries**. It matched the archived witness exactly: 2,015,077 scheduler
resumes, 1,000,001 event waits, 1,000,001 completions, 15,075 quantum
requeues, and zero frame restarts. No native arithmetic leaf can take
credit for this result. This source-CLI rerun is a standalone diagnostic,
not the candidate-runtime wave gated on the eight-workload Julia parity
campaign.

[Raw rerun receipt](rerun-93cf9ba4.json). To compare another clean runtime
against the two original archived executables (not a rebuild):

```sh
make build/bender_boot
python3 -I bench/micro/trampoline-wave-screen/compare.py \
  --archive /path/to/original/.build --out build/trampoline-rerun
```

## One command: all modes and reference runtimes

```sh
make bench-trampoline-wave > wave.json
```

Requires arm64 macOS, Xcode command-line tools, Python, Git, Go, Erlang, and
Rust/Cargo. The [runner](modes.py) builds a clean runtime from `HEAD` in a
new worktree and compiles the **unchanged fiber source** into each image
before timing it. It builds the pinned static TinyCC by default, or uses
`WAVE_TINYCC=/absolute/path/libtcc.a`. The Tokio reference uses the checked-in
Cargo lockfile. Dependency builds may need network access.

**Standard output is one JSON object**; progress and the final table are on
standard error. The same JSON is saved as `receipt.json` under the run directory
printed in the `receipt` field. It contains status, artifact hashes, build
times, every sample, medians, resource readings, and native-work audits. A
correctness or resource failure stops the run and is included in the receipt.
For a compact, machine-readable summary, use `jq '.medians' wave.json`.
`total_ms` is time inside the workload, `wall_s` includes process startup and
shutdown, and `offline_build_ms` is reported separately from both.
Use `WAVE_OUT=build/my-wave` for an explicit new directory and
`WAVE_HOPS=4096 WAVE_BLOCKS=1` for a smoke run. `WAVE_RUNTIME` optionally reuses
an already built clean executor-enabled checkout rather than making a fresh
one. The benchmark leaves its worktree and build artifacts for inspection.

The eight Bender arms are source with/without JIT, plain bytecode AOT
with/without JIT, and native AOT with JIT off, direct ARM64, in-process
TinyCC, and Clang dylibs. `--no-jit` is the hard-off control; the auto arms
use no extra flag. Explicit `--jit=arm64` selects the same backend as auto,
not a ninth arm. Reference arms:

- Go: original unbuffered goroutine chain, `GOMAXPROCS=1`.
- Erlang: original process/mailbox chain, one normal scheduler.
- Rust/Tokio: one real task and a capacity-one channel per hop, on a
  current-thread executor. Initial task polls can fall in the wave phase.

All count the same million increments; spawn and handoff costs do not
implement identical channel semantics. Read the entire script total first.
All eleven run serially, with each runner taking every position once in
the default eleven-block cycle.

For Bender-only timings in a fresh runtime:

```sh
python3 -I bench/micro/trampoline-wave-screen/modes.py > bender-wave.json
```

Only the timed launches contribute timings. Separate audit launches report
actual JIT and AOT activity, using a `--native-telemetry` image for the AOT
work report. A native AOT build that emits no executors or
records no native entries is not a native execution result. The restricted
`bender-jit` test launcher cannot run this fiber script, and LLVM ORC is
outside the main branch. Offline PGO is not selected by this matrix.

The [fresh Bender-only run](fresh-bender-modes.json) completed 64 timed
million-hop launches at `6e798421f`. The untimed audits found no compiled JIT
units, no JIT entries, and no AOT native entries. A lower median in one of
those arms is not evidence of native execution.

## Where ARM64 code can run inside a fiber

The automatic JIT runs at ordinary Bender function calls and tail calls.
Starting or resuming a fiber enters the VM through a different path. The
unchanged wave's callback captures two channels, waits for a value, increments
it once and sends it onward. That callback is outside the JIT's bounded
arithmetic subset. The scheduler and channel operations already run in the
compiled C runtime.

The AI-authored [`jit-fibers.py`](jit-fibers.py) audit uses the same closed
function in two positions. Running it directly as the root of 4,096 fibers
compiled nothing. Calling it from inside those fibers compiled one ARM64
code unit after warm-up, then entered that unit 3,841 times. Each invocation
used the current fiber's frame. Scheduler switches did not compile a new copy,
and the JIT's `worker-entries` counter counts OS threads, not VM-local fibers.

The audit also compares the unchanged million-hop wave against a separate
positive control that inserts a 24-operation arithmetic call per hop. The
control keeps the one-token dependency, the channel topology and the final
value. Its extra arithmetic is deliberate; it measures a JIT-eligible payload,
not a faster implementation of the original increment.

On the [million-fiber run](fiber-jit-million.json), all 24 timed launches and
five audit launches returned exactly `1000000`. The unchanged wave recorded
zero JIT units and zero JIT entries; its native-AOT witness also recorded
zero native entries. The arithmetic control compiled one ARM64 unit and
entered it **999,745** times with zero guard misses. Its one compilation and
executable-memory seal took 9.46 µs in the separate audit.

| Workload | JIT off, script total | Auto, script total | Paired auto/off (95% exploratory interval) | Auto wins |
|---|---:|---:|---:|---:|
| Unchanged increment wave | 2.084 s | 2.105 s | 1.049 (0.855–1.287) | 3/6 |
| Wave with arithmetic payload | 2.219 s | 2.169 s | 0.887 (0.774–1.016) | 5/6 |

The control demonstrates native execution inside fibers. It had lower
in-script totals in five pairs, but the interval includes no change. The
recorded host swap rose from about 12.5 to 13.2 GiB. Neither comparison
establishes a full-wave speedup. The receipt separates fiber spawn, token
handoff and whole-process wall times.

```sh
python3 -IB bench/micro/trampoline-wave-screen/jit-fibers.py build/fiber-jit
```

## Results

All 16 timed runs and both untimed witness runs exited cleanly with the
exact million-hop result. The specialized driver was selected, but the
counter witness recorded **zero frame restarts**.

| Metric | Off median | On median | Paired on/off (exploratory 95% interval) |
|---|---:|---:|---:|
| Spawn | 1,039.5 ms | 1,033.5 ms | 0.973 (0.932–1.016) |
| Wave | 538.5 ms | 449.5 ms | 0.824 (0.621–1.094) |
| Script total | 1,574.5 ms | 1,478.5 ms | 0.919 (0.814–1.037) |
| Process wall | 1.830 s | 1.636 s | 0.906 (0.820–1.002) |

On had the lower script total in six of eight pairs: all four off-first
pairs and two of four on-first pairs. The intervals include no change.
Neither the lower on median nor any plausible difference between the
ordinary and specialized driver bodies measures a frame-reuse speedup.

| Untimed witness, one million fibers | Off | On |
|---|---:|---:|
| Root driver calls | 1 | 1 |
| Specialized C function entries | 0 | 15,076 |
| Scheduler resumes | 2,015,077 | 2,015,077 |
| Event-wait returns | 1,000,001 | 1,000,001 |
| Normal completions | 1,000,001 | 1,000,001 |
| Quantum requeues | 15,075 | 15,075 |
| Uncontested quantum requeues | 0 | 0 |
| C-frame restarts | 0 | 0 |

The panel took 32 seconds on a 16 GiB Mac14,10. Highest per-process RSS
was 1,871,872,000 bytes (1.74 GiB); the host's memory-pressure free
indicator stayed at or above 35% before launches and swap usage stayed
at 6,128.31 MiB. [Raw trials, counters, build hashes and host samples](results.json).

### Separate proc wave witness (unscored)

[`wave.ben`](../../cross-runtime/wave.ben), the exact source from
[`wave-aot-9ec05ede`](../../results/wave-aot-9ec05ede/README.md), uses
`proc/spawn` and capacity-eight mailboxes for one million incrementing actors
plus a sink proc, rather than `ev/go` and capacity-one channels. With lanes
disabled, the same diagnostic CLI returned `procs=1000000 result=1000000` and
exited cleanly in both modes. On entered the specialized driver body 30,152
times, but all 30,151 quantum requeues were contested in each mode, so
neither mode restarted a frame. The [proc receipt](proc-witness.json) contains
only diagnostic counts, correctness and resource evidence, not timings.
Reproduce with `python3 -I bench/micro/trampoline-wave-screen/run.py --proc-witness`.

## What the toggle does

The CLI enters `bender_loop_fiber`. A build with `BENDER_ROOT_TURN_REUSE`
uses the ordinary loop with `BENDER_ROOT_TURN_REUSE=0` in the environment or
the specialized root driver with `=1`. That driver can reuse a scheduler C
frame after an uncontested quantum requeue and its poll epilogue; it does
not eliminate a fiber switch or coalesce channel operations. In the wave,
the spawning fiber shares the queue with the newly started fibers, and a
channel wait or completion is not a quantum expiration. Selecting the
specialized driver and performing a frame restart are different events.

The [quiet-pi scratch prototype](../pi-sum/quiet-renewal.md) instead avoids
physical fiber-to-host-to-fiber switches while replaying the original quantum.
It requires a privately designated AOT root, an authenticated terminal native
poll and no competing ready work. This interpreted script has no private
entry or tagged native poll. Neither a channel wakeup nor a fiber completion
qualifies. No timing is attributed to that scratch optimization, and no
substitute workload is used.

## Reproduce

From the repository root on macOS, using an up-to-date `build/bender_boot`
for the source revision (or use `build.py --boot /path/to/bender_boot`):

```sh
make build/bender_boot
python3 -I bench/micro/trampoline-wave-screen/build.py
python3 -I bench/micro/trampoline-wave-screen/run.py --smoke
python3 -I bench/micro/trampoline-wave-screen/run.py --out bench/micro/trampoline-wave-screen/repeat.json
```

The private build uses the Make CLI's `-O2` flags with both build options
enabled. Artifacts are local to `.build/`; tracked runtime sources and the
regular CLI are not replaced. Timed arms use the very same executable with
`BENDER_NO_PROFILE=1` and `BENDER_LANES=0`. Each pair receives the same
`BENDER_HASHSEED` (only used in PRF builds). Eight pairs alternate order,
with no concurrent trials. A separate instrumented binary
runs once per setting at the same size; its timings are not scored. Counters
are lane-zero scheduler dispatch outcomes and restart decisions, not a
separate measure of VM stack switches.

The unchanged script prints rounded milliseconds; the wave phase includes
channel handoff, dispatch and any initial starts/parking not done in spawn.
Wall time includes CLI startup and exit. The median and exploratory paired
95% log-*t* interval summarize each metric independently. Darwin `wait4`
supplies per-process maximum RSS; a 100 ms sampler enforces a 3 GiB guard.
The runner also checks the host memory-pressure indicator before each launch,
caps each process at 120 seconds and verifies exact output and clean exit.

The repository's [post-fix evidence](../../results/cross-runtime-wave-dd1d66e8/README.md#wave-fiber-regression)
already recorded 1.852 s and 1.77 GB peak at this size. The earlier
[wall-cap failure](../../cross-runtime/wave-scale-results.md#two-distinct-failures-not-one)
was not a current memory requirement. The upgrade to one million was gated
by the separate [100,000-fiber smoke test](smoke.json).
