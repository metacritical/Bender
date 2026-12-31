# Bender build profiles, execution tiers and compiler bootstrap

AI-authored engineering guide under user direction. Implementation reference:
`wpo/integration` at `cb7a6ec52`. The user accepted the three-profile CLI
and the direction for consolidation. The **eventual defaults** below are
design recommendations. Check the implementation table when debugging a
build. This document belongs to the internal archive.

Three choices answer different questions:

1. **Run or build?** Run source now, or produce an executable for later.
2. **Which application profile?** Choose how much work the compiler does
   before the application starts.
3. **Which compiler?** Use Stage 1 for all three profiles. Stage 2 is an
   experimental alternative for studying compiler self-specialization.

## Everyday commands

To measure the speculative range guard correction separately from array
induction, use a clean Apple Silicon checkout with Git history including
`59b11d671`, Python 3 and Apple Clang. The AI-authored comparison uses
one runtime and two private copies of the tools. Only the earlier copy of
`native-loop-strip.ben` comes from history. Both builds disable array
induction, PGO and the JIT. The runner checks generated C differences,
normal and forced outputs, and alternates whole-process order over 12
pairs. Workloads without changed sites remain unscored. The previous
emitter is for measurement only: it can set extra FP exception flags.

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 bench-wpo-range-guards ARGS="--out ../range-guards"
make NATIVE_EXECUTORS=1 bench-wpo-range-guards ARGS="--shift --out ../range-shift"
make NATIVE_EXECUTORS=1 test-wpo-range-decode
make NATIVE_EXECUTORS=1 bench-wpo-range-guards ARGS="--decode --out ../range-decode"
make NATIVE_EXECUTORS=1 bench-wpo-range-guards ARGS="--prefix --out ../range-prefix"
python3 -B bench/wpo_guard_report.py decode ../range-decode ../range-decode.csv
python3 -B bench/wpo_guard_report.py prefix ../range-prefix ../range-prefix.csv
```

The `--shift` experiment requires `b55be46cc` in Git history. Both arms
reject fractional and nonfinite values before conversion. The runner
replaces `native-loop-strip-int.ben` in the mask arm, verifies that only
the body of the emitted binary64 helper changes, then times the original
mask against the single-shift implementation. Run the boundary and FP
status checks with `build/bender --no-jit test/suite-native-spec-integral.ben`
on native macOS or Linux ARM64 or x86-64 with Clang or GCC.

The AI-authored `--decode` comparison uses the current emitter for both
arms. `BENDER_WPO_RANGE_DECODE=1` compares singleton integer ranges by
their binary64 bits when negative zero is excluded. For other ranges
it checks the exponent and fractional bits and produces the signed
integer directly. Both paths keep the original double. The switch
defaults off and `--no-wpo` clears it. The runner verifies the emitted
bounds, zero policy and output slots, then relinks each timed source
with separate counters. Both input sizes must exercise speculation in
a changed strip and agree on active, refused and generic counts.
The linked differential also checks fractional inputs, interruption,
recovery and FP status against the VM.

The `--prefix` control requires `1449bd497` in Git history. It checks
the [numeric prefix](wpo-spec-progress.md) before a nested loop and
requires matching completed reads in the active strips. The AI-authored
offline verifier uses Python 3.9+ and Git with the captured commits. It
checks the saved images and sources against their hashes, replays both
sizes' probe logs and recalculates the 12 paired wins and medians before
exporting the CSV. Zero-site workloads stay in `results.json` only.
Run `make test-wpo-spec-report` for the offline regression tests.

Examples assume `bender` is on `PATH`. From a checkout substitute
`./build/bender`. Use `bender --help` for the
general interface and `bender build --help` for the profile interface.

```sh
bender                               # interactive REPL
bender app.ben                       # compile to bytecode and run now
bender --no-jit app.ben              # run source through the interpreter
bender build app.ben --dev           # package a VM image
bender build app.ben                 # default release build
bender build app.ben --release       # same profile, explicitly selected
bender build app.ben --production    # request the extra WPO passes
bender build app.ben -o app-local    # choose the executable's path
./app-local                          # run the resulting application
```

`build` accepts one `.ben` file. The default output is beside the input
with `.ben` removed. Run a build in a writable directory and choose `-o`
if the default name is already in use. The compiler also writes generated
C and, on the native path, a `<output>-native` directory. Build profiles
do not start the application. Compilation can execute macros, so treat
source and compiler tools as trusted inputs.

Profile flags can precede or follow the source. Multiple profile selections,
unknown options, duplicate `-o`, missing values and a direct attempt to
overwrite the source are errors. A regular file named `build` in the current
directory takes precedence for compatibility with scripts. The usual
`build/` directory does not interfere.

## Implemented profile defaults

| Decision | `--dev` | `--release` or omitted | `--production` |
|---|---|---|---|
| Package executable bytecode and VM | Yes | Yes | Yes |
| Native application executors | No | Where eligible | Where eligible |
| Automatic runtime JIT | Supported hosts | Supported hosts | Supported hosts |
| Additional WPO passes | Off | Opt in with `--wpo` | Requested |
| Scalar selection budget with WPO | Inapplicable | 64 | 256 |
| Guarded table hits and complete signed array fills | Off | Opt-in with WPO and individual switches | Requested with WPO |
| Compatible observations for ranking | Off | With WPO | With WPO |
| Automatic training or application replay during build | Off | Off | Off |
| Incremental native reuse | Inapplicable | Opt in | Opt in |
| Experimental early semantic SSA as universal lowering path | No | No | No |

The native backend already analyzes the program and emits eligible
executors. `--no-wpo` disables the additional passes. A production
build does not guarantee that a particular function specializes. The host
runtime, target architecture, proof obligations and budgets all matter.

### Overrides and useful combinations

| Command | Effect |
|---|---|
| `bender build app.ben --dev --no-jit` | VM image with interpreter-only execution |
| `bender build app.ben --no-jit` | Keep AOT code and VM fallback; omit runtime code generation |
| `bender build app.ben --no-native` | Package bytecode; allow the JIT |
| `bender build app.ben --no-native --no-jit` | Disable both native application tiers |
| `bender build app.ben --wpo` | Request extra passes with the release budget |
| `bender build app.ben --production --no-wpo` | Use standard native compilation |
| `bender build app.ben --production --no-pgo` | Keep WPO and its budget; ignore cached observations |
| `bender build app.ben --no-incremental` | Override an inherited incremental-cache request |

`--no-native` also disables implicit production WPO. Explicit `--wpo`
conflicts with `--dev`, `--no-native` and `--no-wpo`. For source execution
place `--no-jit` before the script. For a built application place it after
`build` so the image itself omits runtime code generation.

### Selecting the application AOT backend

```sh
bender build app.ben --backend c --no-jit -o app-c
bender build app.ben --backend direct --no-jit -o app-direct
```

`c` selects the ordinary portable C path. `direct` opts into WPO and
the experimental ARM64 emitter for verified scalar regions. It requires
a native-executor runtime, ARM64 Clang and a supported little-endian
macOS or Linux ABI. The flags apply to native applications, not `--dev`,
`--no-native` or library builds. `direct` conflicts with `--no-wpo`.
`--no-jit` is independent: it disables runtime code generation in either image.

The bytecode has mutable frame slots. The compiler uses its SSA analysis
and original-PC recovery maps to select instructions and register or stack
locations for an accepted region. The [word encoder](../../tools/wpo/physical-arm64-encode.ben)
resolves internal branches; the [object writer](../../tools/wpo/arm64-object.ben)
writes little-endian instructions, symbols, unwind records and their relocation
entries into `<output>-native/native-arm64.o`. No host assembler encodes those
bodies. Inspect the link input with `nm` and `objdump -d`. Generated C supplies the launcher, frame
guards and fallback executors. Runtime guards cover live types, floating
point, and fiber state. A type miss or interrupt uses the existing recovery
path. A build may report **zero** object bodies, and an emitted body
may be bypassed by a specialized caller. The count printed by the build
is not an execution count. A build with no admitted function omits the object.
The final executable is linked by the host toolchain; this is independent of JIT.
See [who generates the instructions](../architecture.md#who-generates-the-instructions)
and [matched loop timings](../benchmarks.md#arm64-code-generation).
The [libtcc AOT probe](../building.md#experimental-libtcc-builds) needed
private target adaptations. `--jit=tinycc` does not enable them.

The ARM64 comparison recorded at `ac530d991` covered 106 benchmark
definitions and 3,242 bytecode PCs: 62 of the 90 mnemonics in
`src/core/asm.c`. Five definitions had linked direct
object bodies; the others had another implementation or no object selected.
This is function coverage for that corpus, not qualification of every
opcode or type combination. There is no x86-64 or IA-32 application object
emitter in this branch. The x86 runtime JIT and the host compiler's x86
output from C are separate paths.

The selector is AI-authored under user direction. To reproduce the linked
VM differential, build-profile parsing, and forced fallback checks:

```sh
make clean
make -j8 CC=clang NATIVE_EXECUTORS=1 all
make CC=clang NATIVE_EXECUTORS=1 test-build-profiles test-wpo-aot-machine
```

## Execution architecture today

```text
                         Bender CLI
                             |
             +---------------+----------------+
             |                                |
        Run source                       Build executable
             |                                |
             |                    +-----------+-----------+
             |                    |           |           |
             |                   Dev       Release    Production
             |                    |           |           |
             |                    |           |     Extra WPO passes
             |                    |           +-----+-----+
             |                    |                 |
             |                    |        Generated C + optional ARM64 object
             |                    |                 |
             |                    |          Host compiler and linker
             |                    |                 |
             |                    +--------+--------+
             |                             |
             |                   Launch packaged image
             |                             |
             +--------------+--------------+
                            |
                   VM with executable bytecode
                            |
          Verified AOT entry and guards satisfied?
                  /                         \
                yes                          no
                 |                            |
           Native executor             VM dispatch
                 |                            |
            guard failure              Eligible hot code
                 |                     and JIT available?
                 v                       /          \
          Recover VM state             yes           no
          at the required PC            |             |
                 |                  JIT code      Interpreter
                 +---------> resume via VM <----------+
