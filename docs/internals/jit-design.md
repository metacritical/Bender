# JIT backend feasibility and design

**AI-authored design and probes, under user direction.** Research snapshot: Apple M2 Pro, arm64 macOS 26.6.2, Apple clang 21.0.0; exact inventory is in [jit-probes/commands.json](jit-probes/commands.json). This is J1, **not an implemented JIT**. No runtime source changes, throughput measurements, or benchmark timing were performed here. The only workload executions were tiny, untimed correctness checks. Other agents may be changing neighboring compiler code concurrently; source references describe the initial inspected contracts at `6eff9d0d1ab91fb20b7ee5702d8e3f388137f6e7` unless stated otherwise, not a promise that line numbers never move. `jit-probes/executor.c` preserves the exact measured emission independently of subsequent emitter edits.

## Decision

Implement **J3 with an opt-in clang subprocess → shared library → runtime registration backend**, one native tier, whole-function VM-frame executors, `BENDER_JIT=clang`. Use strict FP and initially `-O3`, retaining the current C emitter and its generic fallback. The measured ~109 ms compilation is material: compile only sufficiently hot functions asynchronously, never block initial load or claim that every call amortizes this cost. This is the least semantic/backend duplication on the path to the user's **SBCL-class speed objective**, not evidence that JIT compilation alone attains it.

Keep **AOT and JIT as equal long-term modes**, with inference, guards, certificates and region lowering shared. iOS/no-JIT products use AOT plus the interpreter, not an attempted entitlement workaround. This follows the user's direction recorded in `docs/internals/aot-phase3-plan.md:3-5,18-25`.

TinyCC is a viable **future experimental fast compilation tier**, not a drop-in backend: the tested local build produces working ARM64 code, but requires poll/header compatibility, removal/relocation of generated TLS and explicit symbol binding, and emits substantially more static instructions. LLVM ORC is available and materializes the real executor, but does not consume C by itself, adds a substantial dependency and currently needs a TLS strategy. Direct ARM64 remains an offline baseline, not a production-ready JIT.

## 1. Feasibility: measurements and limits

### Protocol and retained evidence

The existing input is `/tmp/aot-final-vozyfvom/mandelbrot/best/image-native/native.c`, the final rebenchmark's best arm (PC0 split, certified region, visible polls). It contains **one descriptor**, for a 23-word/11-slot executor, including PC0 and generic-resume clones. `jit-probes/input.json` records source and extracted-unit hashes. `probe.py` extracts the exact prefix through that descriptor and adds one exported descriptor getter, omitting image initialization/report glue. No arithmetic or control-flow emission is rewritten. The original C and derived unit are retained beside these probes for reproduction if `/tmp` disappears.

- [probe.py](jit-probes/probe.py), [commands.json](jit-probes/commands.json), [summary.json](jit-probes/summary.json): three sequential compile+link trials at each clang level, no excluded warmup, no executions in those intervals. Clock includes compiler process startup, headers, optimization, assembler, linker and default linker signature; excludes emitter, loading and registration. Small sample, cache/scheduler noise, no confidence intervals or compiler-level speed ranking.
- [extra.py](jit-probes/extra.py), [extra-commands.json](jit-probes/extra-commands.json): SDK/header failures and code-signing/MAP_JIT checks.
- [backends.py](jit-probes/backends.py), [backend-commands.json](jit-probes/backend-commands.json): actual libtcc API extension checks and ORC initial failure.
- [final.py](jit-probes/final.py), [final-commands.json](jit-probes/final-commands.json): ORC with the existing telemetry-off switch, control-code disassembly and a loader failure retained rather than hidden.
- [tcc-shim.py](jit-probes/tcc-shim.py), [tcc-parity.c](jit-probes/tcc-parity.c), [tcc-shim-commands.json](jit-probes/tcc-shim-commands.json), [parity.json](jit-probes/parity.json): requested probe-only portability control, real in-memory compile/relocate and untimed 16×16 PBM parity. Earlier failed attempts are retained in `tcc-shim-*-commands.json`.

