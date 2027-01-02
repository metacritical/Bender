# Compiler and runtime architecture

Stage 1 is the default and recommended compiler. It can run bytecode,
generate a standalone executable and apply whole-program optimization
(WPO). [Stage 2](compiler.md#how-bender-compiles-part-of-its-own-optimizer)
is experimental: it specializes part of the compiler itself.

This AI-authored guide follows a function from source to the running
program. For a first build, see [From Bender to C](compiler.md). For results
including the generated C path measured against Rust and Clang at `-O2`
and `-O3`, see [Benchmarks](benchmarks.md).

## Where core names come from

The bootstrap compiles the [portable core](clj-core.md) into the runtime
image. A new module inherits the default environment. `nth` and `clj/nth`
refer to the same function after `(import bender.clj.core :as clj)`.
When contracts differ, the caller selects one by name: `map` on an array
is eager and `clj/map` is lazy. This choice happens during name resolution.
It is independent of Stage 2 native executor selection. See the
[compiler guide](compiler.md) for the build sequence.

The compiler and REPL still read source through `src/core/parse.c`.
The [experimental Bender reader](clj-spec.md) is a separate, opt-in
library for comparing Spec grammars with native parsing.

For implementation changes, use the [compiler](internals/compiler-module-map.md),
[bytecode](internals/bytecode-module-map.md), [call graph](internals/callgraph-modules.md)
and [collector](internals/gc-module-map.md) maps. Each identifies the
source module responsible for a decision. `make test-doc-sources` checks
these maps against the source tree. Earlier implementation plans describe
the revisions they investigated.

## How an application reaches machine code

<!-- Execution, profile and tail-call updates AI-authored by OpenAI GPT-6.3 Astra. -->

The compiler emits **register bytecode**. Each function has numbered
slots in a fiber's stack frame. Instructions read and write those slots;
the same slot can hold several successive values. The VM executes this
bytecode directly. [Static single assignment (SSA)](#two-views-of-the-program)
gives the optimizer a separate name for each definition. A VM slot, an
SSA value and a physical CPU register can all have different lifetimes.

The [compiler executable](building.md#what-the-compiler-binary-contains)
includes the VM and core image. The diagram also shows separately installed
Bender modules, external toolchain stages and an experimental libtcc driver.

Stage 1 keeps executable bytecode for fallback. An ahead-of-time (AOT)
build can add native implementations. **Use the C backend for production.**
The experimental direct backend adds an ARM64 object when it can verify
a suitable function. Both builds still need a C toolchain.

![After bytecode analysis, Clang or libtcc compiles C. Direct ARM64 objects can go to either linker. At runtime eligible calls enter native code and the rest use the VM or JIT.](compiler/flow-routes.svg)

### Four application builds

The three branches show **who generates instructions**. The middle
branch can feed either linker. For example, when Bender emits the
arithmetic of a reduction loop, the chosen C compiler still builds
its entry checks, the launcher and any remaining C executors. The
linker combines these with the loop object and runtime libraries.

| Combination | Who compiles the C? | Who links the program? | Availability |
|---|---|---|---|
| C + Clang | Clang compiles all generated C | System linker or LLD via Clang | Recommended production configuration, `--backend c` |
| Direct + Clang | Clang compiles supporting C | System linker or LLD via Clang, including eligible Bender objects | Experimental `--backend direct` on supported ARM64 macOS and Linux builds |
| C + libtcc | TinyCC compiles all generated C | libtcc file-output API | Separate AOT prototype |
| Direct + libtcc | TinyCC compiles supporting C | libtcc also links the Bender object | Separate AOT prototype with target adaptations |

The [Linux ARM64 prototype](building.md#experimental-libtcc-builds)
used a prepared runtime archive and a patched relocation handler.
On macOS, libtcc needed an ELF input with Darwin symbol names, SDK
files and a Bender dylib to produce a Mach-O executable. Neither
prototype ships as a build option. The [TinyCC JIT](jit.md#build-time-and-runtime)
uses libtcc in memory after launch and works independently of this design.

### Who generates the instructions?

For a numerical loop, ask where its arithmetic became machine instructions:

| Selected path | Who selects instructions and assigns registers? | What the linker receives |
|---|---|---|
| Generated C, including a scalar strip | The host C compiler, for example Clang | Compiled C objects |
| Direct ARM64 AOT | Bender for the verified body; the C compiler for its adapter | Bender's relocatable object plus compiled C objects |
| VM or runtime JIT | The interpreter dispatches bytecode; a JIT may later compile an eligible region | The packaged image and runtime; no object for the later JIT region |

The linker places the code and resolves references. Bender selects the
register moves and guards inside a direct body. Changing `CC` can affect
the surrounding adapter and other generated C. To isolate the linker,
keep the objects, runtime and target fixed, vary only the linker, then
check execution and output. See [using LLD](building.md#using-llvm-lld-for-application-builds).

### Follow a function through the system

Consider `(defn increase [x] (+ x 5))`. The compiler knows the literal is a
number. A caller might supply a number or an object with its own addition
method. The executable bytecode preserves both possibilities. A native
executor can check the argument and handle a narrower case. The original
instruction remains available if the check fails.

At runtime a verified AOT executor has priority. The interpreter handles
uncovered instructions, including code created after the build. On
supported hosts the JIT can specialize eligible hot code there. A small
function such as `increase` alone falls below the direct arithmetic JIT's
eight-operation minimum. Its use here illustrates a type check.

| Goal | Command | What changes |
|---|---|---|
| Run the bytecode reference | `bender --no-jit app.ben` | No runtime code generation |
| Package for development | `bender build app.ben --dev` | VM image with automatic JIT where supported |
| Build a native executable | `bender build app.ben` | Ordinary native selection plus VM fallback |
| Try whole-program optimization | `bender build app.ben --wpo` | Request extra passes including guarded Spec specialization; scalar candidate budget 64 |
| Enable additional guarded passes | `bender build app.ben --production` | WPO plus array, table, string-key and captured-state passes; scalar budget 256 |
| Compare direct AOT | `bender build app.ben --production --backend direct --no-jit` | Same production WPO requests, plus guarded ARM64 object generation; runtime compilation disabled |

`--no-jit` on a native build keeps AOT. The `build` command never launches
the application for training. WPO follows calls across the entry file and
discovered imports. Dynamic calls can remain unresolved. The compiler can
still plan with static information alone.

**Profile-guided optimization (PGO)** can rank eligible sites within a
budget. A later WPO build can use a compatible observation from running
the previous executable. Alternatively, [shared development feedback](compiler.md#run-a-script-or-build-an-executable)
lets a WPO build use a development image's VM counts. `--no-pgo` skips
cached rankings while keeping WPO and its budget. The [v2 matcher](../tools/wpo/observations.ben)
requires a unique definition and checks the source, line, name, code
generation and bytecode. Matched call counts can prioritize inlining;
VM branch counts can guide code layout. Neither establishes a live
callee's identity, an array's bounds or an object's lifetime.

The AI-authored [Spec input](../tools/wpo/spec-candidates.ben) reads original
source forms once the compiler has registered definitions. It can propose
vector layouts to the existing kind analysis and invariant integer intervals
to the loop range analysis. Only the guarded executor sees these proposals.
The public ABI, unguarded SSA facts and VM semantics stay unchanged.
See [function contracts and replay](clj-spec.md#function-contracts-and-replay).

### Backend support and ownership

| Host | Application AOT via C | Direct application object | Direct runtime JIT |
|---|---|---|---|
| ARM64 macOS | Host C toolchain | Mach-O | ARM64 on supported builds |
| ARM64 Linux | Host C toolchain | ELF | ARM64 on supported builds |
| x86-64 macOS or Linux | Host C toolchain | Explicit direct build rejected | x86-64 on supported builds |

The C backend generates executors that operate on the VM frame. Within
one executor, a [loop planner](../tools/native-loop-strip-plan.ben) can
select a run of bytecode for a [C helper](../tools/native-loop-strip.ben)
that keeps numbers in local variables. The host compiler assigns their
registers. A separate experimental path called **machine C** translates
the same verified scalar graph used by the direct ARM64 backend.

The [build profile](../tools/wpo/build-profile.ben) enables WPO for
`--backend direct`. It requires native executors and rejects `--dev`,
`--no-native` and `--no-wpo` with that backend. The target must pass the
[ARM64 Clang checks](../tools/wpo/aot-machine-arm64.ben), including
little-endian 64-bit NaN boxing and binary64 arithmetic. An unsupported
target fails the build. On a supported target, direct emission is limited
to verified fixed-arity, call-free scalar loops with a single numeric
return. The compiler decides separately for each function:

1. The [frame planner](../tools/wpo/aot-machine-plan.ben) checks the
   captured graph against bytecode, including the return and poll sites.
   For eligible [captured inputs](../tools/wpo/aot-machine-captures.ben),
   a literal in the enclosing function suggests a value. The entry guard
   checks the current closure cells.
2. Bender [assigns registers and spills](../tools/wpo/physical-cfg.ben),
   [selects instructions](../tools/wpo/physical-arm64-asm.ben) and
   [encodes them](../tools/wpo/physical-arm64-encode.ben). The
   [object writer](../tools/wpo/arm64-object.ben) packages the bytes and
   symbols. These bodies need neither a separate assembler nor the JIT.
3. The [native build](../tools/callgraph-native-lib.ben) reports the body
   count. The [launcher build](../src/boot/boot.ben) uses `CC` (default
   `cc`) to compile the C files and drive the link. The linker receives
   `native-arm64.o` only when Bender emits at least one body. A build
   with zero direct bodies still runs using generated C and the VM.

The [JIT](jit.md#automatic-leaf-tier) places instructions in process
memory. Its x86-64 support and the standalone SysV lowering described
below are independent of the application object writer. Likewise,
`BENDER_WPO_DIRECT` controls guarded closure calls in either AOT backend.

### How to verify which backend ran

Compare `--backend c` and `--backend direct` with identical inputs and
profile flags. For an untrained comparison add
`--production --no-pgo --no-jit --no-incremental` to each build.
Check four things in order:

1. **Admission:** `BENDER_WPO_NOTES=1` reports machine refusals.
   `BENDER_NATIVE_LOOP_STRIP_LOG=1` explains which bytecode loops became
   generated C helpers. These decisions can differ within one function.
2. **Linkage:** inspect the body count, then check the final image for
   `nx_arm64_<id>_body`. A link map identifies the contributing object.
3. **Execution:** use a breakpoint inside that body for the measured
   input. A [separate work profile](compiler.md#trying-the-linked-aot-machine-backends)
   can count machine returns, misses and interruptions. Machine C also
   uses those counters, so identify the implementation before interpreting them.
4. **Performance:** verify output against the VM or an independent
   reference, then time fresh processes without probes. Label results by
   the paths that actually ran. See [Benchmarks](benchmarks.md).

## What a Spec establishes

An executable specification has three distinct uses:

1. **Validation.** `s/valid?` checks a value, and `s/explain-data` records
   where it failed. A declaration with `s/fdef` registers a function
   contract. It does not automatically intercept every call.
2. **Testing.** `t/verify` generates inputs or replays a saved fixture. A
   complete bounded check covers its stated finite domain. A sampled run
   can miss values. [Cross-mode replay](clj-spec.md#compare-a-contract-across-vm-aot-and-wpo)
   compares the same rows across VM, native AOT and WPO. It can catch a
   compiler discrepancy even when the return type is correct.
3. **Optimization.** The compiler can read selected literal vector kinds
   and index ranges without executing a predicate. If a live vector has
   another layout or the index is out of range, the specialization must
   decline. A passing test, a profile and a declared `:pure` effect each
   supply insufficient evidence to elide a guard.

Ordinary Bender values live on a garbage-collected heap. Native code must
keep live objects visible across collection and preserve write barriers.
Passing raw pointers through the FFI or using explicit unsafe operations
puts additional responsibilities on the caller.

## Targeting the VM from another language

The [experimental frontend kit](../tools/frontend/README.md) lets a
language implementer try a small, versioned part of the VM. Three
parsers or source adapters produce the same four words for this example:

| Source grammar | Expression |
|---|---|
| Scheme-style datum | `(lambda (x) (+ (* x x) 1))` |
| ML-style expression | `fn x : real => x * x + 1` |
| Ruby-style lambda | `->(x) { x*x + 1 }` |

Slot 0 holds the argument. The program squares it into slot 1, loads
one into slot 2, adds the results into slot 3 and returns slot 3. The
words are `266 66091 33620742 771`. The result for `7` is `50`.
An external producer can write the same words in a 24-byte `BNUM`
frame: an eight-byte header and four little-endian 32-bit words.

The loader validates lengths, operand bounds and definitions before use.
It reconstructs the function through the VM assembler and checks every
word against the input. Use trusted inputs. Arithmetic follows Bender's
binary64 rules. The experiment supports five of 90 mnemonics, a single
straight-line function and numeric arguments and results. Ruby method
lookup, Scheme continuations and ML type inference remain outside it.

### What remains for independent frontends

The [Phase 17–22 plan](internals/wpo-future-expansions.md) separates
compatibility from code generation. A useful next test for Phases 17
and 18 is a checked branch with two paths joining at one result. The
verifier would have to reject a read defined on only one path. Phases
19 and 20 need contracts for calls, value ownership, errors and source
locations. Phases 21 and 22 then need independent implementations and
differential tests across execution modes. These are proposed milestones.

### Where the runtime spends time

The [million-hop wave](benchmarks.md#million-hop-trampoline-wave)
separates chain construction from passing a single token. At `3d85e8dc6`
the production WPO build took a median 1,328.5 ms to build the chain
and 476 ms for the handoff. The profile recorded 1,000,001 loop calls.
The compiler accepted the profile, but the zero-argument closures
supplied no explicit kernel inputs. No native wave body was emitted.
The fiber allocator and channel primitives already run in C. The
[proposed Stage 2 experiment](compiler.md#future-stage-2-experiment-fiber-creation)
explains how to distinguish their cost from the surrounding bytecode.
<!-- AI-authored by OpenAI GPT-6.3 Astra. -->

## Two views of the program

**Final bytecode.** The [control-flow graph](../tools/wpo/cfg.ben)
uses original program counters (PCs). [SSA construction](../tools/wpo/ssa.ben)
tracks live slots, definitions and uses. At a join, a phi identifies the
value supplied by each incoming edge. This works across loop backedges.
The analysis can describe more programs than any single executor accepts.
Each executor still checks the bytecode and the assumptions it needs.

**Early semantic capture.** During [unit compilation](../tools/callgraph-units.ben)
the compiler can also record operations and lexical relationships before
bytecode optimization. It associates each captured graph with the function
at its definition path. Production's [shared array analysis](../tools/wpo/shared-array-storage.ben)
checks that semantic receiver uses agree with slot definitions in the
final bytecode, including copies and loop joins. The bytecode supplies
the actual operations and resume PCs. A missing graph or conflicting
origin rules out that specialization.

For supported standalone functions, the verifier checks the graph against
the original compilation. The [representation planner](../tools/wpo/early-representation.ben)
weighs conversions across connected numeric joins. A cheaper representation
does not prove a value numeric. A Boolean and a number can meet in a boxed
slot; a verified numeric path can carry doubles. The opt-in standalone
tier also handles scalar loops with time slicing off when it can match
every operand and poll to the original bytecode. It schedules simultaneous
phi assignments and charges backedge polls only after a successful call.
On refusal, the reference function starts at PC zero with the original
arguments.

The [interprocedural solver](../tools/wpo/early-inter-flow.ben) revisits
known calls and recursive groups after rewrites. The
[batch storage planner](../tools/wpo/early-global-storage.ben) prices
conversions across calls and joins, keeping open interfaces boxed.
[Machine CFG lowering](../tools/wpo/early-machine-region.ben) uses one
fresh plan for a closed group of functions. Each call carries its boxed
function and the argument and result locations selected for its callee.
The opt-in machine C and AArch64 backends use a guarded batch-planner
entry for standalone numeric loops, check the private ABI against the
unboxing guards and keep the public entry boxed. Machine C delegates
register assignment to the host compiler. The AI-authored AArch64
backend assigns physical registers and aligned spills for acyclic
scalar leaves and, with a separate opt-in, call-free scalar loops.
The SysV x86-64 backend uses the same allocation and parallel-copy
passes for acyclic numeric leaves. It checks floating-point controls
before entry and restores SSE status on refusal.
Checked VM branch counts can weight storage choices and guide ARM64 block
layout. General closed recursive machine components have differential
tests; their live entry and recovery remain open.

The AI-authored [linked AOT machine planner](../tools/wpo/aot-machine-plan.ben)
also uses the guarded batch plan for selected call-free scalar loops in
registered application executors. It pairs the captured graph with exact
bytecode, verifies the private ABI and original poll PCs, and guards the
live numeric constant pool by length and exact binary64 words. The same
boxed entry can try generated C or a physical AArch64 poll-view body.
Independently, [interior arithmetic spans](../tools/wpo/aot-machine-span.ben)
lift consecutive bytecode operations from otherwise boxed executors.
They split at control-flow and effect boundaries and keep their writes
private until the entire span succeeds. On refusal, the original span
executes from its first instruction. Both linked paths are opt-in; see
the [AOT machine switches](compiler.md#trying-the-linked-aot-machine-backends).

Try the [standalone SSA example](compiler.md#trying-ssa-on-a-standalone-function)
to see whether a particular input uses the verified lowering or the
reference function.

## Calls and recovery

**Proper tail calls are part of the VM.** When a Bender function returns
another Bender call directly, the [compiler](../src/core/compile_call.c)
can emit `JOP_TAILCALL`. The [VM](../src/core/vm.c) polls, resolves the
callee and [replaces the current frame](../src/core/fiber.c), detaching
captured locals so existing closures keep their values. That preserves
the caller's return destination across named self calls, mutual recursion
and calls through function values. The stack depth stays bounded even
with WPO and the JIT disabled. A call whose result still needs work,
such as either `f` in `(+ (f x) (f y))`, retains its caller.

An eligible [self call](../src/core/compile_selftail.c) can instead
become parallel parameter moves and a backward jump with a poll. The
optional [compatibility form `recur`](clojure-style.md#tail-calls-and-recur)
checks the target, tail position and arity. Both forms use the ordinary
tail-call path when the jump rewrite is unavailable.

**Guarded native calls.** The runtime checks the live callee against
the selected descriptor. A closure still supplies
its own environment. Stack capacity, due collection, debugging and poll
requirements can prevent a fast path even if the types match.
At a join such as `(if flag plus minus)`, Stage 1 can follow copies
back to captured functions and nominate up to four candidates. A
replacement closure that matches none of them takes the ordinary path.

The [numeric call planner](../tools/native-unboxed-chain.ben) can link
up to four verified helpers. Suppose the first two succeed and the third
refuses. The executor restores completed results to the frame and publishes
pending arguments as they were when pushed, even if their source slots
have since changed. It resumes at the first unexecuted PC. This preserves
earlier effects and lets the VM perform the outstanding call poll once.
When every return is Boolean, the last helper can return a predicate
directly to a loop. The integer `-1` requests recovery. A predicate ends
the numeric chain so that `false` can never become numeric zero.

For linked machine C and ARM64 bodies with recovery enabled, the
[recovery analysis](../tools/wpo/aot-machine-recovery.ben) proves a recipe
for every frame slot at each original backward-jump poll. The C lowering
binds each destination slot to its exact pre-copy SSA value or literal
bits. This keeps swapped sources and the two zero signs distinct even
when the set of live operands is unchanged. A poll interrupt boxes and
publishes the full frame before any edge copies, commits the private
quantum countdown once and exits through the ordinary interrupt path at
the original jump. The jump remains to be executed when the fiber resumes.
A late numeric refusal restores floating-point state and discards the
countdown without publishing slots, so the ordinary PC-zero path can
replay. The [ARM64 interrupt exit](../tools/wpo/physical-arm64-recovery.ben)
reads pre-copy values from registers, spill slots or literal bits and
writes the frame directly. It checks suspension at each original poll
and refuses an attempt beyond 65,536 polls. The [frame adapter](../tools/wpo/aot-machine-frame.ben)
distinguishes an interrupt from an ordinary miss. Only a fresh entry at
PC zero tries the machine body. Without recovery, both lowerings defer
poll credit and decline active time slicing.

In selected nested loops, Stage 1 checks the numeric tags of up to 16
elements per fixed receiver at entry. It still loads each value at the
original read, so writes through an alias remain visible. Short or mixed
inputs enter the checked loop. Leaving the loop for the VM discards the
proof, including when another fiber can run.

Native recursion has a separate constraint. An entry-only executor can start
at PC zero, while a resumable executor can continue after a nested call.
On ARM64, for eligible definitions with multiple self-call sites, Stage 1 prefers
the resumable path within the first 64 accepted recursive candidates.
Definitions sharing a verified descriptor reuse that decision across
the cutoff. For mutually recursive groups of 2–128 candidates,
the [component selector](../tools/wpo/recursive-components.ben) can
select light frames when `BENDER_WPO_MUTUAL=1` accompanies `--wpo`.
Each edge checks the live descriptor and passes
the actual closure, so the callee keeps its own environment.

On ARM64, `BENDER_WPO_RAW_MUTUAL=1` with `--wpo` enables an experimental
[raw calling convention](../tools/native-mutual-recursive-emit.ben)
for verified recursive peers. It passes one to three numeric arguments and
a double result, checks the live closure, and limits each native descent
to 128 transfers. A nested tail call can replace its virtual frame after
the original poll. On interruption, the executor reconstructs the frame
chain, tail flags and pending arguments. The root tail call stays in the VM.

The optional early SSA tier also supports one forwarding tail call
to a capture-free child. Its machine C variant keeps two private
bodies and uses a separately planned numeric ABI for the child. The
live guard checks both definitions. Success charges the original tail
call poll and any verified child backedge polls; a miss restarts the
caller at PC zero with its original arguments. The child may do scalar
arithmetic and loop; further calls and captured state remain outside
this adapter. Training uses the child's own original VM branch PCs.

## What each WPO pass needs

The [build profile](../tools/wpo/build-profile.ben) requests ten families
with `--wpo` or `--production`. These are independently controlled
capabilities. An analysis can succeed without generating an executor.
The switches below use the `BENDER_WPO_` prefix.

| Suffix | Work the executor can avoid | Boundary |
|---|---|---|
| `TVEC_BOUNDS` | Repeated bounds checks in a typed-vector loop | Guard the vector and the accessed range |
| `NEST` | Repeated loads and numeric element checks in selected nested loops | Prove value stability for reuse, or tag stability for checked prefixes |
| `DIRECT` | Generic dispatch for known calls | Check the live closure and call shape |
| `STATE` | Numeric capture updates and native calls to closures with checked capture reads | Install the live closure before collection, validate its environment after collection and publish each completed update |
| `UNBOXED` | Boxing across calls and intervening arithmetic | Keep recovery values and check every call |
| `RECURSIVE` | VM dispatch in supported self-recursion; experimental mutual groups use `MUTUAL=1` or, on ARM64, `RAW_MUTUAL=1` | Preserve live closures, return continuations and polling |
| `SCALAR` | Construction of small local arrays or tuples | Preserve local writes and exclude observable identity and escape |
| `SPEC` | Repeated vector kind and integer range checks | Use literal declarations as candidates; guard actual layouts, lengths and indices |
| `GUARDED_CALLS` | Some boxed call boundaries in the storage plan | Infer argument and result representations, target identity, captures and effects; mark calls needing guards |
| `CALL_ABI` | Repeated dispatch and boxing inside selected native loops and recursive calls | Match the actual instructions, guard live values and respect stack, GC and polling constraints |

`--production` additionally enables `BENDER_WPO_TABLE_HIT`. For example,
`(put t key (+ 3 (get t key 0)))` in a small helper can use a single
lookup and update the existing bucket in the caller. The
[planner](../tools/native-table-hit.ben) checks the actual hit branch,
the same table and key on both operations, operand order, the arithmetic
and the return value. The runtime checks the live function, stack, GC and
poll budget. It requires a plain heap table, a string key and signed
32-bit integer operands. The result uses binary64, including when it
exceeds the input range. Both write barriers remain in place.

A miss, prototype, weak table, overloaded arithmetic or failed guard leaves
the original call in control. A backend without the required native guards
also uses that path. `BENDER_WPO_TABLE_HIT=0` disables this optimization.
`BENDER_WPO_TABLE_REUSE` controls a separate experiment and stays off by
default. The production pass `BENDER_WPO_SLICE_HIT` can additionally
[borrow a temporary string key](internals/slice-hit.md) for consecutive
checked hits. Setting it to `0` leaves the ordinary update in place.

Production requests `BENDER_WPO_GLOBAL_ARRAYS` for shared receiver
analysis and guarded byte paths. These paths check the live source,
index, destination and available capacity and preserve the bytecode
position for recovery. Set `BENDER_WPO_GLOBAL_ARRAYS=0` to opt out.

Production also requests [guarded numeric capture and call passes](compiler.md#find-compiler-options).
The lexical owner suggests constants. Each substitution requires a live
bit comparison. A zero-argument numeric producer can inline into a
read-only indexed consumer. If the caller immediately appends a byte,
a bounded path can stage repeated calls together. All stores wait for
the poll reservation; a refused batch restores floating-point status.
These optimizations use generated C. Telemetry keeps the original calls.
`BENDER_WPO_STATE_U32=0` disables the family. This implementation and
description were AI-authored by OpenAI GPT-6.3 Astra.

Production also requests `BENDER_WPO_I32_WRITERS`. This uses the
[signed storage analysis](../tools/wpo/slot-storage-i32.ben) and
[complete overwrite check](../tools/native-unboxed-full-write.ben)
on a helper's bytecode. The loop must start at zero, advance by one,
write the matching index on every iteration and run to the destination's
length. The compiler emits the helper's own arithmetic, branches and
array accesses. The caller can compute any checksum or other result.

The helper stages at most 128 elements and allows at most 128 taken
backedges across its loops. The input and destination storage must be
disjoint. A fractional value, negative zero, out-of-bounds access, signed
overflow or insufficient poll budget discards the staged writes and leaves
the original call to execute. The helper publishes its numeric elements
only after reserving all required polls. A partial fill stays outside this
policy. To disable it, set `BENDER_WPO_I32_WRITERS=0` at build time.
The separate fixed permutation template remains opt-in.

For `(get @[x y] i)`, a checked entry argument can select a field from
fixed C storage. The current dynamic-read path handles one to four
elements. It can borrow boxed array elements from a rooted frame during
a collection-free interval. Returning a selected object preserves its
identity. Returning the array itself would expose the allocation.
An in-bounds write through a local alias can update the same storage.
Growth and stores of heap references still require the original array.

The AI-authored early semantic optimizer also replaces an immutable pair
passed to a verified closed callee whose formal never observes it. The
rewrite retains element evaluation and the call, substituting `nil` only
at proven dead arguments. The private machine C adapter separately
checks the original push sequence, tuple constructors, call target and
child bytecode before it can skip allocations. Its supported pairs
contain incoming numbers whose hashing cannot change floating-point
status. Any miss restarts the caller with its original arguments.

## How bytecode patterns become C

The [guarded-call analysis](../tools/wpo/early-guarded-calls.ben)
classifies edges in a verified graph. The [private call implementation](../tools/native-loop-strip-private.ben)
separately inspects the bytecode at an eligible call. The public calling
convention still accepts ordinary Bender values. A private helper can
take doubles or checked views of arrays after the caller validates them.
Inspect the linked code or execution counters to establish what ran.

For example, consider a helper called many times from an outer loop:

```bender
(defn literal-sum [x]
  (var i 0)
  (var result x)
  (while (< i 17)
    (+= result 2)
    (++ i))
  result)
```

The test can compile to a comparison with an immediate integer (`ltim`).
For a positive limit up to 127 the compiler can read that limit directly.
For a captured limit it checks the live number against 0 through 256.
The [loop checks](../tools/native-private-bounds.ben) require a nonnegative
initial counter, a unit step on each path back to the header and a
consistent representation at each use. A branch that skips the increment
invalidates the trip bound. The C emitter translates the body instructions;
changing the addend changes the generated arithmetic.

| Pattern | Admission and recovery |
| --- | --- |
| Numeric helper | Translate the selected arithmetic and branches. The AArch64 loop-strip path also checks the target, arguments and floating-point environment. |
| Bounded array update | Prove structured loops with literal limits up to 64. Check numeric prefixes, distinct writable inputs and the poll budget before staging values. Publish completed writes on exit. |
| Complete integer fill | With production WPO, prove the initial fill covers the destination. Translate the helper's actual operations and publish the staged cells after the last guard. |
| Table update | With production WPO, follow the existing-key branch, check the live table, string key and numeric operands, and preserve write barriers. A miss runs the original call. |
| Recursive array tree | Match construction or a two-child fold. A present false or nil first child is a leaf. An empty array must reach the VM's indexing error. |
| Counted array copy | Separate `BENDER_WPO_ARRAY_TRANSFER=1` experiment. Check the induction, numeric values, storage overlap and capacity before copying up to 128 elements. |
| Integer permutation | Separate `BENDER_WPO_I32_PERMUTATION=1` experiment with `CALL_ABI`. The compiler recognizes two specific instruction sequences and selects a prewritten C loop. |

The [permutation recognizer](../tools/native-private-i32-region.ben)
records opcodes and operands because its C template assumes the same
initial values, reads, writes, branches and recovery point. It checks the
helper binding and uses distinct arrays for sizes 1 through 15. A different
initial checksum must take the ordinary path. The selector inspects
bytecode and live values; it has no filename or test-runner check.
Measure this opt-in template separately from production WPO.

The [regression suite](../test/suite-wpo-call-abi.ben) changes operands,
child indices, bounds and aliases. It compares ordinary execution with
the interpreter and forced fallback. A generated symbol establishes
emission only; the result comparisons check behavior on the tested cases.

```sh
make NATIVE_EXECUTORS=1 all build/bender.h
BENDER_NO_PROFILE=1 build/bender --no-jit test/suite-wpo-guarded-calls.ben
BENDER_NO_PROFILE=1 build/bender --no-jit test/suite-wpo-call-abi.ben
```

## Who assigns registers?

The bytecode compiler allocates VM frame slots. The direct ARM64 and
System V x86-64 JITs also allocate physical registers for verified
straight-line arithmetic regions. Their [linear scan](../src/include/bender-jit-scan.h)
gives each assignment a new lifetime. Reads precede writes at the same
instruction, so a register can be reused after its last read. Final dirty
values remain live until the frame is updated. Under pressure, immutable
inputs can be reloaded from the frame and intermediate doubles can spill
to aligned stack storage. In the opt-in ARM64 counted and scalar loops,
each numeric slot keeps a stable location across the backedge. Sixteen
registers hold the most useful values, with excess slots on the native
stack. An early branch can still recover a value last written in the
previous iteration. See [JIT backends](jit.md#automatic-leaf-tier).

The standalone AArch64 machine backend uses its own CFG liveness and
allocation. Its loop mode normally calls a room check at each verified
poll, spilling values live across the callback. The opt-in
`BENDER_WPO_MACHINE_POLL_VIEW=1` reads suspension and quantum state
directly at the same edges, allowing scalars to remain in registers.
Both modes recheck deferred credit before committing it. Machine C can
use the same VM view with `BENDER_WPO_MACHINE_C_POLL_VIEW=1`, including
across a verified forwarding call. See the
[standalone backend switches](compiler.md#trying-ssa-on-a-standalone-function).

Portable C leaves register assignment to the host compiler. On supported
Clang builds, strict floating-point scopes allow scalar locals while
preserving separate rounding. On 64-bit NaN-boxed builds, numeric helpers
and their callers check the unsigned magnitude bits against infinity.
An extra floating-point comparison on an exact subnormal could otherwise
change x86 status flags.

## Building and checking a program

The [build walkthrough](compiler.md#compiling-generated-c-in-parallel)
explains native partitions and [incremental reuse](compiler.md#what-gets-reused-on-the-next-build).
The [library interface](compiler.md#build-a-library-without-main) exports
selected bindings as an object, archive or shared library for a host VM.
Application WPO and profile selection do not apply to those library builds.

Use trusted source: compilation can execute macros. From a built checkout:

```sh
build/bender tools/wpo/driver.ben app.ben
BENDER_WPO_NOTES=1 build/bender build app.ben --wpo
BENDER_NATIVE_EXPLAIN_RECURSION=1 build/bender build app.ben --wpo
```

Start with the reported function, original PC and operand. For `increase`,
`slot 0=any (unguarded argument 1)` explains why generic dispatch remains
possible. Inspect the generated executor C to see what the planner emitted.
Use a separate telemetry build to see which path ran. Finally, compare
release builds on matching inputs without instrumentation.

On macOS ARM64 with Clang and Python 3, these checks exercise equivalent
results, guard refusal and recovery. Start in a dedicated checkout. Build
with the loop pilot for the direct JIT fixtures. The final command
requires Rosetta on Apple Silicon.

```sh
make clean
export CC=clang NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 BENDER_NO_PROFILE=1
make -j6 all build/bender.h
build/bender -v
make test-wpo-notes test-wpo-early-native test-wpo-register-c
make test-wpo-unboxed test-wpo-unboxed-parity test-wpo-recursive
make test-wpo-scalar test-wpo-aggregate-parity
make test-direct-jit test-direct-jit-capture test-jit-scan-arm64
make test-jit-scan-x86_64
```