```

The diagram describes dispatch choices, not a required sequence through
every tier. The interpreter can run a whole program. Automatic JIT is
available on supported desktop builds and compiles eligible hot bytecode,
including some code created after startup. Native AOT takes precedence.
The optional loop JIT benchmark mode has separate build/runtime controls;
ordinary automatic JIT does not imply that every loop is compiled.

`BENDER_JIT=off` is a soft runtime switch. `--no-jit` is the hard opt-out
for source execution or image construction. An interpreter-only build
still links native runtime primitives. See [JIT backends](../jit.md) for
target support, executable-memory policy and experimental tiers.

All code in one compiler or application instance shares its VM, heap,
garbage collector and fiber machinery. Guards must preserve the observable
order of writes, errors, allocation identity and suspension. A failed
entry guard can restart at entry. After visible work, recovery needs the
correct bytecode PC and live state. Never replay completed writes.
Keep eager collection semantics, strict numeric behavior and bounds safety
in every profile.

## How the CLI maps to the compiler

1. `cli-main` in [boot.ben](../../src/boot/boot.ben) dispatches `build`
   and locates the installed tools or the checkout's `tools/` directory.
2. [build-profile.ben](../../tools/wpo/build-profile.ben) validates the
   profile, selects environment settings and returns AOT arguments plus
   the permission to use ranking observations.
3. `aot-compile` uses the existing image builder. All three profiles pass
   `--no-auto-pgo` to suppress legacy automatic workload replay. The
   separate ranking permission allows compatible observations without
   authorizing application execution.
4. Native builds run [callgraph.ben](../../tools/callgraph.ben), then
   [mkimage.ben](../../tools/mkimage.ben). The host C compiler links
   the launcher, runtime and generated native code. A VM image skips
   native executor generation.

### WPO controls for compiler engineers

The profile supplies `1` for each enabled pass unless an individual
environment override is present. For example, use
`BENDER_WPO_STATE=0 bender build app.ben --production` to isolate a
captured-state regression. With WPO off the profile sets all of these to `0`.

| Environment variable | Eligible optimization |
|---|---|
| `BENDER_WPO_TVEC_BOUNDS` | Hoist proven typed-vector bounds checks to strip entry |
| `BENDER_WPO_NEST` | Cache invariant numeric reads in a read-only loop nest |
| `BENDER_WPO_DIRECT` | Guard direct calls to selected fixed-arity closures |
| `BENDER_WPO_STATE` | Specialize captured numeric state with immediate write-through |
| `BENDER_WPO_UNBOXED` | Share guarded unboxed numeric leaf helpers |
| `BENDER_WPO_RECURSIVE` | Specialize eligible self-calls on AArch64; prefer verified resumable chains for multiple call sites within the registry budget |
| `BENDER_WPO_SCALAR` | Replace eligible temporary aggregates with scalar values |
| `BENDER_WPO_SPEC` | Use [literal function contracts](../clj-spec.md#guarded-loop-specialization) to propose guarded vector and range specializations |
| `BENDER_WPO_GUARDED_CALLS` | Classify private and guarded-private call edges, arguments, captures and effects in the storage analysis |
| `BENDER_WPO_CALL_ABI` | Lower eligible numeric, array and recursive bytecode patterns to guarded private calls |

The ten switches above default to `1` when the build profile requests WPO.
Production requests two more by default:

* `BENDER_WPO_TABLE_HIT` recognizes a numeric update to the same
  string key in a plain table. `BENDER_WPO_TABLE_REUSE` stays separate.
* `BENDER_WPO_I32_WRITERS` uses `UNBOXED` to lower helpers whose
  initial loop fills the entire destination. The complete fill,
  checked arithmetic, exact FP status and nonallocating entry checks
  come from the [existing signed array passes](../architecture.md#what-each-wpo-pass-needs).
  Explicit mixed-length and shared-array experiments retain their own
  selection rules.

Set either to `0` to disable its production path. On a clean macOS ARM64
build with `NATIVE_EXECUTORS=1`, check both policies with:

```sh
make NATIVE_EXECUTORS=1 test-build-profiles
make NATIVE_EXECUTORS=1 test-wpo-table-hit test-wpo-table-direct
make NATIVE_EXECUTORS=1 test-wpo-length-write
```

`BENDER_WPO_I32_PERMUTATION=1` additionally selects the experimental
integer permutation matcher with `CALL_ABI`. It defaults off, including
under `--production`. See [admission and recovery](../architecture.md#how-bytecode-patterns-become-c)
and the [separate performance control](../benchmarks.md).

`BENDER_WPO_UNBOXED_LENGTH_CFG=1` additionally enables forward branches
and multiple returns in the array-length helpers described below. The
AI-authored planner propagates operand requirements through copies and
joins, then checks each SSA version against guarded slot inference.
It passes array pointers, binary64 numbers and VM truth values to the
helper. Each incoming edge writes its own inputs to fresh join locals.
All arguments needed as arrays or numbers are guarded before the call;
division checks and arithmetic run only on the selected path. Conflicting
uses, backedges and incomplete predecessor coverage prevent specialization.
This switch also defaults off and requires both parent switches.

`BENDER_WPO_UNBOXED_LENGTH_LOOP=1` extends that CFG experiment to
read-only loops. It requires `BENDER_WPO_UNBOXED_LENGTH_CFG=1` and
both parent switches. The AI-authored pass propagates storage
requirements through loop joins to a fixed point. Edge copies read all
sources before writing destinations. A helper can compare numbers and
read an ordinary array with `in` or `get`. Each executed read checks
its integer index, current bounds and element tag. Only finite normal
numbers and signed zeros qualify. Stores, captures, nested calls and
backedges to PC zero exclude a function.

The helper works in local storage for up to 128 taken backedges across
all its loops. Success charges one poll for the call and one per taken
backedge. On exhaustion, a failed read, an unsupported numeric result
or a pending interrupt, the caller discards the locals and restores FP
status. The original call retains its arguments and poll budget for VM
replay. This switch defaults off and `--no-wpo` clears it.

`BENDER_WPO_UNBOXED_LENGTH_WRITE=1` additionally permits one ordinary
array argument as the destination of numeric `put` instructions. It
requires all four switches above (`UNBOXED`, `UNBOXED_LENGTH`,
`UNBOXED_LENGTH_CFG` and `UNBOXED_LENGTH_LOOP`, each prefixed with
`BENDER_WPO_`). It defaults off. The AI-authored helper copies at most
128 elements to its stack, redirects reads of the destination to that
copy and records the overwritten indices. Other array arguments must
have disjoint backing. A callable array read (`call1` or `calli`) costs
one extra poll. The helper checks the total poll budget after the last
speculative instruction, then publishes only the overwritten elements.
No allocation, callback or collection can intervene. If a guard fails,
the VM replays the call with the original array and floating-point state.
Growth, writes to multiple arrays, full write barriers and commit probes
stay on the fallback path.

The AI-authored write and transfer paths also query the linked runtime's
barrier policy. If the runtime requires a barrier on every immediate store,
the ordinary executor for the selected writer or transfer returns to the
VM before dispatch. This preserves the barrier count even when the AOT
compiler and runtime used different flags.

After a clean native build on Apple Silicon with Apple Clang and Python 3:

```sh
make NATIVE_EXECUTORS=1 test-wpo-length-write test-install-aot
make NATIVE_EXECUTORS=1 bench-wpo-array-write ARGS="--out ../write-run"
python3 -B bench/wpo_array_write.py --verify ../write-run --csv ../write.csv
```

`test-wpo-length-write` includes `make NATIVE_EXECUTORS=1 test-wpo-array-barrier`.
That test also runs on x86-64 and AArch64 Linux with a C99 compiler and
Python 3. It links one generated object against the normal library and
a separately compiled full-barrier runtime, then checks both against VM
barrier counts for the same inputs.

The application comparison uses the unchanged Fannkuch program. The
two WPO arms differ only in the write switch. A separate instrumented
build reports committed calls as `wpo-unboxed write=N`.

With all five switches enabled, `BENDER_WPO_UNBOXED_LENGTH_I32=1`
selects an AI-authored signed 32-bit variant for additive write loops.
The compiler checks SSA operands, copies and phis before assigning
integer storage. Multiplication and division retain the binary64 helper.
`kind=length-loop-storage` reports conditional eligibility as `storage=i32`
or a fallback to `storage=binary64`. The new switch defaults off.

The helper checks numeric arguments and array reads using the bits of
each binary64 value. It refuses negative zero, nonintegers and values
outside the signed range. Addition and subtraction check overflow.
Under the required round-to-nearest mode, exact cancellation produces
positive zero. The helper records only changed elements in private
integer storage. Reads of those indices through any alias of the
destination see the pending writes. The final poll reservation precedes
publication. A refusal leaves the VM arguments and original call PC intact.

On Apple Silicon with Apple Clang and Python 3, after `make clean` and
`make NATIVE_EXECUTORS=1 all`, run:

```sh
make NATIVE_EXECUTORS=1 bench-wpo-array-write ARGS="--i32 --out ../i32-run"
python3 -B bench/wpo_array_write.py --i32 --verify ../i32-run --csv ../i32.csv
```

This compares ordinary WPO, binary64 writes, signed writes and C.
For the signed Fannkuch arm the separate probe must report matching
positive `wpo-unboxed i32=N` and `wpo-unboxed write=N` counts.
`test-wpo-length-write` exercises both variants and original-PC replay.

`BENDER_WPO_UNBOXED_LENGTH=1` extends `BENDER_WPO_UNBOXED` to selected
calls that pass ordinary arrays and numbers to a straight-line function.
The AI-authored pass derives input guards from the original `LEN` reads.
Slot SSA checks every use under those guards. On each call the helper reads
the current count, including after another fiber resized the array. It can
also evaluate numeric `+`, `-`, `*` and `/` in bytecode order. A refusal
restores any speculative floating-point status and leaves the call and its
arguments for the VM. The switch defaults off and `--no-wpo` clears it.

The helper accepts one to four fixed arguments, at most 48 slots and 48
instructions, and no constant pool, captures or nested calls. It requires
an eligible boxed caller, a matching live executor descriptor and a
supported 64-bit NaN-boxed build. A receiver guard supplies no exact size
or alias guarantee. The unguarded diagnostics still report unknown inputs.
The straight-line helper cannot handle the loops in Fannkuch's
`count-flips`. On Apple Silicon with Apple
Clang and Python 3, run `make clean`, `make -j6 NATIVE_EXECUTORS=1 all`,
then `make NATIVE_EXECUTORS=1 test-wpo-unboxed-length test-install-aot`.
To exercise the return-only GC hook, use `make NATIVE_EXECUTORS=1 test-native-return-gc`.
With SBCL and Chez Scheme available, measure in a clean checkout:

```sh
make NATIVE_EXECUTORS=1 bench-wpo-array-length ARGS="--out ../length-run"
python3 -B bench/wpo_array_length.py --verify ../length-run --csv ../length.csv
make NATIVE_EXECUTORS=1 bench-wpo-array-length ARGS="--loops --out ../loop-run"
python3 -B bench/wpo_array_length.py --loops --verify ../loop-run --csv ../loop.csv
```

The AI-authored driver isolates three calls per iteration in a boxed caller,
disabling other loop and private call paths in every Bender arm.
It checks both array sizes, mutation and the checksum independently. The
probe uses the same generated C as the timed image. It must confirm at
least 594,000 guarded hits out of 600,000 warmup and measured calls.
The `--loops` workload uses a sum, dot product and scaled sum with
explicit indexed reads. Its WPO control enables the forward CFG helper,
and the verifier checks for linked calls and backward branches in all
three loop helpers. These controls are separate from application scores.

`make NATIVE_EXECUTORS=1 test-wpo-length-coverage ARGS="--out ../length-sites"`
emits C for four positive controls, the nine Game programs and five
extended programs. It compares WPO, straight-line helpers, branch
helpers, read-only loops and loops with writes. Use a fresh output directory. `emission.json` also
records conditional storage decisions and whether the note limit was hit.
These decisions describe the bodies even if no suitable caller exists.
This census records emission;
`test-wpo-unboxed-length` separately runs the linked controls and
checks call retirement, stack state, GC, poll debit and FP rollback
before replay. `make NATIVE_EXECUTORS=1 test-wpo-physical-rosetta`
also runs the call-state check with an x86-64 runtime on Apple Silicon.

The optional [loop-array passes](wpo-spec-progress.md#scheduler-checks-in-call-free-array-loops)
require `BENDER_WPO_LOOP_ARRAY=1`. `BENDER_WPO_LOOP_FINITE_INDEX=1`
requests a proof that each possible index fits the selected array.
`BENDER_WPO_LOOP_INDEX_REUSE=1` separately reuses a computed index
within a basic block. Both default off. `--no-wpo` disables them.

`BENDER_WPO_PAIR_JOINS=1` separately enables [scalar replacement of
joined pairs](wpo-spec-progress.md#scalar-fields-at-branch-joins) in the
semantic optimizer and guarded machine C entry for standalone numeric
diamonds. The switch defaults off. `--no-wpo` clears it. Production
application builds retain their current bytecode owners. With
`BENDER_WPO_AOT_MACHINE=1` as well, an already selected leaf executor
can try the guarded body at PC 0. The normal eligibility and profile
thresholds still apply.

`BENDER_WPO_PAIR_COUNT=1` and `BENDER_WPO_AOT_MACHINE=1` opt into an
AI-authored experiment for straight-line functions that take the length
of a local two-field tuple. Both fields must pass exact signed 32-bit
integer guards. A hit skips the tuple allocation and returns its length,
a projected field or the sum of a field and the length. Other inputs
resume the original bytecode at entry. `--no-wpo` clears the switch.
On Apple Silicon with Apple Clang and Python 3, run `make clean` followed
by `make NATIVE_EXECUTORS=1 test-wpo-pair-count` for the linked differential.
With SBCL and Chez Scheme (`chez` or `CHEZ_BIN`) also installed, run
`make NATIVE_EXECUTORS=1 bench-wpo-pair-count ARGS="--out ../pair-count-run"`
in a clean checkout with a fresh output directory. This controlled
comparison times 100,000 iterations after an identical warmup. Each
iteration calls three functions. It records 12 balanced blocks for
Native, WPO with pair counts off and on, C, SBCL and Chez. Bender's
leaf threshold is zero in all three configurations. Timings exclude
startup, compilation and the separate retirement probe. A hit omits
one allocation and can change subsequent collection or finalizer timing.
The comparison is separate from the application scores.

Keep the full output directory. From the same clean checkout, use
Python 3.9+ to verify the saved compiler invocations, linked bodies,
generated C, census, launch order and summaries before exporting:

```sh
make test-wpo-pair-report
python3 -B bench/wpo_pair_report.py ../pair-count-run ../pair-count.csv \
    --revision "$(git rev-parse HEAD)" --runtime-dir build --compiler-file "$(command -v clang)"