Reproduce from the repository root, in order: `python3 docs/internals/jit-probes/probe.py`, `extra.py`, `backends.py`, `final.py`, `tcc-shim.py` (each trailing name denotes the same directory). These scripts overwrite their own output logs and `/tmp/jit-probe` compiler products. They do not install packages or change runtime sources. Do not run concurrently with host timing studies.

### Backend table

Static counts below are **whole hot executor symbols**, including guards, polls, entry/exit and spills, not dynamic instructions per iteration or isolated arithmetic-loop counts. The offline [audit.py](jit-probes/audit.py) / [audited-counts.json](jit-probes/audited-counts.json) excludes 23 trailing jump-table data words that Apple otool decodes as UDF in each telemetry-on resume; the initial summary is retained unchanged. LLVM objdump separately labels the equivalent table in the telemetry-off object. Do not convert their ratios into speedups. No runtime performance conclusion is drawn from them.

| Backend | Availability on this host | Compile latency per executor | Code-quality proxy | Platform risk / decision |
|---|---|---|---|---|
| libtcc in-memory | Not installed by brew; locally built existing Goose-vendored ARM64/Mach-O TinyCC under `/tmp`, no system installation | Exact unmodified best unit fails; probe-compatible unit **9.078 ms median** (10.025, 8.438, 9.078), relocate **0.028 ms median** (.036, .028, .026), excluding emitter and compiler init | Telemetry-off best PC0 **1,851** vs clang O2 **435** static instructions; resume **1,315** vs **318**; helper calls extra. Tiny PBM parity passed | Generated TLS unsupported in in-memory runner; poll atomic builtin gap; SDK/symbol ABI and hardened executable memory work. Not v1 default |
| clang subprocess → dylib | Apple clang/SDK installed; all 9 compile+links succeed | O1 **114.959 ms** [196.103,114.959,108.560]; O2 **110.150 ms** [107.565,144.893,110.150]; O3 **108.786 ms** [108.786,107.549,111.055] | Unchanged telemetry-on source: PC0/resume O1 **768/534**, O2 **732/550**, O3 **734/563**; current AOT compiler path, not a new optimizer | SDK/toolchain required, filesystem/process overhead, signing/library validation. Recommended v1 on supported desktops |
| LLVM ORC in-process | LLVM **23.1.4**, `llvm-config`, headers/libraries present; real executor tested | Telemetry-off optimized bitcode parse+add+materialize **13.804 ms median** [58.778,13.804,13.374]; init [4.156,1.481,1.317] ms. **Excludes C frontend**: frontend process [331.183,65.913,64.956] ms (see raw log for authoritative values) | Same C→LLVM optimization family; no new standalone ORC instruction-quality comparison claimed. Prior offline LLVM/C regions have equal symbol counts | **161 MiB** installed monolithic dylib (not an incremental app-size estimate); C requires Clang frontend or new lowering; telemetry-on TLS helper unresolved. Defer |
| Direct ARM64 bytecode emission | Existing `tools/native-backend-arm64.ben`; bounded offline region prototype only | **Not measured / no usable per-executor JIT latency**; prototype emits assembly text and uses an assembler, not executable-memory bytes | Prior recorded C/LLVM **106/134/105/94** vs ARM64 **147/185/141/128** static region instructions; historical, not this executor | Register allocator, instruction encoding, relocations, cache/signing/W^X, ABI/unwind and other architectures still needed. Not v1 |

The ORC frontend numbers must be read as separate observations, not summed medians representing an in-process Clang implementation. Successful materialization verifies symbol resolution, not VM semantics. `final-commands.json` is authoritative if formatting/rounding differs.

### TinyCC: what works, what does not

The Goose-vendored source builds in ~3.31 s as a one-time local compiler build, plus ~134 ms for its driver. These are **not JIT compile latencies**. `tcc -v` reports `AArch64 Darwin`; its intermediate `-c` output is ELF AArch64, even though the selected final target is Mach-O. LLVM objdump can inspect it; Apple otool cannot. Source provenance and Goose's local Apple ABI/conversion fixes are in `tmp/goose/third_party/tinycc/README.md:1-44`; that copy, not an untested upstream or Homebrew package, was measured.

The tested C surface is concrete:

- `__attribute__((noinline))` and `static inline` compile/relocate. This does **not** imply optimizing inlining: TinyCC still emits separate NaN-box helper symbols.
- `math.h` parses after adding the SDK's `usr/include`; math symbols must be explicitly bound to the host (`sqrt` probe without binding fails relocation). The executor needed `fegetround`, `memmove`, `memcpy`, `memset`, and Darwin's `__isnand` spelling bound to host equivalents, as well as Bender runtime helpers.
- `__builtin_clz` becomes an unresolved external in the isolated test. The actual visible-poll header uses `__atomic_load_n` / `__ATOMIC_RELAXED` (`src/include/bender-native-poll.h:22-40`), which fails the unmodified best executor. A **probe copy only** replaces that aligned relaxed atomic read with a volatile word read; it is an AArch64 experiment, **not a portable C atomic implementation or approved runtime patch**. [poll-shim.diff](jit-probes/poll-shim.diff) records it. Production should use a reviewed compiler-portable helper/opaque poll path instead of weakening atomics globally.
- `_Thread_local` and GNU `__thread` parse, but relocation fails with `thread-local storage not supported with -run`. The emitter declares TLS counters **outside** the telemetry conditional (`tools/loop-executor.ben:472-476`); telemetry-off alone is insufficient for libtcc. For the successful probe only, telemetry is off and `BENDER_THREAD_LOCAL` expands to empty. Those unreferenced private counters then have no semantic role; **do not use that override on a threaded runtime**. A real backend must suppress unused counter declarations or access VM-owned TLS through host helpers. The runtime itself keeps its ordinary host-compiled TLS.
- Clang-preprocessing all SDK headers does not solve portability: TinyCC rejects an SDK availability attribute's version token in that output. A curated prelude/header interface is preferable.

With these explicitly scoped changes and symbol bindings, in-memory compilation and relocation succeed; the resulting executor runs a tiny 16×16 bitmap through a real Bender frame and capture. The two executor variants and the interpreter produce identical 41-byte PBMs, SHA-256 `8560a9f45ef36c9d5d15f5024ad4c91a322a4b373d675d163f6cf51f54d5b141`. This is **bounded correctness**, not proof of all PCs, interruption, FP environments, GC or general TCC ABI correctness. All earlier failing controls remain recorded.

### LLVM and direct emission

`orc.cpp` initializes the native target and LLJIT, loads the existing Bender runtime, adds the actual optimized executor bitcode and materializes its getter. Telemetry-on fails `___emutls_get_address`; the existing telemetry-off compilation succeeds. Supporting ORC TLS is an integration requirement, not evidence that ORC cannot target Darwin. ORC itself does not parse C: embedding Clang/libclang-cpp retains frontend cost/dependency, and bypassing C needs a new general lowering. The existing LLVM emitter is narrowly original-PC region lowering, not a whole-function replacement (`tools/native-backend-llvm.ben:1-10`). No warmed in-process frontend latency is invented.

Existing direct ARM64 code uses canonical state loads/stores and no register allocator (`tools/native-backend-arm64.ben:1-3,19-31,63-75`). It emits textual assembly, not a complete runtime assembler/linker. The prior backend comparison explicitly limits its integration to header-entry offline regions, excludes full arbitrary-PC production integration and records no demonstrated LLVM win (`docs/internals/native-backend-comparison-results.md:1-22,58-74,141-182`). Its historical elapsed ratios are not remeasured here; the size table above is attributed historical evidence. Static instruction counts do not establish future JIT latency or rule out a better direct backend.

## 2. What Goose actually does

`docs/internals/goose-derived-design.md:1-60` concerns memory ownership/stacks and transferable code-generation optimizations; it does not establish a Bender-like hot-code JIT. The actual checked-out Goose implementation **does** embed libtcc: without `-o`, it generates the program's C, compiles it in process with `TCC_OUTPUT_MEMORY`, supplies runtime/package symbols, relocates, finds `main`, executes it, then deletes the compiler state (`tmp/goose/src/jit.h:1-5,41-97`). Its CMake selects ARM64 and Mach-O (`tmp/goose/cmake/libtcc.cmake:18-36`).

