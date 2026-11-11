# AI-authored ASan stop-pacing correction evidence

Base: exact master `9d86194fa48460a8914e7d1af05ff0fa7fdec950`. Fresh isolated branch `fix/stop-pace-green-9d86194f`, worktree `tmp/stop-pace-green-9d86194f`. Master and held streaming branches were not edited/imported. User directed green-baseline work; agents implemented this investigation, correction, tests, and report.

## Main result

The queue failure is real shutdown wake flooding, not just sentinel contamination: nonshipping baseline probes observe queue0/all8000 parked before first wake, then 256 new queued actors at every ~10ms escape while burn actors remain runnable over many quantum resumes. Corrected deterministic fixture fails pristine ASan max5632 in BOTH arenas. Narrow runtime change retains normal chunks256, but busy-queue10ms fallback inspects just1 snapshot actor. No threshold/burn/quantum relaxation. Threshold1024 remains finite-work-specific; arbitrarily forever-runnable actors do not have a universal bounded queue.

**Final gates:** normal full make test exit0; full lane checker576/576; default-native-disabled exact-recipe ASan68/68 (both arenas); separate native-enabled matching-ABI ASan18/18 plus5 build/compile infrastructure steps. No new gate failures. See `docs/internals/stop-pacing-correction.md` for causal analysis, busy-latency tradeoff, source/artifact hashes, sanitizer limits, and full explanation.

## Raw evidence index

- `run-case.py`: bounded process-group runner, original command/environment/source diff/hash/exit records. Initial27 records include the actual inherited non-BENDER/JANET environment; later runner records relevant environment only. No credentials were intentionally queried.
- `debug-original-a*.json/stdout/stderr`: pristine debug original fixture, both FAIL max7680.
- `asan-original-a*`: pristine exact ASan original fixture, FAIL max6144/5120, not historical4864 on these attempts.
- `corrected-old-asan-a*`: CLEAN pristine ASan binary on deterministic corrected fixture, both FAIL max5632; all8000 burn replies required.
- `candidate-asan-a*`: corrected fixture passes candidate both arenas; `candidate-paceoff-a0` intentionally FAILS.
- `probe-original-a*` and `probe-parked-a*`: temporary diagnostic binary with version1 nonshipping probe; `original-child.ben` preserves exact old child and `parked-child.ben` the minimal parked observer experiment. Probe version1 `interrupted` field mistakenly counts EVENT/suspended, not quantum interrupts. All raw logs remain unchanged. Version2 patch corrects enum condition; it was not run. Queue/new/parked-reader/tasks/done fields remain valid.
- `nonshipping-probe.patch` / `nonshipping-probe-v2.patch`: no shipping telemetry. Full-array scan/stdio overhead means these are causal diagnostics, not performance samples.
- `candidate-finite-trace-a*`: clean final runtime on original minimal child, qmax257 both arenas, wake~498–510ms and exit~500–512ms.
- `candidate-busy-a*` vs `old-busy-a0`: n300 deliberately non-draining until release after lanes-stop, newwake440ms vsold10ms; both lifecycle~2s. Early candidate-busy logs ran the first fixture revision before after-detach channel was added (recorded argv diff/source records do not claim final fixture content).
- `candidate-late-a*`: final n480 fixture observes stop-returned channel BEFORE subsequent actor notification; late notification asserted, all480 finish/cleanexit. a0 wake2240ms, qmax479. No sleep-based readiness.
- `short-*`: additional fairness/lifecycle/restart/straggler checks, all pass.
- `full-normal-build.*`, `full-make-test.*`: serial normal build/test with private roots, PGOenabled.
- `lane-full-68029ae0-20261111/`: full checker run.json,576 per-case logs, journal and summary. Output basename and derived build root were verified absent before launch.
- `full-asan-summary.json` and `full-asan-a*`:68 serial default-native-disabled cases with exact sanitizer flags, GC verifier, both arenas. `run-asan-matrix.py` stops first new failure, no retry loop.
- `native-asan/`: separate archived frozen source build, matching native-enabled archive/header defines,8 C fixture arena runs +10 focused suite runs;18 tests pass. `run-native-asan.py` preserves commands, environments, build/compiler logs and artifact hashes.
- `frozen-before-full.sha256`, `final-frozen.sha256`, `full-normal-artifacts.sha256`, `full-asan-artifacts.sha256`, native artifact JSON: source and paired binary/archive identities. Built binaries remain private build artifacts and are not committed.

## History and limitations

Granular commits: `a0016529` deterministic failing-first fixture; `758cdaba` runtime correction; `68029ae0` busy300/480 tests. Runtime/test tree frozen `e63fbd12d2abfac37d32fa57e9411760ddf28a02`, source hashes unchanged across final gates. Documentation/evidence changes follow independently.

All raw failing correctness attempts are retained. Two diagnostic/tool mistakes also occurred: version1 probe enum label above and an unmatched-parenthesis inspection command (no test/build run altered); both were corrected openly. An edit tool first refused a docs file because it had not been read; reading then direct edit succeeded, no deploy-policy denial/bypass. Gate configuration stayed unchanged.

ASan uses `-O1 -g -fsanitize=address -fno-omit-frame-pointer -mllvm -asan-stack=0`, link `-rdynamic -fsanitize=address`, `ASAN_OPTIONS=detect_leaks=0:abort_on_error=0`, GC_VERIFY1, arenas0/1. Stack-switch warnings retained, stack instrumentation disabled, leak detection off. No full memory reclamation/safety claim. Nonterminating programs can still pin owner lifetime, as documented before; singleton busy fallback can delay remaining notifications ~N×10ms or longer. Full native-enabled matrix and performance benchmarks were not run. Parent independent review/integration still required; no streaming/compiler port yet.