```

If `CC` was set, pass its executable to `--compiler-file`. For archived
runs, supply the original revision and use `--source-root` to select the
matching source checkout. Omitting `--runtime-dir` or `--compiler-file`
leaves that external input's digest unchecked. The offline verifier
reads the retained disassembly and never executes a captured program.

`BENDER_WPO_ARRAY_REUSE=1` selects an AI-authored experiment for ordinary
arrays. A repeated numeric read can use the original tagged value across
stores in the same basic block when the receiver and index are stable.
The guard checks that the entire source range is disjoint from
each intervening store destination, including distinct headers with
overlapping storage. A failed guard reloads the element. Index checks,
poll charges, recovery and writes stay in their original order. The
pass is off by default and `--no-wpo` clears it.

On Apple Silicon with Apple Clang and Python 3.9+, run the following
from a clean checkout with fresh output paths. The first command cleans
and rebuilds Stage 1 with native executors, runs `test-wpo-array-reuse`,
then measures eight balanced blocks on canonical N-body. Native, WPO
off and on, and C all check the reference output. The separate probe
must reuse reads at both input sizes and emit the same native C as
the timed WPO-on build. Keep the images and logs for offline export.

```sh
python3 -B test/wpo-spec-clean.py --array-reuse --measure --out ../array-reuse-run
python3 -B bench/wpo_spec_report.py --array-reuse ../array-reuse-run ../array-reuse.csv
```

#### Checking array overlap at loop entry

With reuse enabled, `BENDER_WPO_ARRAY_REUSE_ENTRY=1` checks distinct
range pairs once at entry. On failure it selects the checked loop before
reserving polls or publishing slots. In the comparison below, `wpo`
disables reuse, `off` checks individual reads, and `on` checks at entry.
Both reuse builds require matching generated C and positive probe counts
at both sizes. Use the same prerequisites and fresh paths as above.

```sh
python3 -B test/wpo-spec-clean.py --array-reuse-entry --measure --out ../array-entry-run
python3 -B bench/wpo_spec_report.py --array-reuse-entry ../array-entry-run ../array-entry.csv
```

The [AI-run N-body comparison](../benchmark-archive.md#reusing-ordinary-array-reads)
at `51eb08990` lost all eight pairs. Both alias guards and the original
reload path remain necessary for this experiment. The verified archive
`Benchmark-results/bender-array-reuse-51eb08990.zip` retains the images,
generated sources, probe logs, disassembly and timings (SHA-256
`79a8760f47aefbf74ede7f4dc64229bbb08d23a0946f2c236118e5c1e70e3e05`).
Use its `run` directory as the export input after extracting it.

The separate `BENDER_WPO_S32_FLOW=1` experiment keeps a checked signed
vector load available as an integer through compatible arithmetic, indexing
and stores. It works with inferred, hinted and Spec-selected vectors.
It defaults off even in production. `--no-wpo` switches it off.

The AI-authored `BENDER_WPO_ARRAY_INDUCTION=1` experiment applies the
endpoint proof to ordinary arrays. A strict comparison and the update on
every path to the latch must prove which keys are safe. It checks each
invariant receiver's length separately, including the upper endpoint for
reads of `i + 1` or a descending `j`. Integer copies supply the indices.
The original doubles remain available for comparisons and VM recovery.
Aliased accesses still reload elements, and stores that require a barrier
still use the runtime helper. Inner loops check their bounds again on
each new invocation. This pass defaults off and `--no-wpo` clears it.

To run the linked comparison with Apple Clang and Python 3 on macOS arm64,
use a clean disposable checkout. The driver cleans before rebuilding.
The canonical Fannkuch port runs unchanged in all three Bender builds.
The CSV preserves Native, WPO off/on for this pass, and C in launch order.

```sh
python3 -B test/wpo-spec-clean.py --array-induction --measure --out ../array-run
python3 -B bench/wpo_spec_report.py --array-induction ../array-run ../array.csv
```

The C fixture compares the VM and linked frames with normal and forced
array barriers. For a separate run with commit probes in both the
runtime and the linked frame comparison:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 NATIVE_COMMIT_PROBE=1 all
make NATIVE_EXECUTORS=1 NATIVE_COMMIT_PROBE=1 test-wpo-array-induction
```

