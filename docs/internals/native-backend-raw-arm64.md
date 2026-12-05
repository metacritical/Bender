# Raw ARM64 scalar-loop prototype

This AI-authored experiment extends the
[offline backend prototype](native-backend-comparison-results.md). It is
not wired into production VM dispatch and does not change the default AOT
or JIT. It does not add indexed memory operations, native Bender calls, or
PGO-driven loop admission.

`tools/native-backend-arm64.ben` lowers verified original bytecode PCs to
one structured instruction stream. One output writes assembly text; the
other uses `tools/native-backend-arm64-words.ben` to encode words and resolve
local branches without invoking an assembler. The test executable copies
those words into a writable mapping and seals it read/execute through the
existing runtime policy before making a call. No instruction embeds an
address of a VM object, descriptor, or process symbol.

The private raw ABI accepts a prepared scalar-state pointer and a trusted,
nonallocating poll callback. It preserves the AArch64 callee-saved registers
and publishes the original PC on exit. Common C glue checks entry inputs
before launching the region and boxes only dirty slots at exit. The baseline
keeps scalar state in memory across polls; it does not yet allocate carried
registers. Dropping unconditional branches to adjacent labels changes only
physical layout, not the original instruction retirement or poll positions.

## Correctness

```sh
make NATIVE_EXECUTORS=1 test-native-backend-prototype
```

The differential compares the raw words, assembled ARM64, C, LLVM, and
original VM at the region boundary. It includes result bits, dirty slots,
exact PC, retired operations, remaining poll credits, guard refusal,
nonfinite arithmetic exits, GC after an interrupt, and an ABI canary.
The clobber variant deliberately overwrites caller-saved registers during
each poll. The canonical Mandelbrot definition is extracted from the
vendored Bender source and checked at all 546 points and three poll budgets;
the no-interrupt grid checksum must be 14,791.

## Timing

The four existing scalar fixtures use an identical uninstrumented state
layout and common boundary work. A child validates its entire output
frontier and final source-level result before timing. The timed section
includes state preparation, one native region call, dirty-slot writeback,
and a full-frame checksum. It excludes generation, mapping, and startup.
This is a scalar-region diagnostic, not a Julia comparison or a change to
the eight-workload parity score.

| Fixture | C median (ms) | Raw median (ms) | Paired raw/C | Raw wins |
|:---|---:|---:|---:|---:|
| branch-weighted | 32.403 | 35.422 | 1.162 | 0/8 |
| branch-extra | 34.147 | 37.819 | 1.091 | 1/8 |
| branch-copy | 48.773 | 38.129 | 0.772 | 8/8 |
| branch-root | 30.288 | 33.995 | 0.972 | 2/8 |

The ratio is the geometric mean of per-pair elapsed ratios, not the ratio of
the rounded medians. The branch-root samples do not establish a winner.
Raw words won the copy fixture, but did not show a consistent advantage.
The [timing receipt](native-backend-raw-arm64.json) records every launch in
this screen. The register-carry follow-up below retains this memory baseline
as a separate control.

```sh
scratch=$(mktemp -d "$PWD/build/raw-region.XXXXXX")
BENDER_AOT_TEST_ROOT="$scratch" XDG_CACHE_HOME="$scratch/cache" \
  sh test/native-backend-measure-build.sh
# Use the executable path printed by the builder.
python3 -B test/native-backend-raw-screen.py /path/to/native-backend-measure \
  build/raw-region-timing.json
```

## Register-carry follow-up

The AI-authored `carry` variant assigns up to eight numeric payloads to
`d8`–`d15`, ranked by the verifier-confirmed reads and writes in the region.
They survive the poll by the normal ABI. Each assigned register owns its
slot for the entire region; additional slots use the original memory path.
This is not a split-interval linear-scan allocator: a value dead to the loop
may still be live in the VM frame at an exact side exit. The separate
tag and dirty lanes remain current and all exits share the payload writeback.
Nonfinite results bail out before replacing any register home, including
when the destination aliases an operand.

Both raw variants ran in the same differential suite, including the ABI
canary, the poll that clobbers caller-saved registers, and a case with more
verified numeric slots than register homes. There are 3,127 cases per
configuration. On the canonical Mandelbrot grid the instrumented
no-interrupt run retired 269,628 operations across 546 entries
(493.824 ops/entry), matching the C retirement oracle; the final bits
also match the interpreter. This is a whole-loop **harness** entry count,
not a shipping VM dispatch measurement.

| Fixture | C median (ms) | Carry median (ms) | Paired carry/C | Carry wins |
|:---|---:|---:|---:|---:|
| branch-weighted | 31.530 | 32.381 | 1.028 | 0/8 |
| branch-extra | 34.240 | 35.016 | 1.024 | 0/8 |
| branch-copy | 48.542 | 37.480 | 0.770 | 8/8 |
| branch-root | 30.006 | 30.038 | 1.001 | 5/8 |

Run the same script with `--candidate carry` for this comparison. The
[separate timing receipt](native-backend-arm64-carry.json) covers C vs.
carry; it is not a contemporaneous carry-vs-memory-baseline comparison.
The results do not justify replacing C as the default. Canonical `pisum`
has a different contract, tested separately below.

## Canonical `pisum` inner loop

