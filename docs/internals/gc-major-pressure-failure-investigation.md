# GC major-pressure failure investigation

**Verdict: configuration mismatch reproduces the reported failure exactly; a matching clean native build passes.** The original report used an existing prebuilt archive without recording its build mode, so the precise historical archive's provenance cannot be established. There is no demonstrated current clean-native-build regression in this investigation. **NO-GO** for treating the old failed run as a passing GC gate, or using these results as broader GC correctness or Stage 0 oracle proof. No runtime or test code was changed. This investigation and its documentation are AI-authored.

## Context and reproduction

The committed `docs/internals/stage0-weak-oracle-results.md` reports `next_collection=0`, `limit=7990320`, `majors_advanced=0`, assertion `advanced == 1`, using a prebuilt tree on macOS arm64. It explicitly says no runtime rebuild was performed. The pressure runner documents the prerequisite `make NATIVE_EXECUTORS=1 build/libbender.a`, unconditionally compiles the fixture with `-DBENDER_NATIVE_EXECUTORS`, and links the existing archive selected by `RUNTIME_TREE`. The current working tree's `build/.native-executors-mode` contained `disabled` when inspected; this is consistent with, but does not prove, the historical prebuilt archive's configuration.

On clean tracked HEAD `eab42541bec17cd245115927d6836e44bdc4f09c` (Apple clang 21.0.0, macOS Darwin 25.6.0 arm64), two independent `git archive HEAD` exports were built from scratch in separate `/tmp` directories. No `JANET*`, `CC`, `CFLAGS`, `LDFLAGS`, or `MAKEFLAGS` environment overrides were present in the initial inspection. Tests used isolated `TMPDIR` directories and each runner compiled and removed its own temporary executables. No runtime GC/native environment override was set.

| Runtime archive | Fixture configuration | Result |
|---|---|---|
| `make -j4 NATIVE_EXECUTORS=1 build/libbender.a` (mode stamp `enabled`) | unmodified `sh test/suite-gc-major-pressure.sh` | PASS: `next_collection=0 limit=7990320`, `majors_advanced=1`; budget fixture PASS |
| `make -j4 build/libbender.a` (mode stamp `disabled`) | same unmodified runner, `RUNTIME_TREE` set to plain tree | FAIL exit 134: `next_collection=0 limit=7990320`, `majors_advanced=0`, `advanced == 1` |
| same plain archive | major fixture compiled without `-DBENDER_NATIVE_EXECUTORS`, matching runtime mode | PASS: `next_collection=0 limit=7990320`; counter assertion not compiled in |

The enabled-mode runner passed three additional consecutive runs. The disabled-mode experiment reproduces the report's values and failing assertion, not merely a similar failure. Plain mode was not run through the unchanged runner as a successful suite: its forced telemetry assertion is incompatible with that build. The passing matched plain experiment was the first C fixture alone. Core dumps or signal exit conventions may vary by platform.

Reproduction, assuming a fresh tracked export at `$tree`:

```sh
make -C "$tree" -j4 NATIVE_EXECUTORS=1 build/libbender.a
(cd "$tree" && sh test/suite-gc-major-pressure.sh)
```

A mismatched clean plain archive is produced by omitting `NATIVE_EXECUTORS=1` and pointing the same script's `RUNTIME_TREE` at that archive and its matching headers. The Makefile's `build/.native-executors-mode` prerequisite tracks the normal native-mode switch; it is not a general proof of all compiler flags or provenance of an arbitrary archive.

## Source mechanism and limits

`test/c/test-gc-major-pressure.c` arms the active fiber's nursery at the base minor threshold, installs an allocation pressure limit, and checks the reset and, when compiled as native telemetry-enabled, exactly one `work_gc_major` increment. `src/core/vm.c` `maybe_collect` checks major pressure first against `gc_interval + gc_major_live_blocks * 1024`. `src/core/gc_collect.c` `bender_collect_body` returns immediately when suspended; otherwise it invokes `BENDER_GC_WORK_TICK(work_gc_major)`, performs the major sweep, records the surviving block count and resets `next_collection` to zero. In `src/core/gc_internal.h`, the tick expands to an increment only when **the runtime** was compiled with `BENDER_NATIVE_EXECUTORS` and enabled `BENDER_NATIVE_TELEMETRY`; otherwise it is a no-op. The fixture's own `#define` default and runner's compile flag cannot turn telemetry on in a previously compiled archive. Thus its assertion that the runtime counter increments can fail while the reset witness passes. A native build with telemetry explicitly disabled has the same mismatch risk if the fixture is not compiled consistently; it was not independently tested here.

The secondary counter is stronger evidence of a major than the reset alone; a zero counter by itself is not a runtime failure when telemetry is absent. Neither isolated witness is a general proof of root correctness, heap safety, collection timing in arbitrary programs, or all supported runtime configurations. The runner is a documented native-build-only test, but does not validate its prerequisite and can therefore produce this misleading assertion on a plain prebuilt archive. The first fixture also computes its armed limit using current `block_count` rather than explicitly asserting the actual survivor-based major threshold; the passing enabled counter confirms that this concrete run did perform one major, not that every conceivable heap state makes its chosen window discriminating.

## Historical comparison and decision

The earlier documented correction `docs/internals/game-gc-pressure-correction.md` attributes the original starvation/current-count budget defect to the old scheduling order, and reports expected failing baseline `739994d4`, passing priority-only first fixture, and passing full fix `7a7d7623`. Source inspection of `7a7d7623^:src/core/vm.c` confirms that the old `else if` put major pressure after nursery gates and scaled it with current `block_count`; current source checks it first against post-major survivors. The earlier baseline observations are archived evidence, not a fresh historical build performed here. Later commit `58b1b445c` moved collection entry points into `gc_collect.c`; the fixture's substantive changes since the correction include rebranding and a subsequently reverted experimental fiber-side-structure adjustment. These facts do not establish that every intervening GC change is safe.

Classification: **reproducible test/build configuration mismatch**, with an unguarded test prerequisite; original report's exact archive mode remains unverified. No narrow runtime fix is supported by this evidence, and no test behavior was changed: automatically guessing archive telemetry from fixture compiler flags would itself be unsound, while requiring or detecting a mode robustly across arbitrary `RUNTIME_TREE` archives warrants a separately scoped test-interface change. Run the documented clean matching build before relying on this regression, preserve the earlier report's failure as historical evidence, and continue to treat the weak-oracle/root-set work as NO-GO until its independent proof obligations are met.
