# Compiler and runtime architecture

This AI-authored guide covers Stage 1 and the built-in core environment.
Stage 1 is the default and recommended compiler. Stage 2 is experimental:
it specializes part of the compiler itself. You can use all seven
application WPO passes with Stage 1.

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

## Follow a function through the system

Consider `(defn increase [x] (+ x 5))`. The compiler knows the literal is a
number. A caller might supply a number or an object with its own addition
method. The executable bytecode preserves both possibilities. A native
executor can check the argument and handle a narrower case. The original
instruction remains available if the check fails.

```text
Source and macro expansion
  ├─ optional semantic SSA capture → verified standalone experiments
  └─ executable bytecode
       ├─ VM → hot arithmetic region → direct machine-code JIT
       └─ application build → call graph and bytecode analysis
            → selected executors → portable C → host compiler and linker
```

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
| Rank a larger candidate set | `bender build app.ben --production` | WPO and compatible profile ranking; scalar budget 256 |

`--no-jit` on a native build keeps AOT. Neither release profile runs
the application to train it. `--no-pgo` skips cached observations;
the planner must reject stale evidence. Profile counts can influence
selection but cannot establish type, identity or lifetime. The
[v2 feedback path](internals/pgo-auto.md#successive-wpo-feedback) also
uses verified call frequencies and can hint branch direction after VM training.

The AI-authored [Spec input](../tools/wpo/spec-candidates.ben) reads original
source forms once the compiler has registered definitions. It can propose
vector layouts to the existing kind analysis and invariant integer intervals
to the loop range analysis. Only the guarded executor sees these proposals.
The public ABI, unguarded SSA facts and VM semantics stay unchanged.
See [function contracts and replay](clj-spec.md#function-contracts-and-replay).

## Two views of the program

**Final bytecode.** The [control-flow graph](../tools/wpo/cfg.ben)
uses original program counters (PCs). [SSA construction](../tools/wpo/ssa.ben)
tracks live slots, definitions and uses. At a join, a phi identifies the
value supplied by each incoming edge. This works across loop backedges.
The analysis can describe more programs than any single executor accepts.
Each executor still checks the bytecode and the assumptions it needs.

**Early semantic capture.** The compiler can record operations during
the original expansion, avoiding a second execution of macros. For
supported standalone functions, the verifier checks the graph against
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

At a call, matching a function name is insufficient. The runtime checks
the live callee against the selected descriptor. A closure still supplies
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

In the opt-in linked machine C recovery mode, the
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
replay. The physical AOT body uses deferred polling and has no executable
frame recovery.

In selected nested loops, Stage 1 checks the numeric tags of up to 16
elements per fixed receiver at entry. It still loads each value at the
original read, so writes through an alias remain visible. Short or mixed
inputs enter the checked loop. Leaving the loop for the VM discards the
proof, including when another fiber can run.

Self-recursion has a different constraint. An entry-only executor can start
at PC zero, while a resumable executor can continue after a nested call.
For eligible definitions with multiple self-call sites, Stage 1 prefers
the resumable path within the first 64 accepted recursive candidates.
Definitions sharing a verified descriptor reuse that decision across
the cutoff. The [Tak and Fibonacci measurements](benchmarks.md#stage-1-recursion)
show the effect. For mutually recursive groups of 2–128 candidates,
the [component selector](../tools/wpo/recursive-components.ben) can
select light frames when `BENDER_WPO_MUTUAL=1` accompanies `--wpo`.
This stays experimental because the first timed comparison regressed.
Each edge checks the live descriptor and passes
the actual closure, so the callee keeps its own environment. The
[Takr profile](benchmarks.md#stage-1-mutual-recursion) measures execution
of this tagged calling convention.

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

The switches below use the `BENDER_WPO_` prefix. Each pass can decline a
candidate independently. This table describes examples of admitted work.

| Suffix | Work the executor can avoid | Boundary |
|---|---|---|
| `TVEC_BOUNDS` | Repeated bounds checks in a typed-vector loop | Guard the vector and the accessed range |
| `NEST` | Repeated loads and numeric element checks in selected nested loops | Prove value stability for reuse, or tag stability for checked prefixes |
| `DIRECT` | Generic dispatch for known calls | Check the live closure and call shape |
| `STATE` | Numeric capture updates and native calls to closures with checked capture reads | Install the live closure before collection, validate its environment after collection and publish each completed update |
| `UNBOXED` | Boxing across calls and intervening arithmetic | Keep recovery values and check every call |
| `RECURSIVE` | VM dispatch in supported self-recursion; mutual groups require `MUTUAL=1` too | Preserve live closures, return continuations and polling |
| `SCALAR` | Construction of small local arrays or tuples | Preserve local writes and exclude observable identity and escape |

For `(get @[x y] i)`, a checked entry argument can select a field from
fixed C storage. The current dynamic-read path handles one to four
elements. It can borrow boxed array elements from a rooted frame during
a collection-free interval. Returning a selected object preserves its
identity. Returning the array itself would expose the allocation.
An in-bounds write through a local alias can update the same storage.
Growth and stores of heap references still require the original array.
The dynamic-read test recorded 12,067 managed allocations versus 12,581
with the pass disabled or fallback forced. This measures allocation
counts in one fixture; the elapsed-time comparison is separate.

The AI-authored early semantic optimizer also replaces an immutable pair
passed to a verified closed callee whose formal never observes it. The
rewrite retains element evaluation and the call, substituting `nil` only
at proven dead arguments. The private machine C adapter separately
checks the original push sequence, tuple constructors, call target and
child bytecode before it can skip allocations. Its supported pairs
contain incoming numbers whose hashing cannot change floating-point
status. Any miss restarts the caller with its original arguments.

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
change x86 status flags. In the ARM64 `leaf_compute` fixture, Apple Clang
21 reduced floating-point stack loads and stores from 18 to zero. This
is a count of instructions in the generated assembly.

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
results, guard refusal and recovery. The final command requires Rosetta
on Apple Silicon.

```sh
make test-wpo-notes test-wpo-early-native test-wpo-register-c
make test-wpo-unboxed test-wpo-unboxed-parity test-wpo-recursive
make test-wpo-scalar test-wpo-aggregate-parity
make test-direct-jit test-jit-scan-arm64
make test-jit-scan-x86_64
```