This is **compile-and-run of the generated whole program**, not evidence of interpreter hot counters, observed-type tiering, deoptimization or OSR. Goose's own note acknowledges TLS refusal, uncached compilation and least-exercised Apple Silicon support (`tmp/goose/docs/design/jit_backend.md:115-138,162-175`). Reuse the idea of a small embedded C compiler only after Bender-specific ABI, TLS, precision, polling and platform validation—not Goose benchmark claims.

## 3. Runtime architecture: reuse the frame contract, not a second VM

### Existing contract versus proposed work

1. **Descriptor identity and installation exist.** `BenderNativeCode` carries an executor, exact original words, primitive/opaque constant descriptions and allowed-entry bitmap, with no GC pointers (`src/include/bender.h:1339-1367`). Registration runs exact structure plus bytecode verification (`src/core/native_registry.c:55-87,145-190`). Registry keys are prefilters, never authority; registry insertion advances generations/epochs (`:221-244,267-295`). Revalidate immediately before installation because compilation may race bytecode edits/debug changes. A mismatch discards the job and stays interpreted.
2. **Fallback already is a simple deoptimization ABI.** Executors write the original bytecode PC and return `BENDER_NATIVE_VM` on guard failure or an unexecuted boundary (`tools/loop-executor.ben:558-560,952-975`). VM entry commits the fiber frame, runs the trampoline and reloads PC, slots and function, including a changed frame (`src/core/vm.c:400-453`). No machine-register stack reconstruction is needed if native state is materialized before every observable exit. Preserve allocation/GC boundaries and strict FP semantics; do not call arbitrary runtime services while unrooted pointers live only in registers.
3. **PC0 and generic resume are deliberately different paths.** The bounded clone keeps generic arbitrary-PC dispatch intact, choosing PC0 only when the incoming PC equals the original bytecode base (`tools/native-pc0-entry.ben:59-82`). Certified resident lowering is placed in the PC0 clone by this implementation (`:34-41,54-77`); arbitrary-PC generic entry does **not** mean the resident optimized loop can be entered at every PC. Descriptor entry masks still control actual VM admission (`src/core/native_registry.c:262-265`; `src/core/vm.c:424-428`).
4. **Certificates are checked, not trusted hints.** The proof binds CFG/facts/guards, original poll edges, materialized slots and original-unexecuted failure PCs; verification freshly reproves and compares the candidate (`tools/native-region-proof.ben:125-142`). The region emitter verifies again and checks guard/failure correspondence (`tools/native-region-emit.ben:27-31`), copies resident state before fallback/polls and capture reads (`:44-56,69-90`). Reuse this proof/emitter pipeline for both AOT and JIT; future entry points need their own proven materialization and guards.

### Where the Bender emitter runs

**It can run in process; a C rewrite is not required.** `bender_disasm` exposes decoded instructions, exact words, flags, slots, constants and environments from a live funcdef (`src/core/asm.c:1078-1100`). `tools/loop-executor.ben:445-485,978-991` takes that descriptor-shaped value and returns C; it does not intrinsically require source re-parsing or AOT image serialization. The existing AOT driver supplies selection/linkage/profile context (`tools/callgraph-executors.ben:124-140,398`; `tools/callgraph-native-lib.ben:315,398`). A JIT driver must provide those inputs conservatively and create a small translation unit plus exported descriptor getter, not invoke the whole image builder for each hot function.

Proposed J3 sequence:

```
interpreter call/backedge sample -> hot candidate
  -> owner-VM safe point: root function, snapshot disasm + identity + observations
  -> lazily load Bender emitter modules in owner VM; emit one conservative executor
  -> enqueue immutable C + ABI/compiler flags + bytecode identity (no VM pointers)
  -> compiler subprocess writes private dylib; completion notification only
  -> owner-VM safe point: dlopen, ABI check, exact matches, install descriptor
  -> next PC0 or permitted original-PC dispatch enters native; exits return to VM
```

