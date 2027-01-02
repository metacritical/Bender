# Interpreter JIT: Phase 6, the final phase (plan)

Historical record. Branch state, commands and proposed work below apply to the recorded revisions. See the [architecture](../architecture.md) and [build guide](../building.md) for current behavior.

AI-authored planning note, written 2026-12-06 at the user's direction. **Status: deferred.** The user decided this is the **last phase** (numbered Phase 6 since 2026-12-07, when the tree/GC memory work became Phase 5), to start only after every current phase and remaining work item is finished. Those are:

- Phase 3: native performance (done so far: native-by-default, quicksort, parse/print, GCC loop strips, single-thread panel, NaN exactness; remaining: integer typing and the extended-suite gap analysis, the GEMM micro-kernel, x86-64 loop strips, tree/GC groundwork).
- Phase 4: device backends and autodiff groundwork.
- The full benchmark table.
- Phase 5: tree allocation and GC memory ([plan](tree-gc-memory-phase.md)).

## Motivation (the user's idea)

Make the plain interpreter path (`bender app.ben`, with no AOT step) as fast as `--native`. Bender already has the pieces:

- executable memory;
- direct machine-code emission;
- a type and guard analysis that is proven on the AOT tiers;
- PGO.

A JIT can combine them at runtime, and runtime profile feedback can specialise the code further.

## What exists today (measured at 5d6b1b899 to d7f733e77)

| Piece | Where | State |
|---|---|---|
| Executable memory | `src/core/execmem.c`, `unsafe/exec-alloc`, `exec-protect`, `unsafe/jitfn` | Works on macOS (W^X / `MAP_JIT`). Windows needs its own path. |
| Direct AArch64 auto-JIT (`--jit=auto`, the default) | `src/core/vm_native_attach.h`, `vm.c`; doc `docs/internals/auto-jit.md` | Covers only **small hot numeric leaf functions**, and only on **arm64 macOS**. No loops in callers, no calls, no recursion. |
| TinyCC / Clang JIT backends | `--jit=tinycc`, `--jit=clang`; `tools/desktop-jit/` | Experimental. They use the same narrow leaf proof. Clang compiles take about 109 ms each (`docs/internals/jit-design.md`). |
| JIT feasibility study (J1) | `docs/internals/jit-design.md`, `docs/internals/desktop-jit-execution-plan.md`, `docs/internals/jit-probes/` | Research only. It compares backends: Direct ARM64, TinyCC, Clang subprocess, LLVM ORC. |
| AOT native analysis | `tools/callgraph*.ben`, `tools/loop-executor*.ben`, `tools/native-*.ben` (incl. `native-helper*.ben`, `native-entry-admit.ben`, `native-exact-divide.ben`) | Mature. Covers types, loop strips with unboxed doubles, recursive executors, typed helper calls, exact division, the entry cost model and runtime-proven guards with VM fallback. **Emits C only.** |
| Offline PGO | `--pgo "training-args"`; `docs/internals/pgo-release-implementation-plan.md` | Works for AOT. |
| Runtime feedback plumbing | `docs/internals/ttfx-pgo-runtime-feedback.md` | Partial. |

**Measured effect of today's JIT:** none on the benchmark panel. In the full panel at 5d6b1b899 the `bender-jit` column matches the interpreter:

| Row | Interpreter | `bender-jit` |
|---|---|---|
| fib | 0.51 ms | 0.53 ms |
| mandel | 0.48 ms | 0.49 ms |
| pi_sum | 70.1 ms | 70.1 ms |

`--native` gets fib 0.031 ms and pi_sum 4.4 ms, about 16× faster. The gap is coverage: recursive functions, loops in `main` and functions that call other functions never qualify for the leaf JIT.

**A related cost found in Phase 3c:** compiling native-executor support into the interpreter makes plain bytecode 10–18% slower. The cause is the per-dispatch native-entry checks, and three attempts to remove them failed. So the default build ships two runtimes: the CLI without executors, and libbender with them (see commit 212d74e76 and its follow-ups).

**Status after P3h step 3 (AI-authored, agent-implemented, 2026-12-07):** most of that cost is gone; about 4 to 7% remains on call- and allocation-heavy interpreted code. What it was, measured on binarytrees with instruction and cycle counts:

- The inline native-entry slow path at every `vm_next()` site more than doubled `run_vm` (35.7 KB to 78 KB on Apple clang 21) and caused spills on the hot path, about 6%. The per-dispatch test now costs one OR in the table index: `op_lookup` has a second half whose entries all go to one shared slow path, selected by a register (`nslow`, see `vm.c`). Every per-instruction computed goto has to stay one identical expression, or clang stops copying the dispatch block back into the handlers (`br` sites 184 against 142 for the build without executors; a shared tail cost about 13%). So the slow path dispatches through a `switch` built from `src/core/vm_op_labels.h`. GCC 16 keeps the dispatch replicated too.
- The per-dispatch telemetry counter store cost about 4%, and the per-allocation counters cost about 1.5%: as an out-of-line call they stopped `bender_gcalloc_fast` being inlined at about 200 call sites. These runtime work counters now count only after `bender_native_work_counters(1)`, which telemetry-enabled images call (see `work-counters.md`).
- The native-activation v2 hooks ran on every fiber switch and protected call. They now have exact inline guards, which matters for coro-prime-sieve.
- Still to do: the attach test at call and return (about 1.5 to 2% with the gate open), the v2 frame push/pop gates (about 1%), and smaller inlining differences. The two-runtime split stays until these are gone.

## How to build it

**Key idea:** reuse the AOT analysis and replace only its back end. The callgraph, strip and helper planners already produce a typed, guarded plan per function or loop. Today that plan prints C; the JIT turns the same plan into machine code in memory. Semantics stay identical to the AOT tiers, which are VM-bit-exact and tested by the differential suites.

### Entry model (this also fixes the 10–18% dispatch cost)

- **Function entry:** swap a funcdef's entry (a flag or a pointer checked only in the call path) once a JIT body exists. Bytecode that has no JIT code pays nothing per dispatch.
- **Loops already running (OSR):** check only at backward branches, which already poll for the quantum, and switch into compiled code at the loop header.
- **Exits and deopt:** reuse the executor exit protocol. It writes VM frames and resumes at a bytecode PC, the way strips and recursive executors already do. A failed guard falls back to the VM exactly.
- If this works, the two-runtime split from Phase 3c can be removed.

### Tier 1: template JIT

- For each typed op in the executor plan (f64 arithmetic, int32 bit ops, compares, typed array loads and stores, polls, guards, helper calls), there is a pre-assembled machine-code template with holes for registers, constants and branch targets. The JIT copies the templates and patches the holes ("copy-and-patch").
- It is very fast to compile (microseconds), so it can compile eagerly after a small hotness threshold.
- **Targets:** AArch64 first, then x86-64. **Neither has a real instruction emitter yet** (checked 2026-12-07):
  - The auto-JIT's AArch64 "emitter" is `aj_translate` in `src/include/bender-auto-jit.h`, about 40 lines encoding six instructions (`fadd`, `fsub`, `fmul`, `ldr d`, `str d`, `ret`) for straight-line numeric leaves. What is reusable is its mechanism: executable memory, W^X sealing (`src/core/execmem.c`, `MAP_JIT`) and safe entry. The emitter itself must be written.
  - `src/core/asm.c` and `emit.c` come from Janet and are the **bytecode** assembler and emitter, not machine code.
- **Long-term (user question, 2026-12-07):** a complete Phase 6 back end, written in Bender on top of the existing analysis, is also the foundation for self-hosting native code generation: later, whole-program output to object files (Mach-O/ELF/PE) so `--native` no longer needs a C compiler. That needs every opcode, calls and the calling convention, register allocation, GC safe points and stack maps, on arm64 and x86-64.

### Tier 2: optimising JIT

- Register allocation across the typed plan, loop-invariant hoisting and bounds-check hoisting, done by the same proofs the strip compiler uses.
- **Runtime PGO:** record the types, branch biases and call targets actually seen, specialise on them with guards, and deoptimise on a miss. Exactness rules are the same as AOT; under the `:fp :exact` contract, no FMA or reassociation is allowed unless declared.
- Optionally fall back to TinyCC/Clang for very large or very hot regions, compiled in the background and never blocking.

### Rules (from `docs/design-principles.md`)

- **Automatic, not flags:** on by default where supported, with one kill switch at most.
- **VM-bit-exact:** NaN sign, -0.0, error messages and the points where errors are raised, plus poll and quantum accounting.
- **Cross-platform:** Linux, Windows and macOS on arm64 and x86-64. Unsupported hosts (iOS, no-JIT policies) fall back to the interpreter or AOT.
- **Security:** W^X always, and code is generated only from verified bytecode.
- **Concurrency:** safe retirement of JIT code when definitions change; the code epoch already exists.

