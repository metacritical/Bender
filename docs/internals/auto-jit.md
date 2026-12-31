# Automatic specialization in desktop images

For a side-by-side guide, including the two different Clang dylib paths, see
[Bender’s JIT backends](../jit.md).

**Policy:** AOT first. On supported desktop builds the launcher enables a
small JIT for hot arithmetic functions that still run in the VM. No Clang,
Python, SDK, compiler service, or on-disk native cache is needed on the end
user's machine. This AI-authored initial tier is distinct from the experimental
[`bender-jit` Clang launcher](../../tools/desktop-jit/README.md).

```
bender app.ben
bender --aot app.ben --native --jit=auto -o app
bender --aot app.ben --native --pgo "training-args" --no-jit -o app
```

## Choosing a backend at build time

| AOT option | How residual code is compiled | Runtime dependency |
|---|---|---|
| `--jit=auto` (default), `--jit=arm64`, `--jit=x86_64`, `--jit=x86` | Emit instructions directly for the target ABI. Explicit selectors require a compatible launcher target and a direct-JIT-capable linked runtime. | None |
| `--jit=tinycc --jit-tcc-lib /absolute/path/libtcc.a` | Emit a small freestanding C unit and compile/relocate it in-process with `libtcc`. | None external; the archive is linked into the app |
| `--jit=clang` | Emit the same C unit, launch `/usr/bin/clang`, build a temporary dylib, then load it in the app. | Apple Clang and a usable Xcode toolchain |
| `--no-jit` | No runtime compiler and no Bender executable-memory FFI. | None |

The backends share the same bounded leaf proof and runtime guards.
Direct backends also admit signed byte immediates. TinyCC and Clang
remain arm64 macOS options and use a small array of doubles across the generated
code boundary, not VM pointers. These are not general loop compilers. The
separate `bender-jit` Clang harness still covers a broader numeric subset
including bounded reductions. None of these selectors rewrites code already
compiled by AOT. `BENDER_JIT=off` disables the selected tier for an individual
execution; it does not let an environment variable replace the selected backend.
An explicit direct launcher fails to link against a runtime compiled without the
direct tier. If the linked runtime refuses its VM binding at startup, the launcher
reports an error before running the app. Auto still falls back to the VM.

The VM entry paths and binding symbol share the admission checks in
`bender.h`. A runtime built with `NATIVE_COMMIT_PROBE=1` must observe
the original PCs; it therefore also refuses direct binding. Run the
AI-authored linked-policy regression with
`python3 -I test/auto-jit-policy.py --linked-only` on a supported desktop target.
It uses the host C compiler (`CC`, default `cc`) and does not need a Bender build.
The same regression runs as part of `make test-direct-jit`.