Lazy loading preserves cold startup; emitter execution allocates and may GC, so run only with the normal VM root discipline and no borrowed stack pointers across it. A management fiber can yield between jobs, **not preempt an arbitrary emitter call or make blocking clang/dlopen asynchronous**. The shared module caches/environment-variable options need a frozen per-session configuration. A future dedicated compiler VM/lane must receive a copied pointer-free descriptor and revalidate on return; never run Bender bytecode concurrently in a foreign thread against a live owner's heap. In-process libtcc or ORC could later consume the same immutable output on a worker thread, but requires library thread-safety and memory-policy work.

For v1, a compiler subprocess is the isolation boundary: bounded job count, timeout, private mode-0700 directory, no shell interpolation, fixed compiler/flags, output/size limits and error backoff. Failed jobs are advisory and must not terminate user execution. Use trusted tool modules and installed headers matching the running ABI; never let profile strings inject C/shell syntax. Document the supported external compiler requirement.

### Concurrency: registration is not already atomic

Do **not** call `bender_native_registry_add` from the compiler thread. The registry is mutable process-static arrays/counters, and `native_code` is an ordinary pointer (`src/core/native_registry.c:209-219,267-292`; `src/include/bender.h:1597-1611`). Explicit registration even clears the old pointer before verification (`src/core/native_registry.c:176-185`). These are not an acquire/store protocol or a lock-free hot-swap API. Lazy lookup refuses multiple exact matches (`:319-337`), so appending identical speculative versions would break attachment.

J3 should initially restrict compilation/installation to the main owner VM with **no simultaneous multi-lane native installation**. Compiler workers only return immutable artifacts. Drain completion queues at interpreter safe points, never asynchronously inside an executing native region. Existing active frames retain their current code until returning to a normal boundary; no patching instruction bytes or rewriting their PCs is necessary. Keep installed dylib handles/descriptors alive until process exit, eliminating unload-after-call and cross-thread reclamation hazards.

Before enabling multi-lane JIT: introduce a dedicated `jit.c`/header subsystem (not growth of oversized `vm.c`), synchronized registry updates and a defined global/owner epoch protocol. Prefer immutable registry snapshots acquired by each VM at a coordinated safepoint; alternatively make **all** descriptor reads/writes and lifetime rules explicitly atomic, with acquire/release and invalidation ordering. Atomically storing one pointer is insufficient for the current buckets, generation and validation caches. Shared/immutable funcdefs need an owner-independent side table or coordinated safepoint protocol, not foreign-heap mutation. Version selection must be explicit, with at most one selected descriptor per identity; retain older code while any frame may execute it. These are future correctness gates, not existing features.

### Hotness and type feedback

Existing `BENDER_NATIVE_STAT_*` exposes aggregate interpreted calls/dispatches, native exits/continuations and allocation/GC work (`src/include/bender.h:1562-1583`), useful for reporting and checking whether compilation removes work—not a per-function hotness map. Generated executor counters are per-function TLS, but exist only **after** compilation (`tools/loop-executor.ben:472-476,499-528`); work-profile is an exit snapshot of compiled rows, not an online scheduler (`tools/work-profile-template.c:1-10,23-46`).

The optional PGO collector already samples parameter/return masks, values/shapes, per-PC edges/receivers/callees and call counts (`src/core/vm.c:1075-1103,1460-1502,1522-1534,1821-1826`). Reuse its semantics and serialization vocabulary. Do **not** simply turn the heavyweight full profile table on forever: some native call/inline paths explicitly refuse active profiling (`src/core/vm.c:513-515,638-642`). Add cheap, opt-in saturating call/backedge counters in a JIT side table, sampled type masks in short windows, and bounded memory. Counters must cover direct fiber-root invocations too (`src/core/vm.c:1811-1818`). No always-on overhead when the JIT build or runtime option is off.

Initial policy values are **tunable design guesses**, not measured optima: enqueue at 1,000 calls or 10,000 taken backedges, one job at a time, require supported region work and reject repeated failures for the same identity. Large functions need a higher budget; cap compilation/code-cache bytes and use exponential retry delay. Since the backend costs ~0.11 s per job, cold/short-lived functions and VM-boundary-heavy code should stay interpreted. Later use observed native-op/exit ratios and estimated remaining calls to decide profitability. A single long-running loop requires backedge hotness, not just calls.

