# Cross-runtime concurrency benchmarks

Compares Bender against Erlang and Go on the same two questions. Every script
emits one machine-readable line, and `run.sh` turns them into one table.

```
./bench/cross-runtime/run.sh [N]        # default N=1000000
make bench-concurrency                  # same, plus Bender's concurrency microbenchmarks
make bench-bender                        # Bender only, no Erlang/Go needed
```

## 1. Trampoline wave (`wave.ben`, `wave.erl`, `wave.go`)

For the `3d85e8dc6` rotating launches see the
[million-hop results](../../docs/benchmarks.md#million-hop-trampoline-wave)
and the [earlier December 18 report](../results/wave-refresh-ccdb102e0/README.md).
It compares separate Bender fiber and actor modes against single-scheduler
Go and Erlang, plus Rust/Tokio, Python asyncio and Ruby.

Build a chain of N processes. Process i receives a value, adds 1, forwards it to
process i+1. The last one reports the final value, which **must equal N**.

This is a **dependency chain**, not parallel work: every hop waits for the
previous one. It measures spawn cost plus per-hop message latency. **Cores
cannot speed it up**, so a low wave time is not "more parallel".

The runner defaults to 11 lanes; override with `WAVE_LANES`. Earlier small
single-VM runs showed quadratic scaling, while routed runs were faster. These
observations do not establish a GC cause or prove linear scaling to 1M.
The token is serial, but placement can still change scheduling overhead.

Bender emits deterministic `procs/result` on stdout and phase timings on stderr,
so PGO parity compares results rather than nondeterministic clock readings.
See `pgo-results.md` for the three-training-run release experiment and limits.

### Reproduce the rotating panel

Use macOS ARM64, Python 3.11+, Go, Erlang, Cargo/Rust with the locked Tokio
dependencies, and Ruby. Use a clean, dedicated checkout at `3d85e8dc6`
for the January refresh or `ccdb102e0` for December 18. Save any existing
build artifacts before cleaning. From that checkout:

```sh
make clean
make -j6 CC=clang NATIVE_EXECUTORS=1 all
build/bender -v
python3 -Bu bench/cross-runtime/refresh-wave.py \
  --runtime "$PWD" --revision "$(git rev-parse HEAD)" --out build/wave-refresh </dev/null
python3 -B bench/cross-runtime/wave-table.py \
  build/wave-refresh/receipt.json build/wave-report </dev/null
make test-wave-refresh </dev/null
```

For the separate January production run, repeat the Python commands
with `--optimized c` on `refresh-wave.py` and fresh `wave-production`
and `wave-production-report` directories. Keep the sessions separate.
<!-- AI-authored by OpenAI GPT-6.3 Astra. -->

### Use the Game production flags

On the same macOS ARM64 setup, use the following commands after a clean
build. Keep unrelated compiles and measurements off the host. To measure
another checkout, point `--runtime` at that build and supply its revision.

```sh
for mode in fibers actors; do
  python3 -Bu bench/cross-runtime/refresh-wave.py --game-wpo "$mode" \
    --runtime "$PWD" --revision "$(git rev-parse HEAD)" --out "build/game-$mode"
  python3 -B bench/cross-runtime/wave-table.py \
    "build/game-$mode/receipt.json" "build/game-$mode-report"
done
```

Each program trains on one million hops in its own cache using a `--dev`
image with shared PGO and JIT off. The final build uses the Game defaults:
`--no-incremental --production --backend c --no-jit --shared-pgo`.
`--production` enables WPO. This mode leaves individual passes at their
production defaults. The older `--optimized c` path sets 41 explicit
pass switches and a budget. Check `*.optimization/production.log` for
profile acceptance, the scalar selection count and the native kernel count.
Acceptance alone does not imply that a body was specialized.

The fiber panel includes native AOT, Rust/Tokio, Go and Erlang. The
actor panel compares local and 11-lane routing separately. Each runs a
10,000-hop check, a full-size warm-up and ten balanced measured rounds.
Use `make test-wave-refresh` for the order and receipt checks.
<!-- AI-authored by OpenAI GPT-6.3 Astra. -->

`--runtime` may point to a separate clean archive build if `--revision`
matches the revision stamped on its binary. The result directory must be
new. Build artifacts are temporary; checks, every launch, and the audit
are retained in `receipt.json`. The CSV includes clock boundaries, host
load and memory readings, and unsuccessful launches, if any.

Add `--native-peers` to that command to include Natalie AOT and ClojureNative.
Use `NATALIE_BIN` and `CLOJURENATIVE_BIN` for executables outside `PATH`.
Natalie compiles `wave.rb`; `wave.jank` measures the same one-token chain
with allocated continuations and a trampoline, without mailbox scheduling.
The receipt records absent tools, failed builds, and failed launches.

Use `wave-attribution.py` to repeat a comparison across already built
revisions (pass `--runtime SHORT_SHA=PATH_TO_BENDER` once per runtime,
current last). It runs the same source with hard JIT disabled, checks
current scheduler toggles as separate arms, and rebuilds single-scheduler
Go and Erlang references. Fully cooperative mode is a diagnostic, not a
recommendation to disable preemption for applications.

### Python and Ruby variants

Same chain, same output shape (`procs=N result=N` on stdout, phase timings on
stderr), stdlib only -- no gems, no uvloop. Each file's header says what it
measures and how it maps to `wave.ben`.

| file | primitive | notes |
|---|---|---|
| `wave.py` | asyncio Task + `Queue(maxsize=1)` | one thread, one event loop: concurrent, not parallel |
| `wave-gen.py` | plain generators + driver loop | **not actors**; floor cost of a suspended Python frame |
| `wave.rb` | Fiber + one-slot mailbox, tiny run-queue scheduler | lazy start by default; `WAVE_RB_EAGER=1` parks every fiber (~30 KB each) |
| `wave-ractor.rb` | Ractor + `Ractor.receive` / `Ractor::Port` | real parallel actors; heavyweight, large N may fail |
| `wave-thread.rb` | Thread + `Thread::SizedQueue(1)` | native threads; macOS caps a process at 4096, so small N only |

```
python3 bench/cross-runtime/wave.py 1000000
ruby bench/cross-runtime/wave.rb 1000000
```

### Startup-boundary diagnostics (Bender only)

`wave-fenced.ben` keeps the one-shot chain bodies but inserts a same-lane
sentinel acknowledgment between producer spawn completion and token injection.
It reports `submit_ms`, `fence_ms`, `ready_wave_ms` and total. The fence proves
previous requests were constructed, not that every actor reached its first
receive. It requires routed same-lane PIDs and rejects `:steal`.

`wave-warm.ben` instead sends two sequential tokens through actors that handle
two messages. Both results are checked (N and N+1); it reports spawn, first and
warmed traversal separately. This changes lifetime and GC substantially; it
is not interchangeable with the one-shot wave, nor a pure steady-state test.

The original `wave.ben` spawn timer ends when producer calls return; routed
spawn return is not an acknowledgment of worker readiness. Do not interpret
its wave interval alone as steady-state message throughput. See
[`spawn-batch-fenced-eb5117ed`](../results/spawn-batch-fenced-eb5117ed/README.md)
for matched measurements, raw samples and limits. The original benchmark is
unchanged.

### Phase-labelled variant (`wave-phased.ben`)

Same chain, same actor body, same handoffs and the same deterministic
`procs=N result=N` on stdout as `wave.ben`; it additionally writes six
`phase=` markers to stderr (`spawn-start/end`, `wave-start/end`,
`shutdown-start/end`) with monotonic microsecond timestamps and timings at
`%.3f` ms instead of `%.0f`. Use it when the split between spawn, wave and
shutdown matters; `wave.ben` remains the parity reference.

N is a required integer `>= 1` with no upper cap beyond int32; invalid N exits 2
with nothing on stdout. Malformed input (`5x`, `10abc`, `1e`, `0x`, leading
space) is rejected the same way, because `scan-number` returns nil for all of
them; `1.5e2` is accepted as 150.

**Clock note.** Timestamps come from `(os/clock :monotonic :tuple)`, which
returns `[tv_sec tv_nsec]` (the `:tuple` branch of `os_clock` in
`src/core/os.c` wraps `tv_sec`/`tv_nsec` directly). Confirmed against the parent
runtime: `(1394009 105833000)` and the `:double` form `1394009.105833` both give
`1394009105833` us. So the conversion is `sec*1000000 + ns/1000`.

Scaling the seconds term by `1000` (milliseconds) instead mixes units. Inside a
single second the two terms happen to agree, so short runs look correct; once a
phase crosses a second boundary the result is wrong, and *both* symptoms matter:

| phase length across a boundary | true | buggy | symptom |
|---|---:|---:|---|
| sub-millisecond | 1 us | −998999 us | **negative** |
| ~100 ms | 100000 us | −899000 us | **negative** |
| ~1.2 s | 2220000 us | 222000 us | 1.8 s undercount |
| ~3 s | 3000000 us | 3000 us | 3 s undercount |

A real 12000-process run crossing a boundary reported 236544 us for a true
1235544 us wave — a 1 s undercount with a positive sign, which a sign-only
check would have missed. This bug existed here and is fixed; `now-us` converts
unconditionally (no "ns vs us" scale heuristic, which would itself misread a
sub-microsecond fraction near a boundary), and a cheap guard exits 3 if two
adjacent reads decrease.

Covered two ways rather than by tiny-N spot checks:

* deterministic rollover control — feeds boundary-crossing `[sec ns]` pairs
  directly and asserts the fixed formula stays positive *while confirming the
  old formula fails those same cases*;
* live control — crosses three real second boundaries, asserts zero backward
  steps, and cross-checks the tuple value against the `:double` form.

Forced-boundary runs (12000 processes, four consecutive trials) all straddled a
real second boundary with positive, sane durations.

**Inter-phase gap, disclosed not hidden.** `wave-start` is sampled after the
`spawn-end` marker is printed, so `wave_ms` excludes that marker's own write,
while `spawn_ms` encloses the `spawn-start` write. The difference is reported
as `label_lag_us` and is not folded into either interval; `total_ms` spans
`spawn_start`..`wave_end`, so `spawn_ms + wave_ms + label_lag_us/1000`
reconciles with it.

**Lane placement is not observable from script.** The runtime exposes no
per-actor lane identity. `proc/self-pid` returns `[:pid lane serial ctl]`, but
that lane field is hardcoded to the literal `1` in `src/core/proc.c`
(`cfun_proc_self_pid`) -- it is a shape marker, not the executing worker --
`proc/lanes` reports only how many worker VMs exist, and `proc/lanes-stats`
reports overflow-queue push/pull counts. So `wave-phased.ben` prints
`placement=unknown` and the configured worker count, and never infers a lane
from chain index or lane count. Do not read a placement claim into its output.
Adding real per-actor placement would need a new runtime metric; sampling per
actor inside the chain would add work to the timed path.

## 2. Live-process memory (`memory.ben`, `memory.erl`)

How much memory does one **resident** process cost?

This exists because an earlier comparison was invalid: both sides spawned
processes that **exited immediately**, so neither ever held N processes at once.
A process that sends its answer and dies is a queue entry, not a resident
process. Here every process blocks on `receive` until the whole set is up, and
only then is memory measured.

`memory.erl` also reports `base_mb`, the VM's own footprint before spawning, and
the table shows the **marginal** cost -- without subtracting the baseline, small
N is dominated by the runtime itself.

## Reading the numbers

- **Timings on a loaded machine are noise.** The script prints swap and load
  average first; if swap is in heavy use, the numbers are measuring the kernel.
- **A `WRONG` verdict means the chain dropped or duplicated a hop.** That is a
  correctness failure, not a performance one -- investigate before comparing
  times.
- Bender's `wave.ben` and `memory.ben` use `proc/spawn` / `proc/spawn-local`
  per the note in each file; the memory harness deliberately uses
  `spawn-local` so it measures process cost rather than the cross-lane routing
  path (which has a known ~3x tax, see
  `docs/internals/lanes-and-captured-state.md`).
