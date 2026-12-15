# Measurement and remaining earlier work

AI-authored handoff. Start from `baa58271b` for historical comparisons;
apply new work to a reviewed local `master` in a separate checkout.
[Common gates](README.md) apply to every change. E items are last.

## D1

**Benchmarks Game panel.** Use `bench/benchmarksgame/` and its tracked
`expected/` outputs, not similarly named micro ports. Start with
`make NATIVE_EXECUTORS=1 test-benchmarksgame </dev/null`. This checks
source and plain AOT only. Add separately labelled Julia and Bender VM
and native configurations for fasta, binary-trees, mandelbrot, revcomp,
k-nucleotide and regex-redux. Pin input generation, hashes, stdin,
worker count, startup and output-consumption rules. Validate FASTA data
and binary PBM byte-for-byte, including headers and trailing bytes. Match
the existing benchmark rules; no custom pools for binary-trees. Require
small and full output oracles and a clean rerun before reporting timings.
Do not fold these six rows into either existing geometric mean.

## D2

**Recurring performance evidence.** The [December 15 milestone](../internals/milestone-2026-12-15.md)
is a diagnostic on a busy host. The receiver candidate's native warm
eight-row geometric mean was 1.29× Julia and 1.60× Rust; extended whole
process 0.83× Julia (1.37× excluding coro-prime-sieve), 3.07× Rust.
These ratios do not certify parity. Retain the original quiet `c1c493ca2`
reference and collect fresh raw milliseconds, including Julia's fastest
run, before comparison.

From a clean build, with the selected compilers, Julia, SBCL and BLAS on
PATH or configured per the [panel guide](../../bench/micro/panel/README.md):

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
sh bench/micro/bench-all --no-build-bender --smoke --suites eight-row,extended \
  --langs c,rust,julia,sbcl,bender-interp,bender-aot-native --out build/milestone-smoke </dev/null
# Only after the owner confirms a quiet host:
sh bench/micro/bench-all --no-build-bender --blocks 5 --suites eight-row,extended \
  --langs c,rust,julia,sbcl,bender-interp,bender-aot-native,bender-aot-native-pgo \
  --out build/milestone-five </dev/null