Track T facts should use **one sidecar schema** for AOT and JIT, keyed by exact bytecode/constant/ABI/FP/guard-schema identity, not source name or address. Observations are proposals, never proofs. Infer to a fixpoint over available call edges, widen polymorphism to generic, and guard every dependency at entry, call return, capture read and speculative receiver/callee access as appropriate (`docs/internals/aot-phase3-plan.md:18-20`; proof obligations above). Wrong observation means fallback at the original unexecuted PC with all live slots materialized, never wrong results. J3 starts with the current guarded emitter rather than implementing a new speculative optimizer simultaneously.

### OSR: two distinct milestones

The present VM checks `vm_native()` in ordinary dispatch (`src/core/vm.c:126-133,421-453`); installing a descriptor can therefore enable **generic native entry into an existing frame at a permitted nonzero PC** without restarting the function. Polls preserve the original PC when interrupted (`tools/loop-executor.ben:962-965`). This is the usable frame/PC foundation for OSR.

It is not yet optimized resident-loop OSR: the proof-backed specialized body is PC0-only, and a completion queue must actually be drained while an interpreted long loop runs. J3 needs a cheap completion/safepoint hook at an existing taken-backedge poll, then enters generic resume at the next permitted dispatch. A native region already running sees new code only after exiting/returning, never via an asynchronous switch in the middle of an instruction. Later add a certified loop-header entry with guards for all live inputs/captures and reprepare resident state from the boxed frame. Do not jump from an arbitrary poll directly into `R<header>` using facts established only at PC0.

## 4. Platform and build model

### Apple Silicon macOS: two mechanisms, different permissions

The [platform.c](jit-probes/platform.c) experiment maps two ARM64 instructions returning 42, toggles `pthread_jit_write_protect_np`, invalidates I-cache and calls them; separately it loads a fresh clang dylib returning 42. `extra-commands.json` and `backend-commands.json` retain exact signing commands/results.

| Host signing/entitlements tested | Fresh linker-ad-hoc dylib via dlopen | MAP_JIT + thread write-protection |
|---|---|---|
| Ordinary clang-built CLI, no hardened runtime | **Works**, answer=42 | **Works**, answer=42; write protection supported=1 |
| Hardened runtime, no exception entitlement | **Fails**, different Team IDs/library validation | **Fails**, mmap EINVAL |
| Hardened + `com.apple.security.cs.allow-jit` only | **Still fails**, Team IDs | **Works**, answer=42 |
| Hardened + `com.apple.security.cs.disable-library-validation` only | **Works**, answer=42 | Not tested in this entitlement configuration |

Removing the dylib signature makes even ordinary CLI `dlopen` fail with **missing code signature**. Apple clang's linker already adds an ad-hoc signature; “fresh file” does not mean “unsigned”. No test here used `allow-unsigned-executable-memory`; it was **not needed** for the measured successful library-validation-exception route. Developer-ID/team-signed application distribution and App Sandbox/App Store acceptance were not tested. A future product must explicitly decide its signing/security policy; do not automatically grant broad entitlements or claim `allow-jit` permits arbitrary dylib loading. Signing each generated library with a matching team identity is not a reasonable default assumption for end users.

A clang/dlopen JIT avoids **implementing our own writable code cache**, not OS code-signing policy. For future in-memory backends, keep MAP_JIT in a dedicated allocator, toggle write protection per thread only around trusted writes/relocations, never execute while writable, invalidate instruction cache, preserve entry alignment/ABI and retain code for readers. The tested TinyCC runner uses `mprotect` (`tmp/goose/third_party/tinycc/tccrun.c:315-330,471-505`), not the tested hardened MAP_JIT allocator; the ordinary-host success does not certify that path under hardened runtime.

### Linux and no-JIT targets

Linux was **not available on this host**, so no Linux executable-memory latency or permissions claim is measured. Design for anonymous RW allocation followed by RX `mprotect`, not permanent RWX; clear I-cache on architectures that require it. SELinux, seccomp and filesystem mount policy can block mapping/loading/process creation; keep interpreter/AOT fallback. A shared-object backend delegates relocation/cache mapping to the loader, but still needs exported runtime symbols, correct PIC/TLS and matching ABI.

