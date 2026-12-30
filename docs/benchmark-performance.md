# Measuring the Stage 1 compiler

The [timing tables](benchmarks.md) compare programs. To find out why a
program ran at a given speed, follow a single operation through the
[compiler](architecture.md), inspect the generated code and count how
often the program actually uses it.

The two AI-run diagnostics below used the same `688345da3` driver as the
process benchmarks on macOS ARM64. Both used experimental switches.
The [measurements and settings](../bench/results/stage1-688345da3/analysis.json)
include input hashes, per-application counts, the two ARM64 code summaries
and the execution counters. Neither diagnostic measured elapsed time.

## What the compiler could analyze

The [semantic coverage runner](../bench/wpo_semantic_coverage.py) compiled
the nine Benchmarks Game entries and five more applications: an LRU cache,
a coroutine sieve, JSON serialization, N-body and spectral norm. It
examined the compiler's early static single assignment (SSA) representation,
where every computed value has one definition.

| Question | Result across 14 entries |
| --- | ---: |
| How many definitions passed the SSA verifier? | 86 |
| How many did the compiler decline to capture? | 2 |
| How many did the verifier reject? | 0 |
| How many verified SSA rows did the planner examine? | 6,422 |
| How many rows kept the general boxed representation? | 6,421 |
| How many dispatch sites stayed generic? | 602 |
| How many used a known target with boxed values? | 68 |
| How many machine frames did this configuration emit? | 0 |

The compiler declined one definition each in FASTA and JSON because of
mutable captured state. The verifier checks the structure of captured
definitions. Passing that check says nothing about the cost of a call.
A known function can still receive tagged Bender values and return one.
Keeping a value in a machine register across that call requires agreement
on its representation, the effects of the call and how execution resumes
if a guard fails.

These counts apply to the early SSA pipeline with the local and loop
number experiments off. The ordinary [bytecode optimizers](architecture.md#how-bytecode-patterns-become-c)
can independently generate native code for the same source. Dividing the
number of boxed rows by total rows would give a misleading estimate of
time spent in the interpreter. One frequently executed loop can dominate
thousands of cold instructions.

## What ran in the linked executable

The [ARM64 experiment](../bench/wpo_machine_captures.py) isolates
`mandel-iter`, a helper that uses captured numbers in Mandelbrot. Two
builds change how values move between blocks in the generated function.
The harness checks the emitted leaf, disassembles the linked program and
verifies the call target. Separate instrumented binaries count executions.

| Per generated function | Edge optimization off | On |
| --- | ---: | ---: |
| Static instructions | 146 | 137 |
| Stack frame, bytes | 16 | 0 |
| Stack loads / stores | 2 / 2 | 0 / 0 |
| Arithmetic guards | 2 | 2 |

| Image width | Normal hits, each build | Forced fallback | Existing helper enabled |
| ---: | ---: | ---: | ---: |
| 200 | 40,000 | 0 | 0 |
| 1600 | 2,560,000 | 0 | 0 |

Both sizes produced the expected output in every configuration.
With the competing helper disabled, the instrumented machine path ran
once per pixel. Re-enabling the helper reduced the count to zero, as
did forcing fallback. The smaller function therefore cannot explain
the ordinary production result by itself. A speed claim would require
a timed comparison with the same helper policy and no instrumentation.

## Interpreting the timing panels

- **Look at the largest gaps first.** On the nine production inputs,
  FASTA took 809 ms against 85 ms for C. K-nucleotide took 1,930 ms
  against 221 ms. Check how often the generated code crosses a boxed
  call boundary, allocates strings or updates a table before attributing
  either gap to a specific optimization. The [older table experiments](benchmark-archive.md#guarded-updates-on-existing-string-keys)
  give examples of useful counters.
- **Separate build policy from workload choice.** The nine-program run
  includes text generation, parsing and string operations. The five-program
  comparisons omit these. Use the per-program times before drawing a
  conclusion about CPU-bound code or an application that processes text.
- **Compare like inputs.** The warm SBCL panel measures repeated calls.
  Its binary-trees kernel uses different input sizes, repetitions and
  allocation patterns from the standalone program. Even identical
  output bytes can result from different amounts of work.
- **Isolate a change.** The [permutation experiment](benchmarks.md#permutation-experiment)
  compares the same production build settings with one additional
  recognizer. Its result applies to a narrow bytecode pattern. The
  checksum regression tests why constants and control flow matter.
- **Retain failed assumptions.** A successful native run, a VM run and
  a forced fallback can agree on valid inputs while differing on an
  empty array or an aliased write. Test those cases before accepting
  a new optimization. [Spec replay](clj-spec.md#compare-a-contract-across-vm-aot-and-wpo)
  can exercise the same contracts in all three modes.

## Reproduce the diagnostics

Use the [pinned checkout and build instructions](../bench/results/stage1-688345da3/README.md)
first. On macOS ARM64 with Apple Clang and `objdump` or `llvm-objdump`, create a new output
directory outside the repository:

```sh
out=$(mktemp -d)
python3 -B bench/wpo_semantic_coverage.py --out "$out/base"
python3 -B bench/wpo_machine_captures.py --arm64-edges --verify-only --out "$out/edges"
python3 -B bench/wpo_machine_capture_report.py --arm64-edges --verify-only \
  --verify "$out/edges" --compiler build/bender
```

The verifier reports zero timed launches in this mode. Keep the original
directory for independent verification of the binaries and disassembly.
The downloadable summary omits those artifacts and local paths.
For prior experiments and the earlier cross-language catalog, see the
[benchmark archive](benchmark-archive.md) and [December 28 assessment](benchmark-history.md).
