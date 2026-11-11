# Guarded native LENGTH: AI-authored N1 verification

## Scope and commits

User-directed Goose optimization mission; this is the agent-implemented **native N1 increment only**, not completion of ordinary-VM allocation optimization. Source commit `4bbc4cb6b2c6e9df7e01ff82a3a3da01fe741e34` adds guarded builtin LENGTH to existing mixed native regions. No runtime/header/native ABI/eligibility policy/array implementation changes. Abstract and invalid receivers continue in the VM at the original PC before callbacks or destination writes. Eight builtin cases snapshot the full16-bit source before aliasing destination commit, then record successful original-PC retirement.

Source commit files: tools/loop-executor.ben; test/native-length-emit.ben; test/native-length-differential.ben; test/c/test-native-length.c; test/c/test-native-length-differential.c; test/suite-native-length.sh; test/n1-runner.py; test/n1-runner-negative.py. Shared test/c0-fixture-source.py was already tracked and is unchanged. Untracked Phase A test/g3a is deliberately excluded. User files untouched. No push or master integration.

Emitter SHA256 `cef4909514a07e35786194aa0a7a7d2fab7f15347ffd1c3bd9ff092f39e70e52` remained frozen throughout independent review and all accepted gates. Exact input manifest, command journals, configuration manifests, selected outputs and failures are retained in `bench/results/native-length-4bbc4cb6/`. Large generated binaries/caches/raw logs remain at paths recorded there; the evidence manifest hashes them rather than committing generated executables.

## Verification matrix

All work ran serially, no competing measurements, no timings/speedup/allocation claims.

| Phase | Meaningful verification | Result |
|---|---|---|
| Normal | source-fresh `make -j1 all`, explicit lane0; fail-fast **make-test-equivalent**,143 .ben suites+48examples+straggler |192/192 invocations passed |
| Lanes | unchanged stock tools/check-lanes.py, external first-failure monitor;193cases/mode including straggler and implicit-exit |579/579 default/0/2 passed; monitor never intervened |
| Explicit N1 | source-fresh native-on strict runner, actual generated C, direct/differential |passed, provenance/ABI/runtime/CLI/generated hashes verified before compile/execute |
| Forced quantum | existing stock forced-quantum fixture, repeated identical trace |passed; both definitions12interrupt selections |
| Native matrix | existing opcode/mixed/closure/guards/AOT/continuation cases;7configs: budget1,budget2,portable,nointerrupt,census,disabled,sanitized |all passed in external unique-source root |
| Continuation | nonempty selected manifest and matching generated attempts; ON/OFF execution identity |selected5/emitted5; chainsON86/OFF0; conserved total306 |
| N1 configurations | macrooff,on,portable-off,portable-on,fatal combined ASan+UBSan-off/on |86executable invocations passed;19builds counted separately |
| Fatal VM suites |18compile/asm/marsh/debug/capture/interrupt/GC suites×2arena settings×2macro modes |72suite invocations passed, included in86above |
| Build mode | real Makefile plain→native→plain, repeated each unchanged mode; all object/product mtimes refresh only on transition |passed; AOT image exits1/0/1 with exact expected disabled-registration diagnostic in plain modes |
| Final real AOT | unchanged ttfx decrypt400frames, exact committed source/runtime; fresh VM counterpart |output byte parity and useful LEN retirement passed |

New N1 shell suite is **not** automatically discovered by .ben-only make/check-lanes globs; it was explicitly executed.143/48/579 were discovered, not assumed. All PGO selftests in accepted normal/lane phases ran with profiling enabled. Targeted N1 witnesses disable profiling deliberately. Native stock script itself exports BENDER_NO_PROFILE, but explicit --pgo collector overrides with BENDER_PROFILE and records calls/edges; no claim of blanket profiling suppression.

Native executor matrix is explicitly an **equivalent**, not an unchanged stock script invocation: sole compile suffix added to its existing combined sanitized case was preapproved `-mllvm -asan-stack=0` for macOS fiber-stack switching; original/substituted script hashes and exact command retained. All other assertions/configurations unchanged. Separate N1 configurations transparently compile frozen generated C/tests with matching runtime flags rather than pretending the fixed-flags N1 runner supports arbitrary modes.

Fatal flags: `-O1 -g -ffp-contract=off -fsanitize=address,undefined -fno-omit-frame-pointer -mllvm -asan-stack=0`, ASAN_OPTIONS=`detect_leaks=0:abort_on_error=1`, UBSAN_OPTIONS=`halt_on_error=1:print_stacktrace=1`. Native define and portable `-DBENDER_NO_COMPUTED_GOTOS` recorded per configuration; nointerrupt uses existing `-DBENDER_NO_INTERPRETER_INTERRUPT`. Heap/global sanitizer instrumentation remains; leak checking and ASan stack instrumentation are not covered. Existing stack-switch warnings retained. Final scan of10089log files across preserved gate roots found no `ERROR: AddressSanitizer`, `runtime error:` or `UndefinedBehaviorSanitizer:` fatal diagnostics;74logs contained known stack-switch warnings. This is not a whole-repository sanitizer proof.

