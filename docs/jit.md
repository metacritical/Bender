# Bender’s JIT backends

This AI-authored guide describes what runs today, what is experimental, and
where to find the implementation. **On supported desktop builds, no flag
is needed to get the automatic JIT.** Native AOT takes priority. Runtime
compilation is for eligible hot code that still runs in the VM, including code
created by `eval` after an AOT image starts.

All three [build profiles](compiler.md#run-a-script-or-build-an-executable)
keep the automatic JIT policy on supported hosts.
`bender build app.ben --dev --no-jit` builds an interpreter-only image.
`bender build app.ben --no-jit` keeps ahead-of-time native code and VM fallback.

| Path | How to choose it | What it generates |
|---|---|---|
| Direct ARM64 | Ordinary `bender`, or `--aot` with no JIT flag. Explicit: `--jit=arm64`. | AArch64 instruction words in executable memory |
| Direct x86-64 / IA-32 | Automatic on matching builds. Explicit: `--jit=x86_64` or `--jit=x86`. | SSE2 instructions in executable memory |
| TinyCC in memory | `--aot … --jit=tinycc --jit-tcc-lib /absolute/path/libtcc.a` | A small C function → linked `libtcc` → in-memory native code |
| Clang dylib in an AOT image | `--aot … --jit=clang` | The same small C function → Apple Clang → temporary dylib |
| Live executor via Clang dylib | `make desktop-jit`; then `BENDER_JIT=clang build/bender-jit …` | A live Bender function → shared native-executor C emitter → Apple Clang → dylib |
| LLVM ORC | [Separate research branch](https://github.com/metacritical/Bender/tree/research/llvm-orc-jit), `--jit=orc` on that branch only | LLVM IR → ORC LLJIT → in-memory native code |

### Build time and runtime

<!-- Backend and shared-profile updates AI-authored by OpenAI GPT-6.3 Astra. -->

`--backend direct` requests [ARM64 application objects](compiler.md#how-direct-aot-links-an-executable)
before launch. It requires WPO, native executors and a supported ARM64
macOS or Linux Clang target. Only verified scalar loops qualify. A
successful build can emit zero direct bodies. The launcher and other C
code still need a C toolchain. `--no-jit` leaves those AOT choices intact.

`--jit=arm64` generates instructions in memory after launch. Runtime
x86-64 JIT support also works independently of the ARM64 object writer.
`--jit=tinycc` links a library for compiling small
functions at runtime; it leaves the application build driver unchanged.
The [libtcc application experiment](building.md#experimental-libtcc-builds)
used the file-output API with all JITs disabled.

## Automatic leaf tier

The automatic tier reads the live function's **register bytecode** and
works on its VM frame slots. It can run without the [SSA graphs used by
WPO](architecture.md#two-views-of-the-program). For example, a function
created by `eval` can qualify after the application has started. The
[register allocation guide](architecture.md#who-assigns-registers)
distinguishes VM slots, physical registers and generated C locals.

[Proper tail calls](architecture.md#calls-and-recovery) already work in
the VM. A named or mutual tail call can replace the frame before the JIT
checks the callee. A self call compiled as a backward jump stays within
the same function and does not count as another leaf entry.

After a Bender function call or tail call sets up its real frame and passes the
normal GC and AOT checks, the VM can consider a fixed-arity arithmetic function
with 8–32 adds, subtracts, or multiplies followed by a return. Direct ARM64
and x86-64 handle up to 32 frame slots. Their
[linear-scan allocator](../src/include/bender-jit-scan.h) reuses registers
after the last read and spills to aligned stack storage under pressure.
IA-32 and the experimental C leaf backends retain the eight-slot limit.
The tier counts 256 qualifying calls to the same shape on a thread.
On macOS ARM64, `BENDER_JIT_EARLY=1` opts the direct leaf backend into
compilation on the third qualifying call. It can reuse an exact match or
publish changed bytecode in a free slot in the eight-plan cache.
It checks the actual bytecode and proves that every input slot is initialized
and every intermediate is finite under the operand guards. At entry it checks
the live inputs and floating-point mode. A failed guard leaves the frame
untouched, so the original bytecode runs. A successful leaf writes back its
results and the VM executes the original `RETURN`.

- **Direct ARM64** encodes the instruction words itself. It does not invoke an
  assembler, use LLVM, or start a compiler process. The VM frame supplies the
  live slots; the generated code loads and stores them at verified offsets.
  Bender writes a private page, seals it read/execute, and synchronizes the
  instruction cache. See the [encoder](../src/include/bender-auto-jit.h) and
  [executable-memory policy](../src/core/execmem.c).
- **TinyCC** emits freestanding C from that same proof. The generated function
  receives an array of doubles, not a VM, heap, or function pointer. The
  statically linked `libtcc` compiles and relocates the function in process.
  It does not need a compiler, SDK, or dylib at deployment. Use the
  [pinned Darwin build recipe](../tools/build-jit-tinycc.sh), not an arbitrary
  archive with different relocation or executable-memory behavior.
- **Clang in an AOT image** emits the same freestanding C but runs
  `/usr/bin/clang` with a deadline in a private scratch directory. It loads
  the temporary dylib into the running process, looks up the numeric entry
  point, and removes the temporary files. The handle stays live with the
  published plan. This does **not** relink or modify the app on disk, and it
  has no cross-run artifact cache. See the [two C backends](../src/include/bender-jit-c-leaf.h).

These backends share at most eight published code units per process. Workers
can share immutable code, not VM frames. A foreign definition must pass the
same bytecode and input guards. The default tier compiles leaves and leaves
installed AOT executors alone. The separate, opt-in loop pilot
(`make DIRECT_JIT_LOOPS=1`, then `BENDER_JIT_LOOPS=1`) can enter a bounded
arithmetic block on a taken backedge after its original poll. On macOS
ARM64 it also compiles guarded counted reductions, scalar loops with early
exits, and in-range literal fills. The loop pilot uses a 256-backedge
warmup threshold. A narrower
indexed-reduction pilot additionally requires `BENDER_JIT_INDEXED=1`; it
recognizes only the guarded spectral-norm loop shape described in
[its contract](recovery/source-jit-indexed.md).
[Full execution contract](internals/auto-jit.md) ·
[Benchmarks](benchmarks.md)

### Reusing JIT warmup observations

On macOS or Linux, [build a development image](compiler.md#run-a-script-or-build-an-executable)
with `--dev --shared-pgo`. A collecting launch runs the VM with JIT
startup deferred. On a later launch the [direct JIT](../src/include/bender-jit-shared-profile.h)
can use a completed observation to compile a matching leaf on its first
qualifying call. The reader accepts up to 32 named arithmetic leaves,
each with at least 256 calls and one signature of 1–8 numeric arguments.
It checks the definition identity, bytecode and live arguments. An
unmatched function uses ordinary warmup. `BENDER_JIT_REPORT=1` reports
`shared-jit` matches and actual entries separately.

The same observation can rank native candidates in a later
`--production --shared-pgo` build. A `--dev --shared-pgo --no-jit` image
can still collect it. See [sharing development observations](internals/pgo-auto.md#sharing-development-observations).
The explicit shape-training experiment below has a separate format,
takes precedence over shared JIT warmup and is scoped to one executable.

The AI-authored macOS ARM64 experiment uses the direct launcher in a
compiled image. Build it from a clean tree with Apple Clang and Python 3:

```sh
make clean
make -j6 DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 all
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 test-direct-jit-feedback
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 test-direct-jit-vector-update
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 test-direct-jit-copy
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 test-direct-jit-capture
build/bender build bench/benchmarksgame/mandelbrot.ben --dev -o build/mandel
BENDER_JIT_LOOPS=1 BENDER_JIT_CAPTURE_BOUND=1 BENDER_JIT_TRAIN=1 build/mandel 200 > /dev/null 2> build/jit.log
profile=$(sed -n 's/^jit-profile: //p' build/jit.log)
BENDER_JIT_LOOPS=1 BENDER_JIT_CAPTURE_BOUND=1 BENDER_JIT_REPORT=1 BENDER_JIT_PROFILE="$profile" build/mandel 600 > /dev/null
```

Training exports up to 32 published bytecode shapes on stderr. The same
executable can compile a matching shape on its first qualifying entry.
The record binds the Mach-O UUID, plan kind, slot count, arity where
applicable, and all instruction words through the exit boundary. A changed
UUID, malformed record, duplicate or truncated input invalidates the
profile. An unmatched shape uses ordinary warmup. The launcher still checks
the live bytecode, argument guards and poll state. A match counts a warmup
decision. `jit-seeded` counts actual machine-code entries on plans the
winning publisher compiled on the first qualifying observation. These
observations are independent of native WPO profile ranking. A `--no-jit`
image cannot consume them.

The native store commit probe disables the direct backend. To verify
the generated launcher still links and runs the VM path, use a separate
clean macOS ARM64 build. Repeat without `DIRECT_JIT_LOOPS=1` to check
the commit probe alone. Clean again before returning to normal builds.

```sh
make clean
make -j6 DIRECT_JIT_LOOPS=1 NATIVE_COMMIT_PROBE=1 NATIVE_EXECUTORS=1 all
make DIRECT_JIT_LOOPS=1 NATIVE_COMMIT_PROBE=1 NATIVE_EXECUTORS=1 test-direct-jit-commit-fallback
```

On the loop build without the commit probe, `BENDER_JIT_VECTOR_UPDATE=1` independently enables a
counted loop with one constant-index numeric read, immediate addition
and store to the same index. It checks the live receiver on each entry.
Ordinary arrays and owning double vectors use binary64. Single-precision
vectors require a proof that every stored result is exact in binary32.
Misses leave the current iteration to bytecode. Each batch covers at
most 128 iterations and leaves the final latch poll to the VM.

On macOS ARM64 the AI-authored `BENDER_JIT_LOOPS=1 BENDER_JIT_ARRAY_COPY=1`
experiment recognizes a counted loop such as `(for i 0 n (put dst i (src i)))`.
It checks both live arrays, the full range, and the numeric cells in each
batch. Weak arrays, growth, managed values, pending arguments and collection
pressure keep the current iteration in the VM. The generated code polls
at each callable read and internal backedge. It returns to the VM at the
original call or jump if interrupted, and leaves the final jump to bytecode.
With `BENDER_JIT_REPORT=1`, `direct-copy` counts only entries completing
at least one store and the number of completed copies. The experiment
is off by default. Use `--array-copy` with `bench-wpo-jit-modes` to enable
it in each JIT arm and retain those counts in the CSV.

The AI-authored linked-copy experiment adds a separate build switch,
`BENDER_WPO_JIT_COPY=1`. A selected boxed WPO executor can request a batch
at a matching header before it runs the ordinary strip. The VM still defers
to the executor. A refusal leaves the strip intact. A completed batch
continues at the original jump; an interrupted batch hands the already
charged call or jump back to the VM. The `direct-linked-copy` diagnostic
counts completed work within `direct-copy`; do not add the two totals.
Active work profiling disables this path. A custom `bender_native_poll`
mapping also keeps the original executor in control of every poll. A
`wpo-jit-copy` build message identifies a candidate; the C preprocessor
omits the call on unsupported targets and under poll overrides.

On Apple Silicon with Clang and Python 3, use a clean checkout:

```sh
make clean
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 all
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-copy test-wpo-jit-copy test-wpo-jit-report
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 bench-wpo-jit-modes ARGS="--array-copy --linked-copy --linked-pairs --only fannkuch --blocks 12 --out ../linked-copy-results"
python3 -B bench/wpo_jit_report.py ../linked-copy-results/results.json ../linked-copy-results/modes.csv
python3 -B bench/wpo_linked_copy_pairs.py ../linked-copy-results/results.json ../linked-copy-results/pairs.csv
```

Use a new results directory. When a trained build emits a linked site,
scoring the combined mode requires completed linked copies in both the
timed image's diagnostic run and the separate native retirement probe.
The six modes compare complete configurations. `--linked-pairs` then
times the same trained executable with JIT on, alternating just
`BENDER_JIT_LINKED_COPY=0` and `1`. Both arms use the same residual
profile and pay for reaching the handoff. The disabled arm can still
use JIT elsewhere. The separate CSV leaves pairs unscored when no
linked site runs or either arm lacks trained native execution.

In generated images, `BENDER_JIT_LOOPS=1 BENDER_JIT_CAPTURE_BOUND=1`
allows a scalar loop to load its numeric upper bound from a closure.
The AI-authored guard rereads that value from a detached environment
or a verified ancestor frame on the current fiber before each batch.
The batch cannot call or yield. The original load destination is restored
even when the loop uses it as scratch space. Cross-fiber open captures
and unsupported operands stay in the VM. `direct-scalar` includes this
path. Both flags are required for the captured-bound experiment.

For the AI-authored matched comparison on the same clean build, run:

```sh
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 bench-wpo-jit-modes ARGS="--out ../jit-modes"
python3 -B bench/wpo_jit_report.py ../jit-modes/results.json ../jit-modes.csv
```

Use a fresh output directory. The runner trains on smaller inputs,
checks the larger test inputs against the VM, and records JIT entries on
separate runs. Six launch orders compare VM, VM with JIT, VM with
profile-guided JIT warmup, static native WPO, and trained native WPO
with the JIT disabled and enabled. A training run with no matching
observations leaves the corresponding profile-only comparison unscored.
The repeatable `--only` option takes `mandelbrot`, `spectralnorm`,
`nbody`, `fannkuch`, `fasta`, `binary-trees`, `k-nucleotide` or `update`.
The separate `--only mixed` control uses the feedback fixture's runtime
assembled arithmetic and vector bytecode inside a compiled driver. It
checks whether the two tiers can execute together. This synthetic control
is excluded from the default panel and application scores.
Use `--blocks 0` for verification only. The K-nucleotide runs read the
check and performance FASTA inputs from separate files. Other application
sizes are smaller than the canonical performance inputs. These results
are separate from the Game scores.

`results.json` records every launch, the two training costs, build times,
accepted native observations and per-process JIT counters. Both native
builds include the same launcher JIT policy. Separate probes recompile
the saved launcher and a copy of executor C with counters at profile-hinted
branches and explicit `NX_RETIRE` sites. Native scores require a positive
retirement count. The general `native_ops` count includes attempts that
can still fail a guard, and only some operations have retirement markers.
Profile-guided native
scores also require an executed hinted branch. This conservative rule can
exclude profiles useful only for other optimizations. `--work-profile`
disables JIT, so the combined probe sets an executor report destination
directly and checks for work by both tiers in one process. It trains with
its own UUID and must produce the same residual shapes. The uninstrumented
binaries also check output with deoptimization and continuation controls;
some executors can still run under those controls.
Zero-entry JIT configurations and missing training evidence are marked
unscored. Their elapsed times remain in `diagnostic_ms` to show the cost
of enabling an unused path. The combined mode requires accepted native
feedback and JIT execution; it may compile a residual site from cold.
`matches` distinguishes earlier warmup from ordinary JIT entry.

Starting or resuming a fiber does not trigger this automatic tier. A fiber
can call an eligible function through the usual dispatch and share its compiled
code with other fibers. The function runs against the current fiber's frame.
Channel waits, wakes and scheduler operations stay in the existing C runtime.

## The live-bytecode → C → dylib experiment

This is a **separate launcher**, not what ordinary `--jit=clang` selects:

```sh
make desktop-jit
BENDER_JIT=clang build/bender-jit --threshold 1 --calls 32 \
    examples/desktop-jit/reciprocal-squares.ben 1 10001 0
```

1. The owner VM compiles a restricted Bender function and completes the
   warm-up calls in the interpreter.
2. Between calls, it disassembles that **same live function**. The
   [executor adapter](../tools/jit-executor-unit.ben) checks the decoded
   operations against the original words, then uses the shared AOT executor
   emitter to generate C for the real VM frame layout. The generated executor
   keeps original bytecode PCs, scheduler polls, and interpreter exits.
3. The owner sends only the generated C to the compiler controller. Apple
   Clang builds a Mach-O dylib; `dlopen` maps it into the same process.
4. The [owner host](../tools/desktop-jit/host.c) checks the exported descriptor's
   layout, live bytecode, permitted entry PCs, and AOT precedence before
   installing it. The next call can enter through ordinary VM dispatch.
   The harness compares native results bit-for-bit with its interpreted
   reference. A compiler or admission refusal keeps interpreting; a crash
   or mismatch is not hidden by replay.

Unlike the AOT image leaf compiler, this harness can handle some bounded
numeric reductions. It has an optional private `--cache-dir` that can skip
the compiler on later launches; the new VM still emits and checks the live
unit before use. It is not a general-purpose application launcher or a
sandbox for arbitrary dylibs. [Supported forms, cache, and replay tests](../tools/desktop-jit/README.md)

## Profiling, portability, and the unsafe FFI

- **Profile-guided optimization (PGO) and JIT warmup.** Offline PGO guides
  native AOT. The JIT normally counts calls in the running process. Shared
  development feedback or explicit shape training can shorten warmup.
  `--no-pgo` skips cached WPO rankings; `--no-jit` disables runtime
  compilation. A profile never replaces the live guards. Full VM profiling
  suspends the automatic leaf path in that VM.
- **The direct tier targets macOS and Linux** on little-endian ARM64
  and SysV x86-64, plus Linux i386 with SSE2 scalar math. See the
  [qualification limits](internals/auto-jit.md). iOS and Switch builds omit it and disable
  Bender's executable-memory FFI. On supported desktop targets, `--no-jit`
  omits the backend from the image and disables those primitives process-wide.
  Ordinary bytecode `eval`, AOT and offline PGO still work. `BENDER_JIT=off`
  is a softer run-time control: it does not revoke FFI permissions.
- **Executable-memory FFI isn't a compiler.** `unsafe/jitfn` takes machine-code
  bytes the caller already produced. `unsafe/exec-alloc` and
  `unsafe/exec-protect` provide lower-level mapping operations. They do not
  translate Bender bytecode or install guarded VM executors.
- **LLVM ORC is independent of TinyCC.** On the research branch Bender builds
  and verifies the IR directly and calls LLVM's in-process materializer.
  It uses the matching shared LLVM library at runtime; the branch does not
  add that dependency to `master`.