Four further independent, default-off experiments use `--wpo`:

* `BENDER_WPO_F64_FLOW=1` permits direct scalar double reads only for
  invariant, guarded, owning vectors without foreign NaN payloads. Existing
  range and bounds checks precede this decision. Borrowed storage takes
  the checked path.
* `BENDER_WPO_VECTOR_INDEX=1` uses a proven integer or a previously
  checked index in scalar float and double vector loops. A repeated
  access skips its bounds check only if every incoming path has checked
  the same receiver and unchanged key. The original numeric slot retains
  its bits, including negative zero. Loop headers and reentry start fresh.
* `BENDER_WPO_VECTOR_VARIANTS=1` adds two alternate layouts when a strip
  expects a float or double vector. An ordinary array or the other floating
  layout can then use a separately checked loop. The experiment covers up to
  two short, call-free loops per function, each with one invariant receiver.
  It skips machine-strip lowering. Dispatch happens before entry; a cold
  exit resumes the original operation without trying another layout.
* `BENDER_WPO_TABLE_REUSE=1` can reuse a string-key lookup for the next
  matching store in a boxed loop or light frame. Both operand slots must
  survive a region without calls, mutation or polls. The store keeps both
  GC barriers and exits before mutation if collection is due. A resumed
  entry starts with no borrowed bucket.

