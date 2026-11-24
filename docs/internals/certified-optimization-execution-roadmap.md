# Certified Optimization Execution Roadmap

## Operating model

All implementation, source staging, adversarial review, correctness verification, and benchmarking are assigned to separate AI agents. No optimization may be promoted merely because it builds or benchmarks well. Every phase is fail-closed: a failed invariant, red differential test, unproven GC/fiber/FP contract, or ambiguous artifact provenance stops promotion and keeps the generic VM path authoritative.

The approved dirty tree is the starting snapshot. Work stays in the single registered worktree. Scratch experiments use unique `/private/tmp` roots. No push is permitted. Each logical commit must have a source-bound review and green focused gates before it is created.

# Phase A — Freeze and split the certified dirty tree

## A0. Preserve and exclude

- Record branch, HEAD, full status, diff, and source hashes before staging.
- Never stage `docs/internals/lang-standing/artifacts/`, its incomplete manifest, quarantined AOT evidence, empty `conv_build.md`, ignored `implementation_plan.md`, or temporary top-level plans unless separately approved.
- Use patch-level staging for mixed files; never use `git add -A`.
- After each commit, verify the worktree still contains all later-phase changes and no earlier feature was accidentally dropped.

## A1. Commit 1 — N3/direct-cfun containment and division quarantine

Include the direct-cfun API/runtime containment, reason-counter support required by it, ordinary-loop and main-region division VM boundaries, exact-bit division tests, main-region shape tests, and only their Make/Meson/amalgamation hunks.

Gates:

- Modular and amalgamated native build.
- `test-native-divide` in NANBOX/NONNANBOX configurations.
- `test-native-cfun-contained`.
- Main-region divide shape/parity gates.
- Intentional callgraph differences audited as division-boundary-only; after the commit becomes HEAD, callgraph golden must be byte-identical.
- `git diff --check`.

## A2. Commit 2 — Guarded callable-array reads, scalar audit, default-full barrier

Include direct guarded read0/read1 lowering, aliases and fallback tests, scalar store-materialization audit, and full-barrier default policy. Keep barrier elision experimental and default-off.

Gates:

- Array alias and emitted-shape/cache tests.
- Default/Q1/Q2 ladders and NONNANBOX ladder.
- Puti policy default/0/1 tests with GC verification.
- Scalar audit and native op-cost gates.
- Focused native differential cases and exact output.
- `git diff --check`.

## A3. Commit 3 — POSIX registry R0 and unsupported-platform refusal

Include the POSIX mutex-protected registry data layer, coherent snapshot retry, overflow/wrap poison, registry tests, explicit-registration compatibility, and fail-closed native executor gates for Windows and Plan 9. Exclude captured-state admission and withdrawn R1 entry gating.

Gates:

- Matching, late-duplicate, wrap, capacity, and concurrent stress tests.
- Fully instrumented TSAN matching/concurrency run.
- Private and known-call registration compatibility.
- Windows macro variants `BENDER_WINDOWS`, `_WIN32`, and `WIN32`; spoofed backend refusal; Plan 9 refusal.
- Build-mode transitions and `git diff --check`.

## A4. Commit 4 — Experimental captured numeric-state leaf

Include the default-off captured-state runtime admission, generator, production selection, stats, differential/admission fixtures, and only its build-list hunks.

Gates:

- Stage-A, admission, production, and randomized differential tests.
- Portable, NONNANBOX, ASan/UBSan matrix.
- FASTA exact output and observed commit count.
- Confirm default build emits no captured leaf unless explicitly selected.

## A5. Commit 5 — Analysis-only C0–C3 and hard-deny scaffolding

Include snapshot/analyzer/verifier stages, cross/mutant tests, zero-only strict-FP capability, and isolated non-authorizing binding model. Keep C0 in ordinary `make test`; C1–C3 remain explicit analysis targets. No emitter is integrated.

Gates:

- C0, C1, C2, and C3 suites.
- Strict-FP zero/state/mutant matrix.
- Binding-model equality/mutant tests and unconditional zero authorization.
- Search proving no production caller authorizes typed execution.

## A6. Commit 6 — Benchmarks, reviews, and certification

Include the six SBCL benchmark ports, comparison/audit fixes, curated benchmark and internal review documents, and final certification. Exclude imported artifact trees, incomplete manifests, and transient orchestration plans.

Gates:

- Frozen benchmark tuple check and offline audit against a retained result root.
- Documentation path/link checks.
- `git diff --check`.

## A7. Clean integration gate

After all six commits:

- Clean rebuild in modular and amalgamated modes.
- `make NATIVE_EXECUTORS=1 test-executors`.
- `make NATIVE_EXECUTORS=1 test-native-diff`.
- C0–C3 and platform refusal gates.
- Callgraph golden byte-identical against the new HEAD.
- Meson configure/compile/test where Meson is available.
- Clean `git status` except explicitly approved uncommitted exclusions.

# Phase B — Registry provenance and R1-v2 admission

## B1. Freeze provenance contract

Independently compare two designs:

1. Private per-VM provenance table with definition incarnation, lifecycle hooks, nonwrapping epoch, and mutation ownership.
2. Versioned opaque token or split public API separating trusted explicit attachment from registry-derived discovery.

The chosen design must preserve legacy `bender_native_register` behavior and define breakpoint, copy, unmarshal, sweep, address reuse, multi-VM, and raw-C mutation behavior.

## B2. Implement R1-v2 only after design GO

Gate every actual native body entry: ordinary trampoline, chain down/up, private dispatch, known call, outer/nested inline, and resume. Registry-derived entries require a fresh prospective snapshot. Trusted explicit entries require the approved provenance proof. Never hold the registry mutex during generated code, GC, callbacks, or longjmp-capable work.

## B3. Verify

- Per-route late ambiguity and poison tests.
- Cross-VM publication and stale-cache tests.
- Full TSAN concurrency.
- Existing explicit-registration fixtures.
- Native differential, build modes, sanitizer, and exact output.
- Actual Windows SRW validation on a real Windows SDK/toolchain before lifting the Windows refusal.
- Plan 9 QLock qualification or permanent refusal.

# Phase C — Runtime safety prerequisites for typed execution

## C1. Stage 0 ownership and pointer roots

Resolve parked VM register ownership, nested callbacks, fiber switch/teardown, setjmp/longjmp, cancellation, foreign longjmp, and pointer-bearing raw locals. Extend the bounded numeric fixture only after a design and adversarial review approve the scope. A diagnostic pilot requires a real entry handshake and enabled-private-path coverage.

## C2. Strict-FP qualification

Qualify one concrete toolchain/platform profile, initially preferably pinned Linux x86-64 SysV, scalar SSE2, NONNANBOX, round-to-nearest, gradual underflow, traps masked, no x87/LTO/vectorization/libm in typed regions. Otherwise keep `bender_native_strict_fp_caps()` at zero.

## C3. Release gate

Typed code generation remains blocked until independent GO exists for Stage 0 root publication, live identity/provenance, entry admission, and at least one strict-FP profile.

# Phase D — Bounded U1 typed residency

## D1. Live binding

Implement exact live definition incarnation and immutable contract binding with per-instance environment guards. No copied-model equality may authorize execution.

## D2. Emitter

Emit only independently verified C0–C3 contracts. Preserve pre-operation guards, full raw pre-state publication, original-PC fallback, source-PC poll semantics, and one ordered FP operation. U2 and unsafe raw-call work remain quarantined.

## D3. Verification and benchmark

- Three-way VM/generic/typed differential.
- Arbitrary-PC entry, loops/joins, poll schedules, GC/fiber growth.
- NANBOX/NONNANBOX and ASan/UBSan.
- Exact output.
- Paired alternating `n-body` benchmark against generic Bender and SBCL, with frozen artifacts and bootstrap confidence interval.
- Promotion requires correctness GO and statistically significant improvement; otherwise remain opt-in.

# Phase E — High-impact workload optimizations

## E1. Fannkuch

Profile and design native call continuation for `count-flips`, then evaluate specialized numeric arrays with alias/mutation/FFI/GC/fallback contracts. Measure exact dynamic boundaries and paired speedups.

## E2. Binary trees

Run scratch-only frame-fill ceiling and allocation attribution. Choose recursive `lds` eligibility or two-slot coallocation only from measured evidence. Never ship nil-fill shortcuts without semantic proof.

## E3. TTFX/SBCL kernels

Assign ownership of the existing SBCL port, instrument allocation/GC, and build P1 easing, P2 motion, P3 batched motion, and in-memory ANSI frame kernels. Maintain shared correctness fixtures and paired measurement.

## E4. Deferred work

Do not start G4 table barrier elision until G2 GC is independently forward-ported. Do not reconsider immediate array barrier elision without full GC-mode certification. Do not implement poll-loop remnants without workload profiles.

# Promotion and reporting rules

- Every implementation has a different adversarial reviewer and verification owner.
- Every benchmark uses exact output, immutable artifacts, activation proof, alternating paired trials, and confidence intervals.
- Every unsafe or inconclusive candidate is rejected, default-off, or hard-refused.
- Before any ABI change or default-on flip, pause and request explicit user confirmation.
- No push is performed without explicit user instruction.