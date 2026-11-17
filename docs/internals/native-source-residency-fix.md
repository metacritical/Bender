# Phase1: actual ordinary-source resident activation

**AI-authored implementation/tests; user-directed.** Baseline7645d666. This
is a correctness/coverage repair, not another performance run. Earlier frozen
weighted/SBCL/study records remain unchanged and keep their historical scope.

## Minimal change

`tools/native-numeric-loop.ben` permits serialized HASENVS metadata in its
allowed flag mask (`0x609cffff`→`0x60dcffff`) ONLY after the existing actual
empty-environment-list gate. No source flag is normalized or rewritten.
Required arity2/slots6/exact9words/constants/children checks remain. NEEDSENV,
HASCLOBITSET, FFI, variable arguments and unknown flags remain refused.

Why local: source compiler allocates an environment array for count0; malloc(0)
may return non-NULL. `bender_def_addflags` derives HASENVS from storage pointer,
while disassembly exposes actual count. A global producer change would alter
serialized flags/records, descriptor identities and legacy/image byte identity.
The matcher-local fix admits harmless storage presence without that broad change.
Independent strong read-only review accepted both production scope and tests.

## New source-path tests

- `test/fixtures/native-numeric-source.ben`: real unannotated weighted function
  plus true capture/own-captured-local/optional/vararg/shape negative sources.
- `test/suite-native-numeric-source.ben`: exact source operands, HASENVS on/off
  with empty env, all prohibited flags, actual nonemptyenv/children/constants,
  arity/slot/shape and genuine-source negatives. Default-off is also tested by
  ordinary suite discovery.
- `test/native-numeric-source-emit.ben`: full unmodified source disasm descriptor,
  exact flags/words fingerprint; on/off/unset processes.
- `test/native-numeric-source.c`: source-loaded functions (not asm reconstructed
  definitions); full flags/allwords identity, exact breakpoint rejection/debug
  stop, VM/generic/resident interruptedPC7 allslots+GC+resume, zero-trip signed
  zero and heap-root preservation. Fresh normal callgraph output publishes via
  native_init; source target lazy-attaches WITHOUT explicit registration.
- Targeted `BENDER_NATIVE_NUMERIC_LOOP_HOOK(2)` increments only when d equals
  the exact target source FuncDef AND the current frame function is that target.
  A generic executor entry counter alone cannot satisfy this witness.
- `test/suite-native-numeric-source.sh`: six-mode matrix, real callgraph/AOT
  emission and actual no-auto-PGO image output parity. Make target
  `test-native-numeric-source` registered under `test-executors`.

## Observed results so far

`make -j1 NATIVE_EXECUTORS=1 test-native-numeric-source` exited0. Evidence:
`/tmp/bender-native-source-D17m75HH/artifacts/native-numeric-source-IDbiVoGn`.

- budget1, budget2, portable dispatch, nointerrupt, ASan+UBSan all passed with
  **source flags0x60dc0000,9words,targeted resident hooks1**.
- Compile-time resident switch0 passed with **hooks0**, not merely lower counts.
- CLI resident-off/unset generated code byte-identical; full source identity
  fingerprints identical across all switch modes.
- Ordinary generated pipeline includes resident code; exact target source frame
  enters it via normal native_init/lazy attachment. This closes the earlier
  false implication from generic executor entries to resident activation.
- Actual --aot --native --no-auto-pgo image contains the region and prints11.25,
  byte-identical to interpreter. The image process itself is not hook-instrumented;
  targeted execution is separately proven in the same generated normal-pipeline
  C harness. These are distinct evidence, not conflated.
- Additional NONANBOX+portable budget2 build of the same source harness passed,
  again targethooks1.
- Emit-off golden gate passed492cases byte-identical against baseline7645d666;
  log `/tmp/bender-native-source-golden-off.log`, retained scratch
  `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/callgraph-golden-FKCEfM8a`.
- `make -j1 NATIVE_EXECUTORS=1 test` passed exit0:152helper summaries,
  31,423/31,423helper assertions,0helper skips; standalone source eligibility
  and alias tests passed separately; examples compile-only. Log
  `/tmp/bender-native-source-full.log`. No performance experiments were rerun.

Two preliminary eligibility-test mistakes (missing parenthesis, unsigned
0x80000000 used with signed-bit API) were fixed before the matrix; failure logs
are retained in `/tmp/bender-native-source-D17m75HH`. Explicit math declaration
and table rooting were corrected during independent review before compilation.
No benchmark size/source tuning or new performance trials were done.

## Proof boundaries and next phase

This proves source-input eligibility and exact original-word linkage for this
bounded region. Generic native registry does not compare environments_length
against a descriptor env count; do not claim arbitrary mutated unused env arrays
cannot attach. Actual capture-use bytecodes/flags and emitter env gates remain
excluded; no registry ABI change is part of this repair. Debug bit refusal is a
runtime exact-word/allowlist proof, not the decoded matcher alone.

Phase2 will make the EXISTING bytecode verifiably type-described (including
boxed/dynamic values) with per-PC facts, guards, effects and materialization.
There is no second Bender IR. LLVM SSA, if used, is backend output only. No new
backend or universal typed-loop claim follows from this activation repair.