Macrooff executes a separately retained gate-only VM counterpart: registration refused, native entries/retirement/public statistics0; VM builtin LEN/callback/error and actual pending-PUSH2 quantum semantics checked. Native-on direct/differential tests assert successful retirement and overflow0, eight builtin types/alias/high-slot source, mutable array/buffer/table counts excluding prototype, exact region masks, callbacks/method/error/GC/debug. Mutation-before-panic starts each arm from equivalent empty heap state, mutates exactly once, then compares marker/count/error. Quantum budgets1/2 park at originalPC5 with2/4heap pending values, all parked state equal, forced collection while rooted by fibers, then disarmed completion with total5LEN retirements and equal10-element tuples. No budget1progress/scheduler change claim.

Runner negatives exercise the **actual runner**: stale source/header manifest, tampered runtime/CLI/emitted C rejected before compile; test-only compiler wrapper truthfully recorded, exit37 propagated and later fixture binary/build output absent. Existing output rejected. Hash-identical v5 negative evidence reused for v6 tests, not falsely rerun.

## Unchanged real workload: useful work, not timing

Final witness result `da79108879456618ec6f0834423c90306010b4c8142cf93f654ef31d3fe8acbd`; runtime `21df6a3e96441e81195becf38e438f1cadaa7ecb39e0ab3f4ebb44047990da8d`; image `bdbfe862ff118bd42850bca49e740b9f9f0363ca944d11b448fb2441458eee91`.

Frozen complete ttfx source candidate set345files; actual module/cache imports captured separately(selection50,image48). All dependency path sets/hashes checked before/after commands and before comparison. No user workload edits. Both native and fresh VM complete400frames seed42/textHELLO/decrypt/default24×80, exact stdout SHA `c0110a1a41194d5f32f7cf9b4606a2b3d110ef10808da48b879ac729fac727da`.

Pinned ctx-frame-string descriptor92, length313, entries3035. Attempts235507 are **not retirement**; lazy attachment statistic0 is not absence of association. Whole descriptor words and constants match historical pre-N1 arrays byte-for-byte: words-array hash `a517f465ef6994c9ed9a1161d7cdb1563eb736421da01ab9b53173c81e655ca8`, constants-array hash `011ff90fc78443c8edc6a8491bbdb91bc0612a3db94f04a6e2ade654eba2505f`.

| Original PC | Word | Successful LEN retirements | Overflow |
|---|---|---:|---:|
|34|0012133f|406|0|
|38|0014133f|6|0|
|60|0012143f|401|0|
|83|0018173f|405|0|
|91|0018193f|400|0|
|95|00181b3f|0|0|

1618new successful retirements vs historical0. PCs34/60/83/91 demonstrate recurring frame-site work; PC38may be setup-only despite6successes. PC95unhit, not claimed. Descriptor selection changed370→371; **do not attribute global work/time differences to LENGTH**. Unrelated registration refusal437 remains asserted/preserved, not silently removed. No speed/allocation claim.

## Preserved failures and causal corrections

1. Earlier focused v3 wrong quantum-enable usage remains historical. v4 focused sequence stopped for equivalent heap-reset evidence improvement. v5 witness wrapper exit4 happened before selection because fresh dofile env lost dynamic args; fixed with existing make-env/put *args*/dofile :env pattern and cheap exact-args selfcheck. No application regression attribution.
2. Initial normal gate incorrectly inherited BENDER_NO_PROFILE=1, contradicting PGO selftests; aot-profile-env failed missing dump. Causally confirmed launcher suppression; invalid setup excluded from accepted counts. No test/source change. Restarted entire normal sequence in new evidence root with NO_PROFILE absent, then passed192and579.
3. Native gate nested source archive produced an empty continuation manifest despite real collected edges. Strict profile-source-matches? resolves every ancestor and rejects ambiguity: actual failed deeper invocation had3realpath hits(entry/import fixture at nested archive, active worktree, parent janet). Pre-N1 emitter `ba6070e7bcd1709875a6cbda1fcbdf890b57cd07c49a6995836d3da491898ba4`, same captured profile/runtime/thresholds, ONE diagnostic selection/no recollection, reproduced identical12descriptor names/masks and empty continuation manifest. Not LENGTH regression or missing collection. Full causal table retained. Fresh source copy outside repository ancestry preflight proved exactly1match for entry/import, then affected native suite restarted from beginning and passed all continuation assertions. Old profiles/paths/manifests not rewritten; no weakened source-identity gate/threshold/name/eligibility.

Accepted normal/lane root: worktree tmp/n1-gates-4bbc4cb6-v2. Corrected external native root: `/private/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/n1-native-4bbc4cb6-mio28pmv/repo`; its sibling buildmode copy preserved. Root records and exact commands in evidence. Normal/lane results not relabeled as external-native runs.

## Integration boundary

Independent reviewers accepted frozen production/test/witness increment before full gates. Ripwire cannot index .ben emitter and explicitly refuses test-gate there; actual emitter/manual contract proof used, no invented graph pass. Quality delta clone warnings include excluded Phase A and deliberate independent fixture plumbing, not a production semantic proof.

All approved N1 gates above complete. Source frozen; evidence-only commit follows. Parent integrates/rebuilds master later. Ordinary-VM allocation optimization, array coallocation/ensure hazard, later Goose phases and performance evaluation remain separate outstanding work. No additional source changes or workloads authorized by this report.