Introduce proposed `BENDER_JIT` build feature default-off, distinct from existing `BENDER_NATIVE_EXECUTORS`. Compile the new queue/compiler/loader, env-option handling and counters **out entirely** for iOS/no-JIT builds; the build system should reject enabling it there. `BENDER_NATIVE_EXECUTORS` remains usable for linked AOT descriptors (`src/include/bender.h:1339-1341`; `src/core/vm.c:454-456`). Do not equate disabling JIT with disabling AOT. An unset/unsupported runtime `BENDER_JIT=<backend>` must leave the fast-loading interpreter unchanged and explain refusal once, not attempt code-memory syscalls.

## 5. Stages, gates and exclusions

### J2: review before runtime changes

- Agree on the main-owner-VM restriction, completion safe point, identity/ABI versioning and retained-code lifetime. Confirm emitter data is copied/rooted and no foreign heap pointers reach compiler jobs.
- Decide desktop signing policy explicitly. Establish ordinary and hardened configuration tests; retain AOT-only builds as first-class CI.
- Freeze minimal whole-function translation-unit generation and unsupported-function refusal behavior. Reuse exact matching and proof verification, not C source string heuristics.

### J3: deliberately small prototype

1. **One backend/tier:** opt-in `BENDER_JIT=clang`, existing whole-function C executor with generic boundaries; no native-to-native inlining expansion or speculative version chains. Conservative eligibility and telemetry for diagnostics. Lazy emitter initialization only after hotness threshold.
2. **Pipeline and lifetime:** cheap call/backedge samples, owner-VM snapshot/emission, one subprocess compile job, completion at a safe poll, dylib getter plus ABI check, exact registration; keep handle forever initially. Refuse multi-lane JIT installation until synchronization is proven. Errors/timeouts/out-of-space fall back normally.
3. **Differential tests before performance:** interpreter/AOT/JIT exact values, outputs and error PCs; force compilation mid-function and before/after loops, arbitrary allowed PCs, failed type/capture guards, GC at boundaries, yield/resume/quantum/auto-suspend, debugger mutation during compile and before install, stale/duplicate completions, source/constant identity collisions, missing toolchain/signing denial and JIT-off builds. Check frame slots at every firing poll/exit, including aliases; FP signed zero, subnormals, nonfinite values and rounding modes. Run emit-off golden and full native suites. Test no-JIT iOS-style compile exclusion without executing JIT syscalls. No correctness claims from PBM alone.
4. **Stop for independent strong review**, especially new VM hooks, roots, synchronization, invalidation and unloading policy. No automatic performance tuning while correctness gates are red.

### J4 and later

Only the host-timing owner should measure cold load, emitter/front-end/backend/link/load costs, time-to-native, steady-state and total elapsed on all five programs against interpreter/AOT and Track L references; disclose compilation overhead separately and in total. Existing final rebenchmark reports that the selected resident/PC0/poll transformations only activated on Mandelbrot (`docs/internals/aot-final-rebench/report.md:1-29`). A JIT backend will not automatically fix coverage, VM boundary frequency, allocation, representation or call linkage.

Then share Track T inference and guarded specialization, add proven loop-header OSR, synchronize multi-lane installation, add a bounded code cache with explicit safe reclamation, and reevaluate TinyCC or ORC on measured warm-up/quality tradeoffs. TinyCC's ~9 ms frontend versus clang's ~109 ms compile+link makes it interesting, but the intervals differ in scope and its larger code may give back compilation savings in long-running code. Establish that tradeoff with runtime measurements later rather than guessing.

**Do not do in v1:** rewrite the emitter in C; invent a second semantic IR; treat names/profile samples as identity proof; eliminate guards because a sample was monomorphic; remove poll/frame materialization; assume arbitrary-PC entry inherits PC0 facts; asynchronously mutate the registry; unload executing code; install native descriptors across lanes with one unsynchronized pointer write; replace a mature optimizing backend with the canonical-memory ARM prototype; make LLVM/TinyCC compulsory dependencies; promise iOS JIT or SBCL parity; turn a compile-only size proxy into a throughput claim.