The AI-authored adapter takes the production scalar-strip planner's bounded
inner-loop proof and cross-checks its operands against the original-word
backend decoder. The enclosing loop and the array constant are outside
the selected range. Only the inner loop executes from raw ARM64 words;
the interpreter still performs all 500 updates to the original output
array and its final read. Division uses a single binary64 `fdiv`, with
the same nonfinite side-exit rule as the other arithmetic operations.

The source-level harness compares each entry's full frame, retirement
counts, and resume PC with the production C strip. Both raw variants
retire 40,001,000 operations across 500 completed entries (80,002
ops/entry) and match the unmodified interpreter result bits
`3ffa513d881ef17a`. It also compares short poll budgets and resumes the
interpreter from the original unretired latch after a collection. These
are correctness and demand checks, not production JIT entry counts.

The matched full-demand timing screen keeps the outer interpreter and its
500 verified array stores in the timed region for all three arms. It
excludes process startup, word generation, the W→X mapping and the warm-up
call. All 36 launches agreed on the result bits and output demand.

| Inner loop | Median ms/call | Paired elapsed/C | Wins vs C |
|:---|---:|---:|---:|
| Production C strip through the same harness | 4.386 | 1.000 | — |
| Raw ARM64 | 21.849 | 4.887 | 0/12 |
| Raw ARM64 with register carry | 20.330 | 4.478 | 0/12 |

This measures a real difference between the tested contracts: C reserves
poll credits for an entire strip, uses the bounded-range proof for integer
temporaries, and avoids per-operation finite checks. The two raw variants
poll each backedge and retain those checks. It is not an estimate of
assembler overhead or a comparison against Julia. The
[receipt](native-backend-pisum-timing.json) records process wall and W→X
mapping separately, with hashes of the measured executable and source.

After the measurement build above, pass its artifact **directory** to:

```sh
python3 -B test/native-backend-pisum-screen.py /path/to/artifacts \
  build/raw-pisum-timing.json
```

### Batched raw body

The AI-authored batched prototype replaces only the iteration body under
the existing C strip wrapper. The wrapper still validates the entry
values, reserves and consumes poll credits, publishes boxed slots, and
reports the original PC. The ARM64 leaf gets raw scalar payloads and a
positive trip count of at most 128. It has no callbacks, frame pointer,
managed pointers, or allocation. This lets it use caller-saved registers
and omit finite-result checks only where the existing range proof already
permits that omission in C.

The differential includes zero, one, 127, 128, and 129 trips; it also
forces interrupts on both sides of the 128-trip reservation boundary.
It checks refusal without a write for invalid entry guards, including
nonintegral indices, `-0.0`, NaN and out-of-range values. The original
`pisum` run still performs every output store and retires 80,002
bytecode operations per completed entry.

The matched batched screen used the same 12-block protocol, with batched
ARM64 replacing the memory-backed raw arm. All 36 launches agreed on the
result and demand:

| Inner loop | Median ms/call | Paired elapsed/C | Wins vs C |
|:---|---:|---:|---:|
| Production C strip | 4.423 | 1.000 | — |
| Raw ARM64 with register carry | 20.857 | 4.687 | 0/12 |
| Batched ARM64 body | 4.694 | 1.055 | 0/12 |

The [batched receipt](native-backend-pisum-batched-timing.json) is
reproducible with `--batched`. A follow-up that hoisted loop-invariant
constants did not materially improve the batched median and also won
none of its 12 pairs against C; that extra lowering is not retained.
C remains the default. The results isolate an important difference
between region execution strategies, but do not justify new production
dispatch or establish Julia parity.

## Canonical Mandelbrot timing

The AI-authored timing harness runs the unchanged `mandelperf` and `mandel`
definitions. Only the inner region is swapped: the same breakpoint seam
hands its actual frame to each backend. The original interpreter still
generates the 546 points, executes each preheader and return, and performs
the final sum. Each full call must enter the region 546 times and return
the interpreter's exact bits for 14,791. The C control is the offline
verified C emitter sharing the same boundary, not a measurement of the
shipping AOT image or of Julia.

```sh
python3 -B test/native-backend-pisum-screen.py /path/to/artifacts \
  build/raw-mandel-timing.json --mandel
```

| Inner loop | Median ms/grid | Paired elapsed/C | Wins vs C |
|:---|---:|---:|---:|
| Verified C | 0.1924 | 1.000 | — |
| Raw ARM64 | 0.2912 | 1.583 | 0/12 |
| Raw ARM64 with register carry | 0.1940 | 1.022 | 5/12 |

The [baseline timing receipt](native-backend-mandel-timing.json) separates
warm execution, executable-memory mapping, and process wall time.

The AI-authored deferred-tag variant reuses the successful-write tag
verifier. When every successful write to a slot has the same verified type,
the region sets one sticky dirty bit instead of storing the tag and dirty
flag on every write. It materializes them on every exit, including poll
interrupts; failed operations leave the bit unchanged. Mixed-type slots
retain the existing immediate tag and dirty writes.

| Inner loop, separate follow-up | Median ms/grid | Paired elapsed/C | Wins vs C |
|:---|---:|---:|---:|
| Verified C | 0.1937 | 1.000 | — |
| Register carry | 0.1947 | 1.090 | 3/12 |
| Register carry and deferred tags | 0.1785 | 0.925 | 11/12 |

The [follow-up receipt](native-backend-mandel-deferred-timing.json) uses
`--mandel --deferred` with the same timing harness. The full exact-state
matrix includes the new variant. This is evidence for deferring proven
writes; it does not change the production default or establish a
general ARM64 advantage.
