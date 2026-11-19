# PC0 entry verification record

AI-authored implementation and verification under user direction. No timings, commits or pushes were performed by the implementation agent. Cohort frozen in `manifest.json`; Terra owns independent audit and timing.

## Green correctness gates

- `BENDER_AOT_TEST_ROOT=<unique scratch> XDG_CACHE_HOME=<private cache> sh test/suite-native-pc0-entry.sh`: **passed** normal, non-NaN-box, interrupt-disabled, and ASan/UBSan builds; each reports `checks=124 fast=37 resume=87 slots/PC/polls/telemetry exact`. Evidence `/tmp/pc0-tests-364HD658/native-pc0-uyDIMQzc`, progress `/tmp/pc0-tests-progress.log`.
- `BENDER_NATIVE_PC0_ENTRY=1 BENDER_NO_PROFILE=1 sh test/suite-native-executor.sh` with isolated roots: **full existing executor matrix passed**, including closure guards, actual AOT operations, continuation/counter identities, quantum variants, portable dispatch, interruption-disabled, disabled executor, census, sanitizers, GC boundaries, parked-frame marshal, and revalidation. Evidence `/tmp/pc0-full-native-XKVQ9OwA/native-executor-o6e2RIQx`, progress `/tmp/pc0-full-native.log`.
- `make NATIVE_EXECUTORS=1 test-callgraph-golden`: **492 cases byte-identical against HEAD**, `/tmp/pc0-golden-2.log`. Initial attempt caught changed gensym names from a newly added multioperand `or` macro; replacing it with gensym-free nested `if` restored byte identity. That failed attempt is not counted as success.
- Independent HEAD/current same-process default emitter witness: identical generated C body; final cohort additionally proves each split generic-resume body exactly equals its control body.
- `git diff --check`: passed.

## Frozen ordinary workload evidence

Cohort `/tmp/pc0-cohort-wh_tns69`; manifest includes final compile commands, compiler flags, runtime/builder/source/native/image/binary hashes, exact stdout oracles, full linked assembly and symbol files.

| Workload | Parity sizes | Linked PC0 indirect branches | PC0 poll call sites | Separate actual activation |
| --- | --- | --- | --- | --- |
| Mandelbrot | 200,1600 | 0 | 1 | N200: 40,000 PC0 entries, 4,779 generic resumes |
| Existing num-kernel | 40,400,1600 | 0 | 1 | N40: 1,600 PC0 entries, 18 generic resumes |

Each final control/split pair links exactly the same generated workload image C and runtime archive with identical flags. Independent AOT image generation randomized registry-name order, so final matched links deliberately reuse the control image C for both arms. Binary file size is 2,197,800 control versus 2,197,864 split for each workload; whole-file sizes are not text-section or hot-loop instruction counts. Linked clone listing lengths likewise are not dynamic instructions or isolated loop-body counts.

Both workloads are existing orbit-loop algorithms; num-kernel is a separate committed checksum workload, **not cross-family validation**. Guard elimination was not emitted: concrete missing proof obligations and semantic constraints are in README.md.

## Explicit later harness correction

During the later guarded-residency phase, ASan exposed a **synthetic harness defect**, not a runtime defect: the test used `BenderStackFrame` (32 bytes) as reserved header, but portable no-NaN-box builds reserve `BENDER_FRAME_SIZE * sizeof(Bender)` (4 * 16 = 64 bytes). The original PC0 harness overallocated 32 slots and masked the incorrect start, so the earlier portable-box comparison did not establish the intended layout claim. Its original logs are preserved and are not retroactively treated as corrected evidence.

Both harnesses now reserve `Bender header[BENDER_FRAME_SIZE]`. The corrected PC0 full four-mode matrix was rerun at `/tmp/pc0-corrected.log`, with unique evidence directory named in that log, and passed **127 checks per mode** (the source capture fixture was also strengthened to guarantee the exact live-capture bytecode). Normal/no-NaN-box/interrupt-disabled/ASan-UBSan each passed. Production runtime, frozen PC0 benchmark binaries, and previous measurement results were not modified by this test-only correction.

## Tooling limitations

Ripwire could not index `tools/loop-executor.ben` for edit/test-gate queries; no callgraph-based safety claim is made. Quality-delta tooling reported no pinned quality baseline rather than supplying a usable delta. Compiler builds, exact emitter/body comparisons and the explicit regression gates above are the verification evidence. No production runtime source or ABI was modified.