```

1. Pin base and tip, compiler/tool hashes, OS/ISA, lane count, BLAS
   implementation and thread limits. Use fresh output directories,
   alternate order and verify outputs before scoring. Keep normal PGO
   evidence runs distinct from `BENDER_NO_PROFILE=1` measurements.
2. Inspect `results.json`, `table.md`, commands and per-mode settings.
   Cover eight Julia micros **plus** the Bender-only `matrix_statistics_loops`
   control, eleven extended workloads, eleven [idiomatic pairs](analysis.md#i2)
   and four record variants in VM and native modes. The extra loop is in
   `bench/micro/refresh.py` and the [GC paired runner](gc.md#56); it is not
   a ninth Julia result. Keep the Apple Float32 companion separate.
3. Measure warm, startup, whole-process, training/collection, offline
   build and JIT compile/map costs separately. Prove actual native and
   JIT entries on a diagnostic pass. For [P8](profiles.md#p8) require
   build-three installation and both replay hashes. Compare process waves
   and density only against matched [spawn](gc.md#spawn) boundaries.
4. Use retired instructions and peak RSS on loaded hosts. For each >3%
   regression reproduce in isolation and attribute with samples, disassembly,
   `native-skip` reasons, admission, guard misses, GC and poll counts.
   Investigate every micro >1.5× Julia. Prior outliers: parse integers
   1.51× and matrix multiply 2.25×. Separate RNG and parse work, allocation,
   result demand and numeric order. The exact matrix vector kernel already
   ran; Julia BLAS and ordered Bender loops are different contracts.
5. Save manifests, profiles, text diffs, output hashes and counter tables
   with tested SHAs. Review `make NATIVE_EXECUTORS=1 test-benchmark-build-cleanup </dev/null`
   then use `make clean-benchmark-builds BENCHMARK_OUT=build/milestone-five </dev/null`
   on that run only. Inspect remaining generated C, objects and benchmark
   images; preserve compiler builds and evidence. Never clean private work.

## D3

**Parallelize `test-executors`.** Capture a serial baseline with
`make -j1 NATIVE_EXECUTORS=1 test-executors </dev/null` and a watchdog
longer than the historical 110 minutes. Inventory dependencies in `Makefile`
and included `test/*.mk`: exclusive rebuilds, global environment changes,
cache directories, fixed filenames, shared ports, compiler fan-out and
memory-heavy children. Isolate scratch, cache and logs per target. Keep
exclusive or timing-dependent cases serialized and honor Make's jobserver.
Compare serial and bounded parallel runs on the same clean revision.
Require every original assertion and artifact comparison, correct nonzero
status on an injected failure, no hung descendants or cross-test cache hits,
stable memory use and a measured reduction in elapsed time.

## E1

**Library and runner tickets.** Treat each as its own scoped change.

* **Tuple sorting:** locate the public sort implementation in boot/core.
  Establish expected result type, immutability and comparator semantics
  before changing it. Cover empty, duplicates, custom order and comparator
  errors in `test/suite-tuple.ben`; confirm array behavior too.
* **Quoted nested keys:** reproduce `'[[0 0]]` versus computed `[x y]`
  with `x=y=0`. Compare the actual key nesting, type, equality and hash
  before touching lookup. Test insertion and retrieval in both directions,
  unequal controls and marshal round trips in `test/suite-table.ben`.
* **`println` and `;;`:** owner decision pending on language surface.
  Inventory existing names, parser behavior and compatibility. If approved,
  exercise aliases, lexical shadowing, strings, comment/newline boundaries,
  source spans and EOF via `test/suite-parse.ben` and boot tests.
* **AOT EAGAIN:** run `./build/bender test/suite-aot-size.ben </dev/null`
  alone, then during bounded test concurrency. Record the failing spawn,
  process/descriptor limits and child cleanup. Fix resource lifetime or
  cap fan-out. Do not suppress real compiler errors or redesign size policy.

## E2

**Progressive laziness and environments.** Inspect `src/boot/boot.ben`,
`src/core/vm_lazy.h`, `test/suite-lazy.ben` and `test/suite-clj-lazy.ben`.
Count producer calls for prefixes 0, 1, 2, 3, powers of two and immediately
above them. Grow chunks 1, 2, 4 … to about 64, demand at most 2× the
requested prefix and never demand a zero-length prefix. Check infinite
sources, nil/false, repeated realization, truncation, late throw and
resume. Preserve the precise effect boundary where eager chunking is unsafe.
Pipeline fusion belongs to [I2](analysis.md#i2); the standalone raw typed
executor is held. Reopen only with a larger profitable region.

For `defapi`, `script-env` and `sandbox-env`, inventory exposed bindings
and dynamic lookup before any refactor. Specify which definitions belong
in each environment and test visibility, shadowing, isolation, reload and
round trips using `test/suite-env-roundtrip.ben` plus negative cases.
Keep environment work independent of sequence performance.

## E3

**Self-hosted style migration.** After [I3](analysis.md#i3), convert one
file at a time in `tools/`, `src/boot/boot.ben` and linalg. Use idiomatic
Clojure-style Bender while preserving evaluation order, bindings, errors,
generated names and source semantics. Record the pre-edit revision. Run
`make NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_BASE=<parent>`
with the actual parent SHA and stdin from `/dev/null`. Require byte-identical
outputs, full suites, bootstrap and installed tool discovery, and paired
compiles no more than 3% slower. Separate behavior changes from cleanup.

## E4

**Four reported bugs; first reproduce each on the chosen base.** Commit
each minimized failing regression alongside its eventual fix.

| Report | First diagnostic | Required regression |
|---|---|---|
| AOT `use` with `x/` prefix | Run the same two-module fixture from source, plain AOT and native AOT; inspect resolution and exported names in boot and `tools/mkimage.ben`. | Compare prefixed and ordinary names, conflicting locals, installed prefix and `BENDER_TOOLS` execution. |
| Upvalue frame PC off by one | Inspect `src/core/fiber.c`, `vm.c` and frame/debug accessors at closure creation, nested call, yield and throw. | Assert original source PC, value and stack trace before and after resume; include `test/suite-debug.ben` and `test/suite-fiber-capture.ben`. |
| Proc protection plus `ev/give` | Trace protected sender/receiver lifetime in `proc.c` and `ev.c` while cancelling each side, closing the channel and forcing GC. | Bound each run, verify exactly one delivery or specified error, balanced roots and no stranded listener under lanes 0/11. Run `suite-proc.ben` and `suite-ev.ben`. |
| `gc-stats` with verifier and arena off | Run the command below, then change only arena to 1, then disable verification. Compare the same counters at matched collection boundaries. | Distinguish missing accounting from an arena-specific assertion; require nonnegative, internally consistent statistics in both allocators. |

```sh
BENDER_GC_ARENA=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1 \
  ./build/bender test/suite-gc-stats.ben </dev/null
```
