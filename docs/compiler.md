# From Bender to C

Bender's default application backend generates C. Each example shows a
Clojure-style function and its result. Select **C** in the right pane
to inspect the generated code. The [experimental ARM64 backend](#how-direct-aot-links-an-executable)
can also emit a relocatable object for selected functions.

<!-- AI-authored. Every C excerpt on this page comes from the real tool; none
     is written by hand. Source: docs/compiler/showcase.ben. Command:
       build/bender --aot docs/compiler/showcase.ben --native -S -o /tmp/showcase
     which writes /tmp/showcase.c (the AOT image) and
     /tmp/showcase-native/native.c (the generated native code). Lines marked
     `/* ... */` in the excerpts replace whole lines of that file that were left
     out for length; no line is edited. Generated on arm64 macOS. -->

For the execution model, see [Compiler and runtime architecture](architecture.md).
It traces how SSA facts reach native code, how a call resumes after a
failed guard and how to check which executor ran.

## Run a script or build an executable

<!-- AI-authored guide to the build profiles. Profile, SSA and tail-call
     updates AI-authored by OpenAI GPT-6.3 Astra. -->

`bender app.ben` compiles source to register bytecode and runs it in the
VM. The automatic JIT can compile eligible hot code on supported hosts.
Use `bender --no-jit app.ben` to run without runtime code generation.

| Command | Ahead-of-time work | At runtime |
|---|---|---|
| `bender build app.ben --dev` | Embed bytecode | VM and automatic JIT |
| `bender build app.ben` | Compile eligible code to native C | Native code, VM fallback and automatic JIT |
| `bender build app.ben --backend direct --no-jit` | Encode verified scalar regions into an ARM64 object (macOS/Linux) | Linked object bodies, C executors and VM fallback; no runtime JIT |
| `bender build app.ben --wpo` | Request experimental whole-program optimization, scalar budget 64 | Same runtime fallback rules |
| `bender build app.ben --production` | Request WPO with additional guarded passes, scalar budget 256 | Same runtime fallback rules |

`--release` explicitly selects the default build. The executable goes next
to the source without its `.ben` suffix; use `-o PATH` to choose another
location. For example, `bender build app.ben --production --no-jit -o app`
keeps native AOT and the interpreter while omitting runtime code generation.
`--no-native` selects a VM image. Combine it with `--no-jit` for a bytecode
image without either native tier. See [JIT backends](jit.md) for platform
support. A regular script named `build` takes precedence; run the command
from another directory in that case. If you define a top-level `main`,
check the [standalone argument convention](building.md#arguments-to-a-standalone-program).

`--backend c` explicitly selects the default C backend. The experimental
`--backend direct` enables WPO. For verified ARM64 regions, Bender encodes
machine instructions into `<output>-native/native-arm64.o`: Mach-O on macOS,
ELF on Linux. There is no assembler step for those bodies. The linker
combines the object with the C frame adapters and runtime. Other functions
keep their existing implementation. Both modes use the host linker and
support `--no-jit` independently.

On Linux ARM32, provide the target compiler through `CC` when
cross-compiling. Both the plain and native AOT link commands include
`-latomic` for the runtime's 64-bit counters. Install the target's
libatomic development files. No custom `--ldflags` are needed.

On Linux s390 and s390x, when the system C library lacks `ucontext`,
install the target's libucontext development package and export
`BENDER_UCONTEXT_LIBS=-lucontext` for both `make` and `bender build`.
Plain and native images place the library after the runtime archive.
The split-object driver accepts this suffix, including for PGO links.
Leave the variable unset on systems that provide these functions in libc.
<!-- Linker note AI-authored by OpenAI GPT-6.3 Astra. -->

On Windows the CLI recognizes both separators in the path to
`bender.exe`. It looks for `tools` beside a repository executable or
above `build`, and for `lib/bender/tools` above `bin` in an installed
tree. `BENDER_TOOLS` still takes precedence. Tool discovery supports
emitting C with `--aot app.ben -c -o app`; linking an image also needs
a compatible compiler, headers and runtime library. For a `build_win`
checkout use LLVM `clang` in the Visual Studio x64 developer prompt.
The driver uses the MSVC dynamic C runtime, `src/conf` and the static
`build/libbender.lib`. A MinGW checkout uses `gcc`, the `.a` archives
and the same Winsock, PSAPI and static winpthread libraries as Make.
`CC` overrides the driver name; it must accept the selected ABI's flags.
Both use the serial link path. On Windows `-o app` installs `app.exe`
and `-o app.exe` keeps that suffix. Both use the `app` PGO cache key.
PGO replays a `.pgo-tmp.exe` candidate before replacing the executable.
`(os/rename source target :replace)` allows replacing an existing file
without deleting it first. Omitting `:replace` keeps the OS defaults.
<!-- Platform notes AI-authored by OpenAI GPT-6.3 Astra. -->

`--wpo` enables experimental passes on a release build: bounds
hoisting, nested-loop scalarization, guarded direct calls, captured state,
unboxed helpers, recursion, scalar replacement,
[guarded Spec specialization](clj-spec.md#guarded-loop-specialization),
guarded call analysis and private native calls. The
[ten WPO controls](architecture.md#what-each-wpo-pass-needs) have separate
eligibility checks. `--no-wpo` disables these passes in production.
Production raises the scalar selection budget from 64 to 256 and enables
guarded numeric updates on existing string keys in plain tables, plus
checked integer loops that completely overwrite one array. To disable
them individually at build time, use `BENDER_WPO_TABLE_HIT=0` or
`BENDER_WPO_I32_WRITERS=0`, respectively. Production also enables
[shared array analysis and temporary string keys](architecture.md#what-each-wpo-pass-needs).
Set `BENDER_WPO_GLOBAL_ARRAYS=0` to disable the shared planner and guarded
byte paths or `BENDER_WPO_SLICE_HIT=0` to disable borrowing on table hits.
Production also specializes eligible numeric closures. To disable the
additional unsigned arithmetic and call passes, set `BENDER_WPO_STATE_U32=0`.

**WPO works without a training run.** By default, a WPO build can rank
candidates using the newest compatible observation for that output.
Run the executable on representative data, then rebuild with the same
output path and options. The [feedback reader](../tools/aot-wpo-feedback.ben)
checks the source, dependencies and toolchain. `WPO feedback accepted`
means it selected an observation; `wpo-profile` reports how many rows
matched definitions. A missing or stale observation leaves static
selection available. `--no-pgo` skips cached rankings and keeps the
selection budget. Individual passes can impose smaller limits.

`bender build` never launches the application to collect or replay a
workload. Compilation still runs macros. Incremental caching remains
opt-in via `BENDER_WPO_INCREMENTAL=1`; `--no-incremental` overrides it.

To use one development observation for both JIT warmup and production WPO,
opt in at both builds on macOS or Linux:

```sh
bender build app.ben --dev --shared-pgo -o app-dev
./app-dev training-input
./app-dev another-input
bender build app.ben --production --backend c --no-jit --shared-pgo -o app-prod
```

Use arguments representative of your program in place of `training-input`.
Leave `BENDER_NO_PROFILE` unset for training. A short run may finish
before the collector's minimum call count or duration is reached.
The training launch runs bytecode. On subsequent launches the direct JIT can
use the recorded call counts and numeric signatures to compile eligible hot
arithmetic leaves on their first matching call. Production uses the same
observation to rank WPO decisions; it doesn't need the cache at runtime.
`--shared-pgo` requires `--dev` or a WPO build with ranking enabled.
Rebuild the development image to train again. See [JIT warmup](jit.md#reusing-jit-warmup-observations)
and [feedback compatibility](internals/pgo-auto.md#sharing-development-observations).

### How direct AOT links an executable

`--backend direct` requires an ARM64 macOS or Linux host with native
executors, WPO and a supported Clang target. The build rejects `--dev`,
`--no-native` and `--no-wpo` with this backend. Bender can encode a
fixed-arity, call-free scalar loop with one numeric return directly into
`native-arm64.o` (Mach-O on macOS, ELF on Linux). It must verify the loop,
the original poll sites and how to restore every frame slot on interruption.
Calls, general collection updates and other unsupported work keep their
existing C or VM paths.
The compiler driver selected by `CC` (default `cc`) compiles the launcher
and generated C, then invokes the system linker with their objects,
`native-arm64.o` when present, `libbender.a` and platform libraries.
On macOS, `CC=clang` normally invokes Apple `ld` for that last step.
To select LLVM's linker per build, see [using LLD](building.md#using-llvm-lld-for-application-builds).
`--jit=tinycc` selects an in-memory runtime compiler for eligible leaves.
The [three compilation routes and four builds](architecture.md#four-application-builds)
show where libtcc can accept generated C and direct objects.
There is no `--backend tinycc` application mode. The [libtcc build
experiment](building.md#experimental-libtcc-builds) used a separate driver.

The build reports how many ARM64 bodies it emitted. A supported host can
report zero and still run the application using generated C and the VM.
On x86-64 the build command rejects `--backend direct`. Use `--backend c`
to produce an x86-64 executable through the host toolchain. The x86-64
JIT generates code at runtime and supplies no AOT object.
See [backend support and ownership](architecture.md#backend-support-and-ownership)
and [how to verify execution](architecture.md#how-to-verify-which-backend-ran).
The [application benchmarks](benchmarks.md) use `--production --backend c
--no-jit --shared-pgo --no-incremental`. Six programs used feedback to rank
candidates. The three programs that read standard input used static ranking.
The timings include process startup, I/O and exit.

### Find compiler options

Use `-h` or `--help` at each level. The build reference lists the WPO and
native compiler environment switches separately from command-line options.
Search is case-insensitive and matches names and descriptions.

```sh
bender --help                        # Script and REPL options
bender build -h                      # Profiles, backends and library examples
bender build --help flags            # All compiler switch examples
bender build --help flags ranges     # Find range optimizations
bender build --help flags BENDER_NATIVE_SYMBOL_IDENTITY
bender --aot --help                  # Low-level AOT and explicit training
```

Each assignment in the switch reference is an example. Some turn off
default passes, some select experiments and others only apply to internal
compiler paths. For example, use `BENDER_WPO_NOTES=1 bender build app.ben
--production` to inspect decisions. Eligibility and fallback still apply.
`BENDER_WPO_DIRECT` controls guarded closure calls. Use `--backend direct`
to request ARM64 object emission.

For closures that update numeric state, production can use checked
unsigned addition and multiplication feeding a remainder. Inputs must
be exact unsigned 32-bit integers, including positive zero. The divisor
must be positive. `BENDER_WPO_STATE_LITERALS=0` disables substitution of
lexical constants. When enabled, the compiler checks the live bits before
using each constant. Subsequent division keeps binary64 rounding.

The standalone prefix publishes completed stores before the VM resumes
at a failed guard. Inlined calls stage their effects until all guards
and polls pass. A miss runs the original call. To keep the prefix alone,
use `BENDER_WPO_STATE_CALL=0 bender build app.ben --production`.
`BENDER_WPO_STATE_CHAIN=0` disables fusion with an indexed consumer.
`BENDER_WPO_STATE_REPEAT=0` disables batching while keeping single pairs.
Both backend selectors can use these generated C paths. Ordinary release
builds leave these passes off.
Run `make NATIVE_EXECUTORS=1 test-wpo-state` with Clang or GCC and
Python 3 to check these AI-authored passes (OpenAI GPT-6.3 Astra).

Production keeps an eligible captured integer unboxed across a batch.
A live input outside the inferred range falls back to single calls.
Each batch still reserves its full poll cost. To retain batching with
boxed state, use `BENDER_WPO_STATE_CARRY=0 bender build app.ben --production`.
Eligible unit counters stay in unsigned registers until the batch exits.
`BENDER_WPO_STATE_COUNTERS=0` keeps these counters boxed while retaining
the captured integer. A fractional counter or a potential overflow skips
the integer batch before any live state changes.

For a staged call that selects the first threshold above a numeric
result, production can compare up to 16 thresholds together. The first
matching index wins even when the thresholds are unsorted. If none
matches, the original last-byte rule applies. The pass requires a
read-only array of normal numbers or zeros and enough bytes for all
indices. Other inputs use the existing checked search. Set
`BENDER_WPO_STATE_FIRST_MATCH=0` to disable this optimization.

Production also specializes bounded private calls returning a count.
The compiler can reconstruct the return value and the poll charge from
one integer countdown, including after a break. It can double an operand
by adding it to itself when the other operand is proven to be positive
two. Use `BENDER_WPO_PRIVATE_COUNTDOWN=0` and
`BENDER_WPO_PRIVATE_DOUBLE=0` to disable the changes independently.
These options affect generated C helpers with either backend selector.
The machine-block experiment `BENDER_WPO_MACHINE_DOUBLE` stays separate.

The following production passes operate inside existing native poll
reservations. Set an option to `0` before `bender build --production` to
disable it. The generated C paths require a supported native executor.

| Option | Eligible work |
| --- | --- |
| `BENDER_WPO_PRIVATE_SQUARES` | Reuse a square across countdown iterations when the slot starts at zero and the later square reaches every backedge unchanged. |
| `BENDER_WPO_PRIVATE_PAIRS` | On ARM64 Clang, run two independent private countdowns together until the first break. Each call retains its own result, backedge charges and scalar continuation. |
| `BENDER_WPO_PRIVATE_UNROLL` | Ask Clang to unroll small enclosing loops in private array helpers, with 2–8 trips and at most 512 bytecode instructions after expansion of that loop. |
| `BENDER_WPO_BYTE_SPANS` | Copy runs of bytes or translate through a guarded 256-entry prefix. Stop before delimiters, counter resets and buffer growth. |
| `BENDER_WPO_SLICE_BATCH` | Reserve consecutive [slice hits](internals/slice-hit.md) once, up to 64 updates for strings fitting a 64-byte slot and eight otherwise. |
| `BENDER_WPO_MOVE_CYCLES` | Skip complete periods of at most eight iterations in numeric move loops. |
| `BENDER_WPO_ORDERED_FOLDS` | Unroll four kernel products in a read-only array traversal while adding them in the original order. |

The last three keep a scalar tail for frame reconstruction. Telemetry
and retirement census builds count every original operation. The scalar
strip emitter can also sum consecutive positive integers within an
existing reservation when every intermediate result is exactly
representable. Compile the emitted C with
`-DBENDER_NATIVE_SCALAR_PROGRESSIONS=0` to disable just this shortcut.
These optimizations and differential tests are AI-authored by OpenAI
GPT-6.3 Astra under Pankaj Doharey's direction.

`BENDER_WPO_FOLD_DIFFERENCES=1` optionally derives the first and second
differences of an exact polynomial divisor inside `ORDERED_FOLDS`. For
example, a kernel returning `(/ 3 (+ (* k k) (* k r) r 5))` can update
its divisor by `2*k + 1 + r` as `k` increases. The division and ordered
binary64 products and additions still execute. The [proof and test
commands](internals/specialization-progress.md#exact-polynomial-divisors)
describe the bounds and fallback. This experiment is disabled by default.

On ARM64 Clang, with differences enabled, `BENDER_WPO_FOLD_PAIRS=1`
computes adjacent products before adding them in order.
`BENDER_WPO_FOLD_ROWS=1` instead places two independent output rows
in vector lanes when the compiler can prove the complete loop shape
and the runtime can reserve both rows. The switches can be combined:
the product path then handles eligible single rows. Both are opt-in.
See [independent rows](internals/specialization-progress.md#independent-output-rows)
for the required bounds, interrupt checks and replay tests.

Low-level `--aot --native` can execute the application during a build by
replaying cached training inputs. To skip automatic training and collection,
use `--no-auto-pgo` and leave `BENDER_AUTO_PGO` unset. `--aot --release`
requires verified profile evidence. `bender build --release` selects the
default native application profile and skips the legacy automatic replay.
After `--aot app.ben -E`, even `--help` is passed to the application.
Run `make test-build-help` to check the AI-authored help and switch index.
Run `make test-build-profiles` on a native-executor host with Python 3
and a C compiler. The AI-authored checks compare the production passes,
selection budget and explicit overrides for C and, on supported ARM64
hosts, direct. They also check generated typed-vector bounds guards,
table updates and integer array fills against VM results. A matching
profile does not guarantee a particular function uses a direct body.

## Build a library without main

<!-- AI-authored Stage 1 library guide. -->

Save `(defn twice [x] (+ x x))` in `math.ben`. Give each public definition
its own `--export`. The compiler collects exports in command-line order.
There is no application entry point.

```sh
bender build math.ben --export twice --object
bender build math.ben --export twice --static
bender build math.ben --export twice --shared
```

| Option | Default output beside the source | Host interface |
|---|---|---|
| `--object` | `math.o` | Position-independent object defining `bender_math_new` |
| `--static` | `math.a` | Archive defining the same factory |
| `--shared` | `math-api/` | `math.h` and `libmath.dylib` on macOS or `libmath.so` on Linux |

Use `-o` for a filename ending in `.o` or `.a` respectively, or a **new
directory** for shared output. The default C prefix is the input filename
without `.ben`. It must match `[a-z][a-z0-9_]{0,47}`. The prefixes `units`,
`record` and `record_native_ctor` are reserved.
Use `--prefix math` to override it independently of the output location.
Choose a short lowercase C identifier and C-compatible export names.
Single-source exports belong to unit `api`; the shared header declares
`bender_math_open`, `bender_math_call_api_twice` and `bender_math_close`.

For multiple units, omit `--export` and supply a data manifest. For example,
save this as `numbers.ben` next to `math.ben`:

```clojure
{:units [{:name arithmetic :source "math.ben" :exports [twice]}]}
```

`bender build numbers.ben --shared` now exports
`bender_numbers_call_arithmetic_twice`. Unit sources are relative to the
manifest. See `test/fixtures/wpo-units/manifest.ben` for explicit imports.
The unit compiler supports a restricted set of definitions and macros;
ordinary module loading and dynamic evaluation are unavailable.

The host initializes Bender and supplies its VM environment. For objects
and archives, link `tools/wpo/unit-runtime.c` once with the Bender runtime
and use `unit-runtime.h` as in `test/c/test-wpo-static.c`. For shared
libraries, export the host runtime symbols, use the generated header and
close handles before unloading. See `test/c/test-wpo-shared.c`.

These outputs contain compiled bytecode initializers and native interface
code. Bender function bodies still use the host VM. Application profiles
and `--wpo` are rejected for library builds. Windows DLL generation is
unavailable. macOS arm64 has been tested; Linux needs verification.

## How to read the panes

The left pane is ordinary Bender. The right pane has a small toggle: **Result**
is what the program prints, **C** is a piece of the C file the compiler wrote.
Without JavaScript both are shown, one under the other.

To make your own, build Bender and ask the AOT compiler to keep its C output:

```sh
build/bender --aot showcase.ben --native -S -o showcase
```

`--aot` compiles the script to an executable, `--native` adds the native tier,
and `-S` stops after writing C source instead of invoking the C compiler.
The generated native code lands in `showcase-native/native.c`.

> NOTE: The C is large because it carries bookkeeping that keeps native code
> and the bytecode VM interchangeable: a poll that lets other fibers run,
> guards that fall back to the VM, and counters. The excerpts below keep the
> lines that do the work and mark the rest with `/* ... */`.

## A numeric loop

A `while` loop that adds up the numbers below `n`.

```bend
(defn sum-to [n]
  (var acc 0)
  (var i 0)
  (while (< i n)
    (set acc (+ acc i))
    (set i (+ i 1)))
  acc)

(sum-to 100)
--- caption
a loop with two counters
--- result
4950
--- c
double nxn_ = bender_unwrap_number(s[0]), nxsum_ = bender_unwrap_number(s[1]), nxi_ = bender_unwrap_number(s[2]);
/* ... range guard: otherwise fall back to the VM ... */
while (1) {
  int nxcondition_ = nxi_ < nxn_;
  /* ... */
  NX_RETIRE(2); NX_RETIRE(3);
  if (!nxcondition_) break;
  nxsum_ += nxi_; NX_RETIRE(4);
  /* ... */
  nxi_ += 1.0; NX_RETIRE(5);
  /* ... */
  NX_TICK(); NX_TICK(); NX_TICK(); NX_EDGE();
  if (bender_native_poll(1)) {
    s[1] = bender_wrap_number(nxsum_); s[2] = bender_wrap_number(nxi_);
    s[3] = bender_wrap_true(); NX_EXIT(6,BENDER_NATIVE_INTERRUPT);
  }
  /* ... */
}
--- c-label
C (generated)
--- note
The three variables become C doubles and the loop is a C while. The poll lets the scheduler interrupt a long loop.
```

What you are looking at is a generated *frame executor*: C code that runs one
function's bytecode with the numbers kept in C variables instead of boxed
values. The statement `nxsum_ += nxi_;` is `(set acc (+ acc i))`, and
`nxi_ += 1.0;` is `(set i (+ i 1))`. Before the loop starts the executor checks
that its inputs are numbers in a range it can prove safe, and falls back to the
VM otherwise, so a huge `n` still gives the right answer, just not at C speed.

## A record field access

`defrecord` gives a type with named fields in a fixed layout (see
[Records](records.md)). Reading a field with `(p :x)` inside a loop stays in
native code.

```bend
(defrecord Point [x :f64 y :f64])

(defn sum-x [p n]
  (var acc 0)
  (var i 0)
  (while (< i n)
    (set acc (+ acc (p :x)))
    (set i (+ i 1)))
  acc)

(sum-x (Point 1.5 2) 10)
--- caption
add a record's :x field ten times
--- result
15
--- c
  Bender nxargv_[1]; nxargv_[0] = d->constants[0];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  /* ... function, cfunction, struct and table cases ... */
  case BENDER_ABSTRACT: {
    Bender nxrc_; if (nxargc_ == 1 && (bender_record_native_get(nxcallee_, nxargv_[0], &nxrc_))) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      s[5] = nxrc_; f->stacktop = f->stackstart; goto L5; }
    break; }
--- c-label
C (generated)
--- note
(p :x) is a call whose callee is the record, so the generated code switches on the callee's type. A record is an abstract object, and bender_record_native_get reads the field.
```

`d->constants[0]` is the keyword `:x`. If `p` turns out not to be a record, the
`break` leaves the switch and the VM handles the call the ordinary way, so the
code works for tables and structs too.

This particular call returns a boxed `Bender` value in `nxrc_`. In eligible
loops the compiler can instead guard the record type and field layout,
then access a numeric field such as `:f64` directly. See
[record field access](records.md#performance) for the fallback rules.

## A self-recursive function

The textbook definition of Fibonacci calls itself twice.

```bend
(defn fib [n]
  (if (< n 2)
    n
    (+ (fib (- n 1)) (fib (- n 2)))))

(fib 20)
--- caption
naive recursion
--- result
6765
--- c
static NrgRet nr2_level(NrgCtx *c, int k, double a0, NrgCount q) {
    /* ... */
    s0 = a0;
 L0: __attribute__((unused));
    b2 = __builtin_isless(s0, 2.0);
    if (!b2) goto L4;
    return (NrgRet){s0, q};
 L4: __attribute__((unused));
    s3 = s0 - 1.0;
    /* self-call site 0 at pc 5 */
    /* ... depth check and quantum poll ... */
    { NrgRet r_ = nr2_level(c, k + 1, s3, q);
      /* ... */
      s4 = r_.r; q = r_.q; NRG_COUNT(NRG_EV_POP, 0); }
 L6: __attribute__((unused));
    s3 = s0 - 2.0;
    /* self-call site 1 at pc 7 */
    /* ... depth check and quantum poll ... */
    { NrgRet r_ = nr2_level(c, k + 1, s3, q);
      /* ... */
      s5 = r_.r; q = r_.q; NRG_COUNT(NRG_EV_POP, 1); }
 L8: __attribute__((unused));
    s3 = s4 + s5;
    return (NrgRet){s3, q};
--- c-label
C (generated)
--- note
The recursion is real C recursion: each level is a call to nr2_level, with the values kept in C doubles.
```

`(< n 2)` becomes `__builtin_isless(s0, 2.0)`. The base case returns
early and the two recursive calls become calls to `nr2_level`. The
excerpt omits the depth check and poll before each call. They let deep
recursion hand control back to the VM and keep fibers preemptible.
The executor writes out the call frames when control leaves it.

Both `fib` calls must return before the addition can run. Neither is in
tail position. Compare this accumulator version:

```bender
(defn fib-step [n a b]
  (if (= n 0) a (fib-step (- n 1) b (+ a b))))
(fib-step 20 0 1)
# => 6765
```

`fib-step` returns the recursive call's result directly. Bender supports
**full proper tail calls**, including named self calls, mutual recursion
and calls through function values. The VM can replace the current frame
with the callee's frame, keeping stack depth bounded. This works without
native compilation or a JIT.

For this example the [self-call rewrite](../src/core/compile_selftail.c)
can move the new arguments into parameter slots and jump back to the
body. The moves preserve the old `a` and `b` until their last use. This
rewrite requires the function's own binding, at most 64 plain positional
parameters, matching arity, no splices and no capture of the current
frame at that site. Other tail calls can use `JOP_TAILCALL`. Both paths
poll for preemption.

For Clojure compatibility, `(recur (- n 1) b (+ a b))` also works here.
The [compiler checks](../src/core/specials_recur.c) require a tail call to
the current fixed-arity function or clause with exactly the right number
of arguments. Use ordinary calls to change clauses or call a peer. See
[tail calls and `recur`](clojure-style.md#tail-calls-and-recur) for
`clj/loop`, splicing and shadowing.

## How a native build fits together

<!-- AI-authored overview of the WPO pipeline and native translation units. -->

With `--aot --native`, Bender analyzes calls across the program before it
decides which functions and loops to compile to C. The executable image
keeps register bytecode. Each instruction refers to slots in a VM frame.
For instance, the accumulator `a` can occupy the same slot across many
iterations of `fib-step`.

Whole-program optimization uses [two views of the program](architecture.md#two-views-of-the-program).
Static single assignment (SSA) constructed from final bytecode distinguishes
successive writes to a slot. At a loop header a phi value represents the
initial argument on entry or the updated value on a backedge. Selected
passes also capture semantic SSA during compilation, before bytecode
optimization. A planner using both views must match the operations and
control flow to the final instructions. The VM resumes at a bytecode
program counter (PC), never an SSA value number.

A runtime guard checks assumptions that depend on the current invocation.
For example, a fast call checks the actual closure. If it declines before
doing any work, the original call can run. If earlier calls have already
completed, the executor restores their results and resumes at the first
unexecuted instruction. See [calls and recovery](architecture.md#calls-and-recovery).

Profile-guided optimization (PGO) can help choose where to spend a limited
specialization budget. For example, call counts can favor a frequently used
function that reads a temporary tuple. Eliminating that tuple still requires
proof that the program cannot observe its allocation or identity. If a
callback could retain it, Bender must preserve the object.

### What Stage 1 can specialize

`bender build app.ben --wpo` enables the experimental passes in the
ordinary Stage 1 compiler. The following examples describe eligibility;
the compiler can still decline a site.

* **Private calls inside a loop.** An eligible caller can pass raw values
  to a checked helper. For a bounded numeric loop the compiler can use
  either a small literal limit or a guarded captured limit. For a loop
  that changes arrays it also checks the induction, receiver identity,
  minimum length and aliasing. See [bytecode patterns](architecture.md#how-bytecode-patterns-become-c)
  for the conditions and the separate permutation experiment.
* **Specs.** A literal top-level `s/fdef` can suggest a typed vector or
  an integer interval. The executor checks the actual argument at runtime.
  Use `BENDER_WPO_SPEC=0` to compare selection with these suggestions
  disabled. See [a worked example](clj-spec.md#guarded-loop-specialization).
* **Numeric helpers.** A guarded call can keep numbers in doubles and
  comparisons in C integers through forward branches. For example,
  `(fn [x y] (if (< x y) x y))` can return a double on either path.
  The planner checks the bytecode, argument types and every incoming
  executable edge at a join. Loop backedges still require a polling executor.
  `band`, `bor` and `bxor` accept exact signed 32-bit operands. Other
  operands resume in the VM for dispatch or a range error.
  In a straight-line sequence of up to four verified calls, independent
  results can stay in doubles until arithmetic combines them, even after
  the final call. If a later guard fails, Bender restores
  the pending arguments and frame slots before resuming at that instruction.
* **Closures.** Selected unary calls can enter a native frame after
  checking the actual closure against the expected definition. Two
  closures created from the same code still use their own captures.
  A branch may select among up to four captured functions at one call site.
  If another arm supplies a function argument or a callable collection,
  Bender can still specialize the known closures. A descriptor miss
  preserves the original dynamic call.
* **Temporary collections.** In a verified numeric leaf, `(length @[x y])`
  can become `2` when the constructor stack proves the size and the array
  stays local. The caller still evaluates `x` and `y`. For `(get @[x y] i)`,
  a checked index from an argument can select from fixed C storage. The
  current limit is four elements. This preserves the identity of a selected
  object. In-bounds writes of immediate values through proven local array
  aliases preserve write order. Forward branches can select different
  local collections. The compiler tracks aliases separately along each
  path and charges polls for the indexed calls actually taken. Loops,
  escaping collections or pending GC can prevent removal. The separate
  AI-authored semantic SSA pass can also remove an immutable pair
  passed to a verified closed callee at an argument the callee never
  observes. It retains element evaluation and call order, and replaces
  only the proven dead operands with `nil`. This cross-call rewrite is
  checked in semantic SSA. The private machine C tail adapter can also
  elide pairs built from incoming numeric arguments after separately
  matching the original bytecode. Other cases keep the VM fallback.
* **Length at a join.** In `(length (if flag "é" "ab"))` both strings
  occupy two bytes. The AI-authored semantic SSA analysis can infer `2`
  even when it cannot determine which string reaches the call. The same
  rule applies to a tuple of two elements on one branch and a two-byte
  string on the other. A different width or an unknown input on a loop
  backedge invalidates the exact count. Mutable arrays retain a live
  length read. A user-defined `length` can still run arbitrary code.
  The analysis preserves the call's effects. Skipping a local tuple
  allocation also requires proof that its identity cannot be observed.

To inspect a trusted input from a checkout, run
`build/bender tools/wpo/driver.ben app.ben`. The report counts typed
values in final bytecode SSA, including loop joins. It can follow a fresh
aggregate through some fixed-arity lexical calls. The counts describe
static analysis; use a telemetry build to measure actual execution.

Set `BENDER_WPO_NOTES=1` when running `build/bender build app.ben --wpo` to
see missed optimization notes from the Stage 1 inputs, including imports.
The notes identify the original bytecode instruction, the operand or join
that needs attention, and the cost on the VM path. For example, for
`(defn increase [x] (+ x 5))`, `slot 0=any (unguarded argument 1)`
means that the VM must allow generic addition. A native executor may
still guard the argument and use unboxed arithmetic for numeric calls.
When entry names are available, the note names each uncertain argument
and explains which native instruction needs a guard. For example,
`(+ left right)` with two unknown parameters reports both `left` and
`right`, generic operator dispatch, boxed VM slots and the missing proof
for binary64 addition. Bitwise notes explain the signed 32-bit requirement.

For `(defn size-of [items] (length items))`, `kind=length-receiver`
identifies `items` at the original `len` instruction. Before the compiler
can load a count directly, it needs to know the receiver's layout.
An abstract method can return a nonnumeric value or throw. A hint alone
leaves that possibility open. In contrast, after constructing an array
locally, the compiler knows its length is numeric even when a write
can change the count between two reads.

For a loop that uses `length`, `kind=length-loop-storage` reports the
experimental read-only helper's storage requirements. For example,
`op=put` identifies the store that prevents this helper from handling
the loop. `eligible guards=(:array)` means the helper requires an array
argument. The compiler still needs a suitable caller, and execution
depends on live checks.
With the experimental write helper enabled, `write-argument=2` identifies
the second argument as the sole destination. The helper must still check
that other array arguments use separate storage and that every write
stays within the current length.

With `BENDER_WPO_NOTES=1 build/bender build app.ben --production`,
look for `kind=indexed-read-variant` and `kind=ranked-inline`. These
notes name the original PC and slots. A read note shows the observed
length range and live checks. An inline note can explain why a hot call
still needs generic dispatch, which other optimization owns it, or how
many growth units remain. Enabling notes preserves profile compatibility.
Use the site counters to check which selected paths actually ran.

With `BENDER_WPO_SITES=1`, the site report records `forward_hits` and
`forward_misses` at the original tail call. These count committed
forwards and refusals after entry. A call for which the compiler emitted
no forwarding executor increments neither counter.

### Trying the linked AOT machine backends

The AI-authored Stage 1 machine paths are experimental build-time opt-ins
for a native-executors build. Use the switches below with
`build/bender build app.ben --production --no-jit`. The generated C
requires Clang with binary64 NaN boxing on AArch64 or x86-64; the
physical backend requires supported little-endian AArch64. The
`--production` profile leaves these paths off by default. Adding
`--backend direct` requests `AOT_MACHINE`, `AOT_MACHINE_ARM64`,
`AOT_RECOVERY` and `MACHINE_CAPTURES` under the `BENDER_WPO_` prefix
and sets `BENDER_WPO_AOT_DIRECT=1` for object emission. An explicit
`--backend c` disables physical ARM64 frame selection.

| Build-time switch | What it selects |
|---|---|
| `BENDER_WPO_AOT_MACHINE=1` | Try a machine C body at PC zero in an eligible registered executor. It handles a fixed-arity, call-free scalar loop with one numeric return. The public frame stays boxed. |
| `BENDER_WPO_AOT_FORWARD=1` | With `--wpo`, try a linked machine C body at a fixed-arity tail call to its sole fresh, capture-free lexical child. Closure allocation and argument pushes still run in the VM. Exact definitions, boxed arguments, GC, FP and poll guards must pass. Active V2 frame tracking, an attached child executor or any matching child registry key leaves the original tail call to the VM. |
| `BENDER_WPO_AOT_MACHINE_ARM64=1` | With `BENDER_WPO_AOT_MACHINE=1`, try the physical AArch64 backend for the same loop on supported Clang targets. It uses Bender's register allocator and the poll view. Keep machine C if physical lowering or the target check declines. |
| `BENDER_WPO_MACHINE_NAN_CHAIN=1` | Coalesce verified NaN guards within straight-line arithmetic in machine C and physical AArch64 code. The retained guard still runs before the value can be observed. |
| `BENDER_WPO_MACHINE_COPIES=1` | Try raw copy propagation before physical AArch64 AOT register assignment; use the original lowering if the folded body cannot be emitted. |
| `BENDER_WPO_MACHINE_ARM64_FAST=1` | Select compact checked AArch64 instructions for numeric guards and range-checked short branches in the physical AOT body. |
| `BENDER_WPO_AOT_REGIONS=1` | Independently try straight-line numeric spans inside a mixed boxed executor on a WPO-enabled build. Calls and effects remain at their original labels. A successful span publishes its last slot writes and jumps to the first instruction after the span; a miss runs the boxed code from the span's start. |
| `BENDER_WPO_AOT_RANK_REGIONS=1` | With `BENDER_WPO_AOT_REGIONS=1`, use matched VM branch counts to prioritize verified spans under a code growth budget. Without usable evidence, retain the existing selection. |
| `BENDER_WPO_AOT_STRIPS=1` | Use the shared machine graph for two or more consecutive arithmetic instructions in an existing AArch64 unboxed loop strip. Integer operations with shadow values, inline calls, polls and effects retain their existing emitters. |
| `BENDER_WPO_AOT_HELPERS=1` | Use the graph for runs of at least three arithmetic operations in an identity-guarded helper when all incoming operands already have raw numeric locals. Preserve the helper's boxed outputs and poll budget. |
| `BENDER_WPO_LOOP_ARRAY=1` | Keep one to four nonescaping arrays of up to four numbers each in raw double fields across a loop. The arrays must be created before the loop. Indices must be fixed and all backedges must share one header. Interrupts reconstruct the arrays and their aliases at the taken jump. |
| `BENDER_WPO_AOT_RECOVERY=1` | With `BENDER_WPO_AOT_MACHINE=1`, require a complete recovery recipe at every original backward-jump poll. Both machine C and physical AArch64 can restore the boxed frame and exit at the original jump under active time slicing. |
| `BENDER_WPO_MACHINE_CAPTURES=1` | Consider eligible scalar loops with captured numeric inputs. Check the live closure and exact cell values at entry. |
| `BENDER_WPO_MACHINE_RANGES=1` | Derive intervals for numeric operations and bounded counters in resumable machine C and ARM64 loops. Remove checks only where the proof applies. |
| `BENDER_WPO_MACHINE_EDGE_FACTS=1` | Recover a comparison result from an incoming branch when all paths agree, allowing a branch to use flags directly. |
| `BENDER_WPO_MACHINE_RECOVERY_COPIES=1` | Fold ARM64 moves while retaining all values needed at interrupt exits. Recheck the recovery maps after register allocation. |
| `BENDER_WPO_MACHINE_DOUBLE=1` | In verified numeric blocks, replace multiplication by exact positive two with addition of the same value to itself. |

For whole-loop admission, Bender pairs captured SSA with the original
bytecode and checks the registered function, frame and arguments that
require numeric values. The constant pool may contain up to 64 finite
normal numbers or signed zeros. The live guard compares its length and every
boxed word bit for bit, distinguishing `-0.0` from `+0.0`. Compatible VM
observations may weight storage and branch layout; these guards still run.
Without recovery, machine C and physical AArch64 defer poll credit and
refuse active time slicing. A machine guard miss leaves the frame and poll
credit intact and uses the original PC-zero path.

`wpo-machine-frame`, `wpo-machine-arm64`, `wpo-machine-recovery` and
`wpo-machine-span` report emitted plans. For execution counts, set
`BENDER_WPO_SITES=1` at build time. `bender build` enables native
telemetry for this setting; with `--aot --native`, pass
`--native-telemetry` explicitly. Then run
`BENDER_WPO_SITES=1 BENDER_NO_PROFILE=1 ./app --work-profile work.json`.
In `work.json.sites.json`, `machine_hits` and `machine_misses` use PC
zero. `machine_recoveries` uses the original interrupted jump PC and is
counted separately from return hits; `span_hits` and `span_misses` use
the span's first PC. `strip_ops` and `helper_ops` count arithmetic
executed at individual original PCs. A helper can subsequently refuse
and replay, so its count includes speculative work. `helper_returns`
counts successful helper returns after at least one such run, at the
helper's return or tail-call PC. A caller can still decline later.
Both raw paths use the host C compiler for register allocation. Check
`dropped` and `truncated` before using the counts. Machine C and direct
ARM64 share the frame counters. Use the [linked symbols and a breakpoint](architecture.md#how-to-verify-which-backend-ran)
to distinguish them.

### Compiling generated C in parallel

By default the compiler emits a launcher and one `native.c`. For a larger
program, try splitting eligible executor bodies into separate C translation
units. Each unit can be compiled independently. For example, from a checkout
with a native build, replace `app.ben` with your entry point:

```sh
BENDER_AOT_PARTITIONS=4 BENDER_AOT_JOBS=4 BENDER_AOT_TASK_TRACE=1 \
  ./build/bender --aot app.ben --native -o app
```

`BENDER_AOT_PARTITIONS` limits the number of native C files, including
`native.c`. `BENDER_AOT_JOBS` limits concurrent compiler tasks. The launcher
is an additional task. With enough eligible executors, the example produces
the following build graph:

![The launcher, primary C unit and partitions such as native-part-1.c compile separately and link with the runtime.](compiler/flow-parts.svg)

`app-native/native-parts.h` supplies shared declarations. In this layout,
`native-part-1.c` becomes `native-2.o`, and the next two partitions
become `native-3.o` and `native-4.o`.

`native.c` owns the descriptors and registers the executors in order.
`native-parts.jdn` lists the additional sources for the build. Functions
that depend on private helpers can stay in the primary file. If no bodies
can move, the compiler keeps one native unit. Look for `aot-task-start` in
the trace to see which jobs the scheduler actually launched.

### What gets reused on the next build?

Set `BENDER_WPO_INCREMENTAL=1` on both builds and use the same output path.
Bender can reuse validated inference summaries and, with Apple Clang and
Xcode's linker, native objects and the linked executable. Use a trusted
private cache directory. Cache integrity checks currently use
`/usr/bin/openssl`. Other toolchains can still build without object reuse.

An edit confined to the launcher can leave every native object reusable.
Changing the shared header can invalidate several objects at once. Look for
`wpo-cache object` and `wpo-cache link` in the build log. Even a fully cached
build spends time checking dependencies, so small programs may build faster
with the defaults.

For the exact rules in this version, see the
[partition writer](../tools/native-partition.ben),
[object planner](../tools/aot-compile-objects.ben) and
[cache validator](../tools/aot-compile-cache.ben).

### Trying SSA on a standalone function

The experimental compiler tools can capture semantic SSA during compilation
and compare it with the final bytecode. From a source checkout after `make all`:

```sh
./build/bender -e '(import ./tools/wpo/early-bytecode :as bc)
  (def choice (bc/compile-form (parse "(fn [x y] (- x y))") "leaf.ben" :ssa))
  (print (choice :mode))
  (print ((bc/instantiate choice) 11 4))'
```

`ssa` means the compiler verified the function and assembled new bytecode.
`reference` means it retained the original bytecode. Both paths return `7`.

For a small subset of numeric functions, the AI-authored `early-plan` tool
also produces portable C. Static builds and the experimental live compiler
share the same source, dependency, guard and recovery information. A failed
guard leaves the result untouched so the caller can start the original
function with its boxed arguments. The live compiler can reuse entry counts
when incremental caching is enabled. Changes to the input identity invalidate
those counts. These tools are opt-in and separate from ordinary `--native`
builds. The live loader has been tested on macOS arm64.

For example, `(fn [x y] (if (< x y) true (= x y)))` checks both inputs
for numbers at entry. The generated C keeps comparison results as integers
through the branch and the join, then boxes the Boolean once at return.
The live loader treats `false` as a successful return and reserves `nil`
for fallback.

With time slicing disabled, the live tier can run a verified scalar
`while` in generated C or, with a separate opt-in, AArch64 assembly.
Under active time slicing, the coordinator bypasses the deferred loop
adapter even after warm-up. The compiler verifies operations, operands,
branch directions and poll sites against the original bytecode. A
successful loop call charges only the polls actually taken. An
interrupt, a failed guard or an attempt to exceed 65,536 backedge polls
restarts the original bytecode at PC zero with the original boxed
arguments. A failed attempt leaves poll credit and floating-point
state unchanged. This restart strategy requires a call-free loop with
no externally visible effects before return.

To train the AI-authored machine C backend on the original VM function and
inspect a fresh plan, run this in a dedicated process:

```sh
BENDER_WPO_MACHINE_C=1 build/bender --no-jit -e '
  (import ./tools/wpo/early-plan :as p)
  (def src "(fn [n] (var i 0) (while (< i n) (set i (+ i 1))) i)")
  (def sample (p/train (p/build src [] []) [[10000] [17]]))
  (def revised (p/build src [] [] sample))
  (pp (get-in revised [:guards :loop :selection]))'
```

`p/train` executes each supplied argument vector once under
`debug/profile-start :wpo-vm`. It refuses an already active collector.
Pass the same evidence as the optional last argument to `early-tier/open-tier`
to execute the result. The compiler rechecks input identity (source,
dependencies and options), the graph, exact bytecode and original-PC
branch polarity before applying costs and hints. Missing or rejected
evidence leaves static costs. `:weighted-sites` counts operands whose
costs were supplied; it does not imply a representation change.
`:branch-hints` maps block IDs to predicted truth values. Both arms
and all runtime checks remain executable. With both machine loop
backends disabled, admitted loops use the earlier standalone C lowering.

Additional switches select AI-authored live backends:

* `BENDER_WPO_MACHINE_ARM64=1` uses Bender's physical register allocator
  and AArch64 assembly for admitted acyclic numeric leaves. Inspect
  `:guards :physical :selection` for `:spills` and `:frame-bytes`.
* `BENDER_WPO_MACHINE_SYSV=1` selects the corresponding x86-64 SysV
  leaf backend. Look for `:backend :sysv-x64`. It handles mixed boxed
  and double arguments, stack arguments and spills. Calls, loops and
  managed roots remain outside this backend. Run `make NATIVE_EXECUTORS=1
  test-wpo-physical-sysv` on an x86-64 macOS or Linux host with
  `/usr/bin/clang`. On Apple Silicon with Rosetta and Xcode command
  line tools, `make NATIVE_EXECUTORS=1 test-wpo-physical-rosetta`
  builds a temporary x86-64 VM for the same checks. On Linux x86-64
  with `/usr/bin/clang` and `ar`, run `make NATIVE_EXECUTORS=1
  test-wpo-physical-linux` to build a temporary ELF runtime. Both
  checks passed on translated x86-64, including forced VM replay.
* `BENDER_WPO_MACHINE_ARM64_LOOPS=1` separately enables the physical
  backend for admitted standalone scalar loops. Use it in place of
  `BENDER_WPO_MACHINE_C=1` in the example above. The same verified
  counts can guide block layout. Inspect `:guards :loop` for backend
  `:arm64` and the selection details. If physical lowering declines,
  the planner can still use machine C when enabled or the earlier C
  lowering.
* `BENDER_WPO_MACHINE_POLL_VIEW=1` changes polling for the physical
  loop backend only. By default the assembly calls a room check at each
  verified edge, spilling values live across it. With the poll view it
  reads suspension and quantum state at those edges, so live scalar
  values can stay in registers. It still rechecks the accumulated poll
  count before committing and refuses entry if the view is unavailable.
  Verify the selected mode in `:guards :loop :selection :poll-view`.
* `BENDER_WPO_MACHINE_C_POLL_VIEW=1` enables the equivalent read-only
  poll checks for private machine C loops and forwarding calls. The
  65,536 limit includes the tail call and all child backedges.
* `BENDER_WPO_MACHINE_TAIL=1` emits two private C bodies for a forwarding
  tail call to a capture-free numeric child. Inspect the `:selection` in
  `:guards :inline-tail` for the child signature and original poll sites.
  In `(fn [x y] ((fn [_ z] (+ z 1)) [x y] x))` the first formal is
  unused. The adapter can omit both the closure and pair. Inspect
  `:guards :inline-tail :pairs` for the constructor PCs and source
  parameters. To preserve hash callbacks and floating-point flags,
  nonnumbers, NaNs and subnormal pair elements take the VM path.
  For this variant `p/train` invokes the original caller and selects the
  exact child VM profile row. Counts can weight the child's storage plan
  and hint its branches. The live entry still checks both definitions
  and the original call and child backedge polls. With time slicing
  active, the coordinator leaves those polls to the VM.
* `BENDER_WPO_MACHINE_GLOBAL_CALL=1` together with `BENDER_WPO_MACHINE_TAIL=1`
  plans the forwarding caller and its child in one batch. A numeric
  argument passed twice can be checked once at caller entry and stay
  unboxed in both child positions. A flag used only as a predicate can
  remain boxed. Check `:planner :guarded-global-call`, `:caller-signature`,
  `:child-signature` and `:conversions` under `:guards :inline-tail :selection`.
  Refusal retains the earlier child-only planning path. The live adapter
  still checks the child definition and can restart the original VM
  caller at PC zero.
* `BENDER_WPO_MACHINE_BRANCH_CALLS=1` admits a standalone caller that
  creates two numeric closures and calls one of them on each branch.
  Add `BENDER_WPO_TEXT_LENGTH=1` to fold direct `length` operations on
  constant strings, keywords or symbols in those children. The live
  adapter checks both children, including the literal bytes on the
  untaken branch. Under `:guards :branch-calls :selection`, compare
  `:text-length :original-conversions` with `:conversions` after folding.
  The compiler retains the two closure allocations and one call poll.
  A failed check restarts the original caller at PC zero.

The tier reports `:backend` and `:selection`. Check `((handle :stats))`
for actual entries, hits and misses. The physical path requires a
little-endian AArch64 or x86-64 NaN-boxed macOS or Linux runtime with native
executors, matching headers and Clang. An emitted plan can still miss
under profiling, at a breakpoint, with GC due, with insufficient VM or
native stack space, or when a live numeric or floating-point check fails.

The two branches can also have different representations. In
`(fn [flag x y] (if flag (+ x y) (< x y)))` the arithmetic result is a
double and the comparison result is a Boolean. Each branch converts its
result to a Bender value at the join. The compiler still guards `x` and
`y` as numbers and uses ordinary Bender truthiness for `flag`.

For numeric joins the standalone planner compares the cost of keeping a
boxed argument against converting it to a double. It counts conversions
at incoming edges, arithmetic uses and returns. Adjacent joins may choose
different storage. To inspect the choices:

```sh
build/bender -e '(import ./tools/wpo/early-plan :as p)
  (def plan (p/build "(fn [f g x y] (let [a (if f x y) b (if g a (+ x y))] (* b b)))" [] []))
  (pp (plan :representations))'
```

Here the first join keeps the boxed argument and the second uses a double.
The two cost fields describe uniform storage for the connected group;
`:storage` gives the individual choice. One conversion between the joins
is cheaper than either uniform choice.

## How Bender compiles part of its own optimizer

<!-- AI-authored guide to the optional Stage 2 build. -->

**Stage 1 is the default and recommended compiler.** `make all` builds
`build/bender`. Use it for development, release and production profiles,
including native builds with `--wpo`.

**Stage 2 is experimental.** It specializes one of the compiler's own
analysis routines. `make wpo-stage2` creates `build/bender-stage2` alongside
Stage 1. Neither `--wpo` nor `--production` switches compilers.

Here **stage** describes how Bender itself is built. An application can
use every production optimization with Stage 1. Stage 2 targets the time
spent building an application. Its parity tests require the same generated
artifacts and behavior.

The separate multi-language roadmap describes possible future frontends
for Bender's VM. Neither compiler stage provides a JVM class-file loader,
a Java bytecode backend or Java interop.
See the [Clojure library boundaries](clj-core.md) for what runs today.

### Building the reference compiler

The C runtime provides the parser, bytecode compiler, VM, fibers and garbage
collector. A bootstrap interpreter runs `src/boot/boot.ben` to build the core
environment, including the command-line driver. The build embeds that
environment as bytecode. This first build needs no installed Bender.

`src/clj/prelude.ben` loads the portable core from `lib/bender/clj/`
in an isolated module cache. It adds missing public names, keeps existing
bindings and reserves `fn` for the compiler. The image carries the
qualified variants alongside the default environment. Rebuild Bender
after changing the embedded sources. Try `build/bender -e '(print (nth [3 4] 1))'`
to check the result without an external module path. See
[core imports](module-namespaces.md) for the lookup rules.

![The bootstrap interpreter runs boot.ben and serializes the core for the Stage 1 build.](compiler/flow-bootstrap.svg)

### Building the experimental Stage 2 compiler

Much of the whole-program optimizer is written in Bender. For example,
`intersect-indexed` in [the control-flow analysis](../tools/native-tvec-cfg.ben)
filters a list of instruction positions using a membership bitset. The
optimizer uses it to compute dominators: instructions that every path to
a given instruction must pass through.

The [bootstrap generator](../tools/wpo/stage2-generate.ben) uses Stage 1
to produce two forms of this routine. One is executable bytecode for
fallback. The other is a native executor generated from the original tool
module. The executor runs within the VM and can return control to it.

![Stage 1 isolates a helper in kernel.a and emits a native descriptor selected by kernel.c. Both link with the shell and one runtime.](compiler/flow-stage2.svg)

The archive uses the same compilation units available to library authors.
A manifest names imports, exports and an optional entry point. Without an
entry point, a unit can initialize its dependencies once per instance
without defining `main`. The static archive contains the initializer image;
the native executor is compiled separately. The shared-library tool can
also generate a C/C++ header and versioned boxed-value API for a host VM.
Stage 2 uses static linking.

### How the compiler selects native code

At startup the [Stage 2 host](../tools/wpo/stage2-host.c) restores the
embedded function. When the optimizer loads the source module, the host
checks the live function separately. Editing the helper can therefore
invalidate its native attachment without preventing compilation.

![Attach native executor only after ABI, arity, capture and bytecode checks. Preserve VM fallback on failure.](compiler/flow-guards.svg)

Only this helper is bundled. The other optimizer passes still load from
the tools directory. The native executor backend generates this helper;
the experimental early semantic SSA pipeline is a separate option.

### Following an application build

![Application executable build: loop analysis can call intersect-indexed through native code or the VM before specialization and linking.](compiler/flow-application.svg)

From a macOS checkout with the native executor runtime enabled, a C
toolchain and Python 3.9 or later, run:

```sh
make all
make test-wpo-stage2
BENDER_STAGE2_TRACE=1 BENDER_NATIVE_TVEC=1 BENDER_NATIVE_TVEC_REGION=1 \
  ./build/bender-stage2 --aot test/fixtures/wpo-stage2.ben \
  --native --no-auto-pgo -o build/stage2-example
./build/stage2-example
```

`make wpo-stage2` builds the second compiler alone. `make test-wpo-stage2` also
checks fallback, diagnostics, generated files and application output.
The example prints `7168`. To repeat the build with native attachment
disabled, add `BENDER_STAGE2_DISABLE=1` to the compiler environment.
This leaves the application's `--native` setting intact.

For executor counters, run the analysis directly so the shell reaches
normal teardown:

```sh
mkdir -p build/stage2-analysis
BENDER_STAGE2_TRACE=1 BENDER_NATIVE_TVEC=1 BENDER_NATIVE_TVEC_REGION=1 \
  ./build/bender-stage2 tools/callgraph.ben test/fixtures/wpo-stage2.ben \
  --emit-native-lib build/stage2-analysis
```

`restored` and `live` report attachment to the embedded and live functions.
Positive `entries` and `ops` show that the executor ran. Measuring compile
time requires a separate comparison; these counters alone cannot establish
a speedup.

### Future Stage 2 experiment: fiber creation

How much of the cost of starting a fiber comes from the Bender code
around the runtime calls? Pankaj Doharey proposed testing whether that
code could benefit from native compilation. This is a research question.
Today's Stage 2 specializes one of the compiler's own analysis routines;
switching compilers alone leaves the application's execution path intact.

In the [million-hop comparison](benchmarks.md#wave-with-game-production-flags),
Bender spent 1,328.5 ms building the chain and Tokio spent 208 ms.
That timer covers the entire loop. Each iteration of the
[Bender program](../bench/cross-runtime/wave-fiber.ben) creates a channel,
captures two endpoints in a closure and queues a fiber. WPO accepted
the profile and emitted no native body for the loop or the worker.
The [channel operations and scheduler](../src/core/ev.c) and the
[fiber allocator](../src/core/fiber.c) already run in C.

Bender queues these fibers on one VM. The [Rust program](../bench/cross-runtime/wave-rust/src/main.rs)
uses Tokio's current-thread runtime. Both schedule tasks in user space.
The timings cannot isolate scheduler overhead, allocation, collection or
bytecode dispatch. In particular, the worker waits for its first turn
until the event loop runs. Making the worker's arithmetic faster would
leave its creation cost in place.

For a future experiment, first measure those costs separately. If the
setup loop accounts for substantial time, compare its bytecode with a
guarded native version using the same runtime. Reuse Stage 2's attachment
checks where applicable. Keep one fiber and one capacity-one channel per
hop, preserve captured values, GC roots, polling and suspension, and
verify the final token is 1,000,000 in both modes. Report construction,
handoff and process time separately from compiler build time.
<!-- Proposal from Pankaj Doharey. Analysis AI-authored by OpenAI GPT-6.3 Astra. -->

## Where to go next

- [Getting started](getting-started.md) shows the whole path from source to
  executable.
- [Records](records.md) describes the object layout used above.