This archive supplies the in-memory leaf compiler. The separate
[application link experiment](../building.md#experimental-libtcc-builds)
used libtcc's file-output API before launch. Selecting a JIT does not
change the executable linker.

Build the tested static TinyCC version with:

```sh
sh tools/build-jit-tinycc.sh build/jit-tinycc
build/bender --aot app.ben --native --jit=tinycc \
    --jit-tcc-lib "$PWD/build/jit-tinycc/src/libtcc.a" -o app
python3 -I test/jit-backends.py --tinycc build/jit-tinycc/src/libtcc.a
```

Use the pinned Darwin build, not a `libtcc` with a different relocation ABI
or a configuration that makes generated text writable and executable at the
same time. The compiler receives only instructions lowered from verified
bytecode, never arbitrary user-supplied C. Clang launches synchronously on
the publishing thread, with a deadline and a private scratch directory; it
does not persist dylibs after loading them. Platform or compiler refusal
falls back to the VM. ORC is separate research, not a selector on `master`.
The [backend comparison](../../bench/micro/desktop-jit/backend-screen.md)
shows why direct ARM64 remains the default.

## Execution contract

`--jit=auto` is the AOT default, also for plain and PGO-optimized images.
`--no-jit` omits the emitter from the generated C, forbids runtime executable
memory process-wide before VM initialization, and sets the VM's irreversible
FFI-JIT sandbox bit before guest code runs. New language threads inherit it.
The flag preserves bytecode `eval`, non-code-generating FFI and offline PGO.
`bender --no-jit app.ben` applies the policy to a source run. `BENDER_JIT=off`
temporarily disables the *automatic tier*, useful for same-executable timing;
it is not the hard build flag. For a Make distribution without executable-memory
FFI implementations either, use `make NO_JIT=1`. The patched AOT header carries
that setting forward. Target macros exclude the emitter and the built-in
executable-memory primitives on iOS and Switch. This does not constrain
arbitrary third-party native code or imply platform certification.

**What is observed, proved, and guarded.** An ordinary Bender-to-Bender call or
tail call first sets up its real frame, completes the existing collection gate
and checks for an AOT descriptor. If there is none, the launcher can consider
a closed, fixed-arity leaf with up to 32 slots on direct ARM64 and SysV
x86-64 (eight on IA-32 and the experimental C backends), 8–32
add/subtract/multiply instructions, and a return. No bytecode is patched. The encoder checks all
operands and proves initialization from arguments and prior writes. Live
argument guards establish finite numbers of magnitude at most 256; a separate
bound propagated through **every** arithmetic instruction proves no intermediate
can overflow. A shape that cannot be proved stays in the VM. A four-operation
experiment lost to its dispatch costs, hence the minimum length.

After 256 qualifying entries of a shape on a runtime thread, the selected
backend compiles a bounded straight-line block. The direct backend writes a
page of target instructions, seals it read/execute, and never makes it writable
again. Failure to compile, map, or protect a block stops new compilations;
process policy is not relaxed. At most eight code units live until process
exit **across all workers combined**. Sampling is thread-local.
A publisher claims one slot, seals the page, and then publishes the immutable
plan with release/acquire synchronization. Other VMs check their own bytecode,
frame and live arguments. A caller encountering an unfinished publication
keeps interpreting. Code and cache keys contain no GC pointers. No native
descriptor is installed on a shared function definition.
Each entry rechecks words, frame layout, input guards and FP mode. A failed
guard has **no effects**: execute the original PC. A successful block writes
all changed slots back to the current VM frame, then executes the original VM
`RETURN`. No original call, backedge poll, allocation, barrier, or GC point
occurs within an admitted block. Captures, branches, calls, breakpoints,
active full profiling, non-default FP modes, and sandboxed VMs use the existing paths.

**What the older FFI path does.** `unsafe/jitfn` takes bytes supplied by its
caller; `unsafe/exec-alloc` / `unsafe/exec-protect` provide a lower-level
mapping interface. None profiles a function, selects instructions, or connects
code to a Bender frame. The automatic compiler and the FFI now share the
executable-memory policy and the transition from writable to executable memory,
including instruction-cache synchronization. Only the compiler can publish a
verified automatic leaf. `BENDER_JIT=off` disables automatic compilation
without revoking explicit FFI permissions; `--no-jit` denies both.
Tests exercise `thread/new`, `ev/thread`, warm pool workers, and process lanes
in separate enabled and hard-off processes.

**PGO is evidence, not authority.** Cached profiles still guide offline AOT;
the full training collector still sees the original operations. The live
tier uses its own bounded counters on ordinary execution. Neither a type
hint nor 99.9% monomorphism proves the next argument, proves non-escape, or
removes a required write barrier. Bender's ordinary numbers are binary64;
register specialization does not mean promoting arbitrary numbers to int64
or replacing the tracing GC with reference counting. Replacing an already
installed AOT body, inlining dynamic calls, and deoptimizing a running loop
would require additional identity/invalidation and frame-materialization
proofs. Neither cold-start cost nor a fixed percentage of JIT speed on a
different device is guaranteed.

**AI-authored direct encoder qualification.** `make -j4 NATIVE_EXECUTORS=1 test-direct-jit`
uses a matching host C compiler, Python 3, `nm` and a JIT-enabled desktop
build. It checks whole frames and floating-point status, concurrent
publication, CLI/plain/native/PGO, explicit ABI selection and hard-off images.
The target compiler must also be the compiler selected by `CC` for AOT.
The SysV x86-64 path uses XMM8 for a destructive RHS alias. IA-32 uses
cdecl, SSE2 and two temporaries plus an XMM2 boxing bias. The guard rejects
tags before subtracting the high-word bias. The encoder unboxes both
operands with integer subtraction and reboxes every result before storing;
`FLT_EVAL_METHOD` must be zero, excluding mixed or extended evaluation.
The i386 ABI can still pass double returns through ST(0), where loading a
subnormal sets the x87 denormal sticky bit even with the trap masked. The
guard checks the x87 control word and admits only live-ins that are multiples
of `2^-8` (including both zero signs). The existing exponent bound then
keeps every nonzero intermediate at least `2^-1016`. Other IA-32 inputs,
including ordinary fractional values off that grid, run in the VM.
The loop test checks refusal of a preboxed subnormal with traps masked and
refusal of normal inputs with only the x87 denormal trap unmasked. Both x86
paths require normal MXCSR controls; sticky flags may be set. ARM64 uses
D16 for exact integer conversion.

### Linear scan in direct arithmetic regions

The AI-authored `bender-jit-scan.h` adapts the user's linear-scan example.
Each assignment creates a new virtual value. Reads at `2*k` precede the
write at `2*k+1`, including subtraction with an aliased right operand.
Every final dirty value stays live through VM frame publication. Linear
scan keeps active intervals ordered by end, spilling the farthest end
when necessary. The emitter rewrites only after all evictions are known.
Unmodified inputs can reload from the VM frame. Spilled results use
eight-byte native stack slots with aligned stack adjustment and restoration.

ARM64 reserves X0 for the frame, W9/D16 for constants and D30/D31 for
reloads. The pool excludes D8–D15. SysV x86-64 reserves RDI for the frame,
EAX and XMM8 for constants or alias protection, and XMM14/XMM15 for reloads.
Both pools contain only caller-saved registers. No managed pointer lives
in the spill area. The same rules cover arithmetic prefixes entered after
a VM backedge poll. These regions end before control transfers; counted
and branching loops use the separate allocation rules below.
The portable C backend still uses the host compiler's register allocator.

On macOS with Clang, run `make test-jit-scan-arm64` or
`make test-jit-scan-x86_64` for the corresponding architecture. The latter
requires Rosetta on Apple Silicon. Each checks the three-register example,
high-slot guards, spills and 1,024 randomized whole-frame comparisons.
Run `make -j4 test-direct-jit` for the host launcher and publication tests.

`make test-direct-jit-i386` needs a host C compiler, Python 3 and the
`unicorn==2.1.4` Python package. It exercises the production IA-32 encoder
under 32-bit emulation for all 256 signed byte values, checking boxed slot bits,
stack balance, callee-saved registers and surrounding memory. It does not
test a 32-bit runtime, compiler installation, OS page protection or speed.
The earlier raw-double test at `4d680db13` missed the NANBOX_32 bias.
The boxed oracle fails that revision. The host driver also checks guard
decisions on tags, both zero signs, the `2^-8` grid, the magnitude boundary
and nonfinite inputs.
Native Linux i386 qualification requires a matching SSE2 compiler and C
library (e.g. a compiler wrapper supplying `-m32 -msse2 -mfpmath=sse`).

**AI-authored Linux i386 runtime qualification.** Run
`make test-direct-jit-linux-i386` with Docker, a locally available Debian
trixie `ruby:3.4` image, and network access to Debian's signed package
repositories. The disposable container builds the full amalgamation and
CLI with GCC's i686 cross-compiler and SSE2 scalar math, then runs the
ELF32 CLI with `qemu-i386 -L /usr/i686-linux-gnu`. It compares the leaf
fixture's output with `--no-jit`, requires actual `backend=x86` entries
and guard misses, and checks the whole-frame and running-loop oracles.
The IA-32 frame oracle reads the six sticky bits in x87 status and MXCSR
separately, since glibc `FE_ALL_EXCEPT` omits the denormal operand bit.
It also checks that a warmed leaf refuses both a subnormal live-in and
normal live-ins that would produce and consume an exact subnormal. Refusal
must preserve the entire frame and both clear and pre-seeded sticky status.
It requires admission with `-mfpmath=sse` and refusal with
`-mfpmath=sse+387`, checking the compiler's evaluation method in both
arms so the negative control cannot silently turn into SSE. The AI-authored
ELF32 link check also pairs the SSE launcher with both runtime objects:
explicit direct selection must bind against SSE and fail to link against
the mixed-mode runtime, while auto may fall back to the VM. The same
target runs `--aot -c` under the ELF32 CLI and cross-links the resulting
launchers to that build's runtime. Explicit x86 and auto must execute
the dynamically created leaf, honor `BENDER_JIT=off`, and agree with
the hard-off image and the VM. A generated x86-64 launcher must fail to
compile for IA-32. These are emulated correctness checks, not timings.
To run it on a separate Git
archive, pass the extracted source directory to
`sh test/direct-jit-linux-i386.sh /path/to/source`.
At `de1e600f6`, Debian GCC 14.2.0 and QEMU 10.0.13 passed all 512
whole-frame comparisons. The source fixture returned `10891264` in both
modes, with 3,841 leaf entries and two guard misses when enabled. The
normal and magnitude-crossing loop fixtures ran 3,840 and 257 native
blocks, respectively, and matched their `--no-jit` results.
The same checks passed from a clean archive of `1df51a670`, including
debugger stepping and refusal of a warm loop with the x87 denormal trap
unmasked. GCC's `-mfpmath=sse` reported `__FLT_EVAL_METHOD__=0` and
defined `BENDER_DIRECT_X86`; `-mfpmath=sse+387` reported `-1` and left
`BENDER_DIRECT_X86` undefined even though `__SSE2_MATH__` was defined.
The test uses at most two build jobs and covers source execution under
emulation. AOT images, worker publication and native performance are
outside this check.

On Apple Silicon with Rosetta, use a separate clean checkout and
`make -j4 NATIVE_EXECUTORS=1 CC="$PWD/test/cc-macos-x64.sh" test-direct-jit`
to compile the x86-64 bootstrap, runtime, launcher and AOT images. At
`5b3bc2870` both ARM64 and Rosetta x86-64 passed 512 whole-frame checks,
eight-thread publication, four worker routes and the image policy tests.
This is execution evidence, not a native Intel throughput measurement.

### AI-authored running-loop probe

`DIRECT_JIT_LOOPS=1` builds an experimental source launcher and runtime.
The additional callback is absent from ordinary builds. Even on that
build `BENDER_JIT_LOOPS=1` is required to activate it. A taken backward
branch first pays the original poll and remains responsible for scheduling.
The hook at the target can execute 16–32 arithmetic instructions, stopping
before any unsupported opcode or the latch. AOT, full profiling, stepping,
breakpoints, hard-off and sandbox policy retain priority. On each entry
the hook compares all words and the boundary, checks the slot count,
checks live input bits (finite and at most 2^32 in magnitude) and rejects
non-default FP controls. The bound propagation starts at exponent 32.
No calls, memory effects outside the frame, backward jumps or safepoints
occur in the block. A guard refusal writes nothing; success materializes
every modified slot and advances to the first unexecuted PC.

```sh
make -j4 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit test-direct-jit-loop
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-loop ARGS="--pairs 6 --out build/loop-cost-fresh"
```

The second command needs macOS `/usr/bin/time -l` and a fresh directory.
It alternates on/off within the same probe binary, including process startup,
disabling telemetry for measurement after counting real entries separately.
ARM64 results on the one-million-iteration fixture: nine arithmetic PCs
cost **+72.59%** instructions when rescanned each time, then **+15.39%**
with cold compilation split out, ready-plan lookup before scanning and
direct FP immediates. The current threshold excludes that case (−0.25%
instructions, −0.41% peak RSS). Seventeen arithmetic PCs executed 999,744
native blocks, **−14.30%** instructions, +0.14% peak RSS. Receipts:
`build/loop-cost-{1,2,3}`. These are fixture results; broader coverage,
off-build overhead and end-to-end gains remain to be measured. The probe
does not compile a whole control-flow graph or skip VM polls.

### Counted reductions on macOS ARM64

The same opt-in recognizes a head-tested counted reduction from the
original bytecode. It requires positive integral counter and bound live-ins
up to 2^20, an invariant bound, one final `+1` counter update, one sum
recurrence, and locally defined bounded terms. It can lower integer
literals, exact integer products and division with a proven positive
integer divisor, then add the term in the VM's FP order. No source name,
function call count, PGO sample, or asserted type authorizes the lowering.
The stock `pisum` inner loop qualifies at its taken backedge.

The ARM64 loop cache has 16 immutable slots shared by the counted, scalar,
and overwrite lowerings. Admission uses 256 qualifying backedges per plan.
Lookup hashes the original words from comparison through latch, then matches
every word and the frame size. Changing any word requires a separate plan;
a collision or a full cache cannot authorize changed code. Machine code runs at most 128 iterations
per entry, checking the original interrupt and quantum conditions on
every internal latch and debiting only successful latches. It publishes
every written slot, including the comparison result, before returning to
the original final or interrupting latch. The VM executes that latch and
owns suspension, debugger and AOT behavior. With full profiling active
the VM runs the original loop, so its existing per-PC edge evidence remains
available for ranking future coverage work.

The AI-authored `bender-jit-loop-homes.h` allocates numeric slots across
the backedge and scalar side exits. Each dirty slot is observable on the
latch exit, so it keeps one location for the batch. The allocator prioritizes
values read before their first write and carried into the next iteration,
then frequent reads. D0–D7 and D16–D23 hold sixteen slots. Other values
use an aligned native stack area. D24 holds constants, D29 holds spilled
results, and D30/D31 reload operands. All exits restore SP. A first-iteration
side exit skips untouched slots; later exits also publish values inherited
from the previous iteration. No spill stores a managed pointer.

`make test-direct-jit` checks 1,024 combinations of spill pressure, exit PC,
interrupt, quantum and magnitude bounds, plus a wide counted reduction.
From a fresh macOS ARM64 checkout, run
`make -j4 DIRECT_JIT_LOOPS=1 test-direct-jit-regions` for the VM comparison
and entry counters on a loop with 21 carried numbers.

In the AI-run eight-pair M2 Pro screen, the unchanged `pisum` kernel
executed 4,999,245 of 5,000,000 inner iterations natively in its first call
and returned `0x1.a513d881ef17ap+0` in both modes. Median warm time was
43.468 ms off / 5.118 ms on. Median paired process instructions fell
88.69%, with peak RSS up 0.83%. Built-in PGO observed the original latch
at PC 14 with the JIT suppressed. All 11 extended check-size outputs
matched, but none used a counted plan. These are local diagnostics of
the opt-in, with no quiet-host or whole-language claim.

```sh
make -j4 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit test-direct-jit-loop test-direct-jit-counted </dev/null
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-counted \
  ARGS='--pairs 8 --out build/counted-pi-fresh' </dev/null
```

### Scalar exits and in-range overwrites on macOS ARM64

The scalar lowering handles the immediate-bound loops in the stock micro
and Benchmarks Game Mandelbrot programs. It guards finite live-ins within
±2^32, proves the exponent bound of every intermediate, and rechecks any
carried value that can leave that input range before taking another native
iteration. It executes adds, subtracts, and multiplies individually in VM
order. An early exit publishes the comparison and returns to the original
conditional instruction. Slots written only in the preceding complete
iteration are also published when the exit is partway through the next one.

The overwrite lowering handles the five-opcode in-range literal write
loop used by `nsieve` and the zero-fill loop in the explicit matrix kernel.
The receiver is checked on each entry, along with the integral index,
positive stride, and exclusive bound. Only existing array slots or
existing owned buffer bytes are written. Neither store can grow the object
or introduce a GC reference. The guard defers to the original PUT whenever
its collection gate would fire. The unchanged pressure makes that guard
valid until the next VM poll. Both lowerings leave an interrupting or final
latch to the VM and never retain a pointer into a frame or heap object.

See [benchmark coverage](../recovery/jit-loop-coverage.md) for the census,
measurements, remaining hot PCs, and rerun commands.

With `BENDER_JIT_REPORT=1` an auto launcher prints successful compilations, native
entries, input guard misses, and platform denial at process exit. A strict
no-JIT artifact has no such reporter.

In the [same-executable screen of the initial single-owner tier](../../bench/micro/desktop-jit/auto-screen.json),
an `eval`-created 24-operation Horner leaf executed natively 1,399,745 times
in the audit. A warm 200,000-call batch went from **25.745 to 9.836 ms**
(8/8 pairs); whole-process time went from 189.0 to 74.9 ms. Startup/load/exit
was measured separately. **All eight canonical Julia-port rows passed, but
none compiled an additional eligible leaf in that native AOT image.** Do not
attribute its suite timings to runtime specialization.

For the later shared worker cache, `python3 -I test/auto-jit-policy.py`
requires actual **worker** entries on each route and checks both legacy FFI
mapping routes in enabled mode and their refusals in hard-off mode. An
eight-thread publication stress also passed with one shared plan under
ThreadSanitizer (the test and generated-code publisher are instrumented;
this is not a claim that the entire runtime is race-free):

```sh
cc -O1 -g -std=c99 -fsanitize=thread -Isrc/include -Isrc/conf \
  test/c/test-auto-jit-race.c build/libbender.a -o build/test-auto-jit-race
build/test-auto-jit-race
```