See the [balanced controls](../benchmark-archive.md#guarded-vector-reads-and-table-updates)
for the application costs and check-size execution counts.

To qualify the index pass on macOS ARM64 with Apple Clang and Python 3,
run `make clean`, `make -j6 NATIVE_EXECUTORS=1 all`, then
`make NATIVE_EXECUTORS=1 test-wpo-vector-index test-install-aot`.
The linked check compares FP flags, vector contents, frame slots and poll
budgets against the VM. The install check builds outside the checkout.
To isolate index lowering on the unhinted typed N-body variant, run
`python3 -B test/wpo-spec-clean.py --indices --measure --out ../index-run`
in a clean checkout with a new output directory. Both typed arms enable
double-vector flow and the usual WPO passes. Compare against ordinary
arrays and C in the same balanced blocks. The strip probe counts entries;
it does not establish that any particular removed check was hot.
On the same host, `make NATIVE_EXECUTORS=1 test-wpo-vector-variants`
checks the three bodies, cold exits and the public opt-out. Run
`python3 -B test/wpo-spec-clean.py --variants --measure --out ../variant-run`
to compare whole-process timings with the Spec pass active in both arms.

`BENDER_WPO_BUDGET` overrides the scalar selection budget within planner
limits. The internal `BENDER_WPO_PGO` switch also enables the budget
planner. It remains on with `--no-pgo` when WPO is active; the planner
gets an empty observation set. Counts rank candidates. They cannot
establish type, alias, escape, call-target or bounds proofs.

### Legacy AOT and explicit profiling

Keep `--aot` for existing scripts and advanced controls. It has a separate
grammar. **`build --release` and `--aot --native --release` differ.**
The former is the standard build profile; the latter requires compatible,
verified, replayable PGO evidence and strips automatic profiling and
native telemetry from the final image.

```sh
bender --aot app.ben -o app-vm
bender --aot app.ben --native --no-auto-pgo -o app
bender --aot app.ben --native -c -o app
bender --aot app.ben --native -S
```

`-c` emits C without linking; `-S` prints generated C. `-E` explicitly
builds and runs. `--jit=auto` selects the runtime default; the legacy
interface also accepts target-specific JIT selections. Use `--include`,
`--externs`, `-x` and `--ldflags` for extra compilation inputs. Keep
`--closed-world` explicit: its restricted standalone-module contract
cannot be inferred from the production profile.

The following advanced commands can execute an application or replay
recorded inputs. Use only with a trusted, repeatable workload in a safe
environment. Replaying database writes or external requests can duplicate
side effects.

```sh
bender --aot app.ben --native --pgo "workload.ben" -o app
bender --aot app.ben --native --pgo-auto -o app
bender --aot app.ben --native --release -o app
```

`--pgo` supplies application arguments; `--pgo-stdin FILE` can provide
input. `--pgo-auto` merges and checks previously collected workloads.
Ordinary source runs do not request development profiling. A diagnostic
profile is distinct from evidence accepted for replay. Reject stale or
incompatible evidence. The proposed `bender profile …` shorthand is
still a design idea.

### Incremental and parallel builds

```sh
BENDER_WPO_INCREMENTAL=1 bender build app.ben
BENDER_AOT_PARTITIONS=4 BENDER_AOT_JOBS=4 bender build app.ben
BENDER_WPO_TIMINGS="$PWD/stages.tsv" bender build app.ben --production
```

Use a trusted private cache. Only reuse artifacts whose inputs, options,
dependencies and toolchain identities still match. Native object and link
reuse have narrower host support than source analysis. Independent C
translation units retain shared runtime state and descriptor identity.
See [parallel compilation](wpo-parallelization.md) for scheduling and
verification. Job counts and partition counts control different work.

## Recommended architecture and eventual defaults

**Target design, subject to qualification.** Keep profiles as policy over
one compiler pipeline. Avoid maintaining three optimizers. Keep individual
switches for diagnosis, comparison and rollback.

```text
  Source + imports + explicit build profile
                    |
         Parse and expand macros once
                    |
          +---------+-------------------+
          |                             |
  Executable bytecode           Early semantic SSA
  and recovery state           Any -> inferred facts
          |                             |
          |                  Whole-program analysis
          |                  effects, escapes, aliases
          |                             |
          |    compatible profiles ---> Rank proven candidates
          |                             |
          |                 Shared specialization plans
          |                   /         |          \
          |             VM lowering   Native C    Live JIT
          |                   \         |          /
          +------------> Shared guards and recovery
                                      |
                              VM, fibers and GC
```

Dynamic source does not require static annotations. For `(fn [x] (* x x))`,
the parameter can begin as `Any`. Proven numeric callers can refine its
semantic fact to `Number`. A backend can select guarded `double` arithmetic
and preserve the generic version. Semantic type, representation and proof
provenance remain separate. Current early SSA capture, lowering and static
or live consumers cover bounded subsets. General cloning, explicit
representation-specific SSA throughout the compiler and language-neutral
frontends remain future work.

| Eventual policy | Development | Release (default) | Production |
|---|---|---|---|
| Bytecode, VM fallback, GC and strict semantics | Always | Always | Always |
| Automatic JIT on supported hosts | On | On | On |
| Native AOT | Optional | On | On |
| Whole-program analysis and typed SSA | Limited | On | On |
| Type inference | Basic | Full | Full |
| Constant folding | On | On | On |
| Dead-code elimination | Basic | On | On |
| Specialization and inlining | Limited | Bounded | Larger budgets |
| Escape analysis and scalar replacement | Off | On | On |
| Numeric unboxing | Limited | On | On |
| Proven bounds-check elimination | Off | On | On |
| Incremental reuse and parallel compilation | Where applicable | On | On |
| Compatible profile reuse | Off | On | On |
| Profile-guided specialization budget | None | Moderate | Large |
| Debug information | Full | Standard | Configurable |

Promote a pass only after differential testing, exact recovery checks,
GC and fiber verification, reproducible runtime gains and acceptable
build latency, memory and binary size. Preserve explicit opt-outs.
Never silently enable fast math, unchecked access, closed-world assumptions
or training runs. Keep profile diagnostics opt-in. Defer automatic
parallelism and cache reuse on unsupported hosts.

## Compiler self-specialization

```text
 C sources ----> host C compiler ----> bootstrap interpreter
                                               |
 boot.ben + core library ----------------------+
                                               v
                                 serialized core in bender.c
                                               |
                                      compile and link
                                               v
                                   build/bender (Stage 1)
                                               |
                             tools/native-tvec-cfg.ben
                                  /                     \
                   isolate intersect-indexed      analyze original module
                   restore bytecode via unit      emit native.c + descriptor
                              |                            |
                           kernel.a                     kernel.c
                              +-------------+--------------+
                                            |
                              link shell and one VM/runtime
                                            v
                                build/bender-stage2 (Stage 2)
```

The parser, bytecode compiler, early SSA capture, VM and GC are in C.
The driver and much of the optimizer, including call graph construction,
inference, SSA passes and native C emission, are written in Bender.
The bootstrap interpreter embeds the core environment. Stage 1 builds
without a preinstalled Bender or Stage 2.

Stage 2 is experimental and opt-in. It currently bundles one dominator-set intersection helper. The
static archive contains its initializer image and factory. The linked
executor comes from the native code generator. At startup the host
checks ABI, fixed arity, captures and bytecode identity before attaching
the descriptor. When the tools load, the live function must independently
match. Refusal leaves VM execution available. The remaining tool sources
are still needed. A future Stage 3 could rebuild the compiler with Stage 2
and compare normalized outputs for convergence.

```sh
make all
make wpo-stage2
make test-wpo-stage2
mkdir -p build/stage2-analysis
BENDER_STAGE2_TRACE=1 BENDER_NATIVE_TVEC=1 BENDER_NATIVE_TVEC_REGION=1 \
  build/bender-stage2 tools/callgraph.ben test/fixtures/wpo-stage2.ben \
  --emit-native-lib build/stage2-analysis
```

`restored` and `live` report attachments. `entries` and `ops` demonstrate
execution. `BENDER_STAGE2_DISABLE=1` disables compiler attachment without
changing application WPO policy. The initial macOS ARM64 fixture recorded
2,772 entries and 21,096 operations. An earlier local build measured
2,747,896 bytes for Stage 1 and 5,649,208 for Stage 2. The runtime objects
differ; the size delta cannot be attributed solely to the helper. Measure
again after rebuilding. Counters do not demonstrate a speedup.

### Compilation units and libraries

An explicit manifest names units, source paths, ordered exports and
`[unit export local-alias]` imports. A selected `:entry [unit export]`
receives arguments without the executable name. Omitting it produces a
factory without `main`. A VM-owned instance initializes reachable
dependencies once in import order and remembers initialization failures.

```sh
build/bender tools/wpo/unit-build.ben test/fixtures/wpo-units/manifest.ben build/demo.c
build/bender tools/wpo/unit-static.ben test/fixtures/wpo-units/library.ben demo build/demo.a build
build/bender tools/wpo/unit-library.ben test/fixtures/wpo-units/manifest.ben demo build/demo-api build
```

The shared-library command needs a new output directory. Its generated
C/C++ header uses boxed Bender values, versioned handles and an exact
build-config check. The host supplies the VM, closes handles before teardown
and keeps loaded code available for its lifetime. Stage 2 uses the static
archive path. See the [integration ledger](wpo-progress.md) for supported
forms, platform limits and qualification evidence.

## Reproduction and measurement

From the checkout root on a supported native-executor host with the C
toolchain and Python 3.9+, run:

```sh
make test-build-profiles
make test-wpo-units test-wpo-static test-wpo-shared
make test-wpo-stage2
make test-full-bench test-ruby-native-panel
build/bender test/suite-bender-doc.ben
```

The library checks also need C++11, an archiver and symbol inspection
tools. The build profile tests exercise real executables and compare
generated bounds guards with WPO enabled and disabled.

| Measurement | Command |
|---|---|
| Daily inventory, no execution | `make bench ARGS="--list"` |
| Daily comparison | `make bench` |
| Daily experimental passes | `make bench ARGS="--wpo"` |
| Repeat only Bender Native | `make bench ARGS="--wpo --arms bender-aot-native"` |
| Full inventory | `make bench ARGS="--deep --list"` |
| Full default or experimental run | `make bench ARGS="--deep"` or `make bench ARGS="--deep --wpo"` |
| Compiler bootstrap and compile-time comparison | `python3 -B bench/wpo_stage2.py --out FRESH_DIR` |

Daily runs request three blocks across eight warm workloads for Bender
Native, C, Rust, Julia, Go, SBCL, Chez Scheme, Zig and LuaJIT. Deep runs request five
blocks across the 80-case, 25-mode catalog. Keep unavailable cells visible
and unscored. Natalie and ClojureNative share the ordinary language tables.
Use `--blocks 1` for a quick check only. Use five accepted samples for the
paired WPO comparison and review flagged blocks before reporting results.

The catalog runner's `--wpo` requests the historical seven passes
(excluding `SPEC`, `GUARDED_CALLS` and `CALL_ABI`) and verifies a
bounds fixture. It deliberately excludes cached ranking and training.
`bender build --production` also enables the budget planner and permits
compatible ranking evidence. Record which path was measured. Compare
default and WPO-enabled builds of the same revision to isolate pass effects.
The pinned `db4b19936` versus `24d35b3f5` comparison measures changes
between compiler revisions under their default settings.

The runner batches independent program builds and trials across up to four
workers by default. Each WPO analysis uses its own Bender process and a
complete input graph. `--jobs` governs benchmark workers; `BENDER_AOT_JOBS`
governs C compilation inside a build. Avoid multiplying both budgets.
The comparison script flags concurrent results for review.

Run qualification panels with `--jobs 1` on an idle machine. Report application runtime
separately from analysis time, end-to-end compilation, bootstrap overhead,
peak RSS and compiler binary size. See the [runner guide](../../bench/README.md)
and [early SSA contract](wpo-early-capture.md). The [original proposal](wpo-plan.md),
[progressive SSA recommendation](wpo-progressive-typed-ssa.md) and
[deferred expansions](wpo-future-expansions.md) remain separate archives.