## Earlier JIT branches: optional reference only

The user suggested (2026-12-07) that earlier unmerged JIT work may contain useful code. It is a suggestion, not a requirement: any of it may be rejected. The listed branches are in `docs/internals/branch-cleanup-inventory.md` (untracked, main checkout). The JIT-related ones:

| Branch | Last commit | What it is |
|---|---|---|
| `j3-standalone-lifecycle-plan` | 2026-11-20 | 89 commits; JIT lifecycle plan with an "exact L0 model" verification; touches 48 src/tools files |
| `research/llvm-orc-jit` | 2026-12-03 | Verified residual leaves compiled directly with LLVM ORC (1 commit) |
| `wip/parked-micro-before-desktop-jit` | 2026-12-02 | Parked executor and benchmark experiments from before the desktop JIT integration |
| `perf/array-*`, `array-strict-jit` and others under `/private/var/folders/.../opencode/publish-jit.*` | 2026-12 | Worktrees of the same period; check each for JIT-relevant code |

Rules for using them, because the current native tier and its performance must stay untouched:

- **Read, never merge or copy wholesale.** Study the design, the proofs and the tests. Anything worth keeping is re-implemented on the then-current master, in its own module, as new reviewed work.
- **Prefer their tests and verification ideas** (for example, exactness models and differential checks) over their code; those carry over best.
- **No regression gate.** Before any Phase 6 change lands:
  - the full native suites must pass (`make test`, `test-executors`, the differential suites);
  - `test-callgraph-golden` must be byte-identical against the base, unless a change is intended and reviewed;
  - the 8-row and extended panels must show no regression in any `--native` row.
- **Record the decision.** Write down here what was taken, re-implemented or rejected from each branch, and why.

## Offline model assistance (LLM Compiler): optional, never in the shipped path

The user suggested (2026-12-07) using Meta LLM Compiler 7B, already installed at `~/Library/Application Support/Blueant/models/llm/llm-compiler-7b-Q4_K_M.gguf`, in the optimisation work of the program generator and the full AOT compiler, to study the assembly they produce. The agreed boundary is: **the model proposes, Bender's verifiers decide, and nothing ships that depends on a model.** That rules out the JIT and normal builds: a 7B model is far too slow, not deterministic and sometimes wrong, while Bender must be bit-exact.

Where it may help, all offline:

1. **Assembly review of AOT output (developer tool).** Compile the `--native` C of benchmark and test programs, give the hot functions' arm64/x86 assembly (or LLVM IR) to the model, and ask it to point out waste: boxing left in hot loops, spills, redundant guards or polls, missed vectorisation. Findings become ordinary generator changes, made and reviewed like any other change.
2. **Phase 6 copy-and-patch templates.** Propose shorter machine-code templates. Each is accepted only if exhaustive differential tests or an equivalence checker prove it bit-exact.
3. **clang pass and flag settings for generated C.** Kept only if the panel improves and every exactness suite passes.
4. **Bytecode peephole rules and superinstructions.** Needs fine-tuning (the model knows LLVM IR and assembly, not Bender bytecode); accepted rules become deterministic compiler code with tests.

A possible later AOT mode would run the model at build time and keep only verified results in a cache, so later builds replay them deterministically. It would be opt-in, because a multi-GB model cannot be a default dependency. Benchmark harness and resume notes: `build/llm-opt-bench/RESUME.md` (paused).

## Plan when the phase starts

0. Review the earlier JIT branches above (read-only) and record what to reuse or reject.
1. **Design spike:**
   - Prototype Tier 1 on arm64 for fib, pi_sum and mandel in interpreter mode, reusing the executor plans.
   - Measure compile latency, steady-state speed against `--native`, and interpreter overhead with the JIT present but idle (target 0%).
   - Write the decisions into this file.
2. Implement Tier 1 on arm64: function entry, OSR at loop headers, deopt, tests (the differential matrix against the VM) and an independent review.
3. Port Tier 1 to x86-64 and add the Windows executable-memory path.
4. Remove the two-runtime split if the idle overhead is zero.
5. Build Tier 2 and runtime PGO.
6. Rerun the full panel with interpreter and `bender-jit` columns alongside `--native`.
