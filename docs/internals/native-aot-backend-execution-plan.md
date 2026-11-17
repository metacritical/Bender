# Native AOT regions and backend comparison

**AI-authored execution; user authorized proceeding.** Standing objective: ordinary source must reliably reach correct unboxed AOT regions before comparing C/Clang, LLVM IR and direct ARM64 AOT on equivalent regions. No JIT, unchecked hints, weakened polls, speculative global toolchain changes or push.

## Phase 1 — completed: ordinary source resident eligibility
1. Inspect current HEAD/dirty work and reproduce HASENVS-on-empty-environments mismatch, including flags/words/source identity and negative real captures.
2. Independently review smallest sound fix (metadata producer versus conservative matcher based on actual counts). Keep runtime layout/opcode numbering unchanged; preserve unrelated work and frozen measurements.
3. Add source-AOT resident activation witnesses (resident hook, not generic executor entries) and negative capture/shape/flag/debug cases; retain failclosed behavior and kill switches.
4. Run focused/native/resume/GC/debug/portable/sanitizer gates and source deployment verification. Record source/descriptor/region identity separately; no performance retiming of frozen experiments.

Phase1 integrated as7ece7333: matcher-local HASENVS acceptance with actual zero environments, ordinary source target hook proof, six-mode+NONNANBOX/AOT,31,423full assertions and492off golden. Historical study results remain frozen.

## Phase 2 — active: make existing bytecode fully type-described and verifiably typed
**User direction: no separate Bender IR.** Evolve the existing bytecode and its verification/type information into the single shared representation consumed by interpreter, optimizer and AOT backends. Start with explicit per-PC operand/result types (including boxed/dynamic types), guard-established refinements, effects, CFG joins, liveness and materialization maps indexed by original bytecode PCs. A dynamic value must remain honestly boxed/unknown; fully typed does not mean pretending every value is a number. Hints and PGO select candidates but do not establish unchecked proof. Current guarded NUM words may call methods and return arbitrary values, so preserve their semantics; introduce proven/unboxed operation contracts only with explicit verifier rules and separately reviewed compatibility. Build a bounded f64 subset first, extend types incrementally, and lower the same verified bytecode contract through C. No separate serialized or compiler-native instruction language and no independent Bender SSA IR. LLVM's required SSA is only backend output, not another source of Bender typing truth. Preserve bytecode width/numbering unless the user explicitly approves a future format change after design review. No generalized claim until ordinary source activation and observable state proof pass.

M1 implemented: original-PC semantic contracts, bounded single-backedge conditional verifier,387adversarial tests, existing weighted emitter requires exact verified guard contract. Final full suite31,810assertions/153summaries, source6mode+NONNANBOX/AOT and492off golden passed. This is a proof foundation, not all-program fully typed/unboxed execution or new generic-loop coverage. Details: typed-bytecode-verification-results.md. Next Phase2 slice is separately reviewed verifier-driven forward-diamond scalar-loop lowering.

## Phase 3 — equivalent backend prototypes
C/Clang reference, verified LLVM IR if toolchain available, direct ARM64 static assembly/object. Same region/guards/FP/poll/ABI/fallback contract. Inspect actual machine registers/spills. Inline asm only optional narrow diagnostic, not main architecture. New modules <500lines preferred; no oversized-file subsystem growth.

## Phase 4 — measured bake-off
Freeze new distinct inputs/IR/flags/binaries/protocol before trials. Do not rerun frozen S5 or retroactively relabel prior synthetic weighted results. Prove activation/outputs; preserve exact byte ranges, hot-path/static counts, guards/polls/spills, allocations and raw paired observations. Separate startup/ABI/processPMU from inner execution. Independent audit; report ties/regressions honestly.

## Phase 5 — select and integrate
Choose based on coverage/code quality/performance/complexity/portability evidence; retaining C is acceptable. Wire fallback/switches/tests/build/install, run serial normal/native/AOT/lane/GC/debug/portable/modular/qualified sanitizers applicable, review exact scope, commit under existing user integration authority, no push. Overall broader optimization goal remains incomplete.

## Baseline and constraints
Integrated7645d666 contains four guarded aliases and one experimental exact weighted recognizer. Current source flags0x60dc0000 include HASENVS due malloc(0) nonNULL; matcher0x609cffff rejects. Earlier1.864x measured flags0 assembled descriptor only; ordinary source AOT resident was not proven. Six-case coverage census found0additional normal kernels/executors/resident matches. Preserve raw studies/unrelated root plans. Existing generic optimizer overload/CSE/signedzero debt is not silently fixed here. No opcode widening, ABI changes or runtime executable-memory generation.

## Execution discipline
Delegate independent analysis/testing in parallel; strong review for compiler/native/GC/ABI/poll semantics. One owner per file. Coordinate builds centrally; no performance concurrent with builds. Current action is Phase1 investigation/review, not LLVM or direct assembly yet.