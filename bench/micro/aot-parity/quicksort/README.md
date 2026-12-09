# Where the seeded quicksort row spends its time

AI-authored diagnostic under user direction. **Investigate the interpreted
partition loop before specializing recursive frames.** On the suite's actual
5,000-element Bender stream, the sort makes 2,145 recursive calls but reads
an array element 121,158 times. The stack samples also point to the VM's
branch and fused-instruction handlers. Neither counts nor samples measure
the isolated cost of a recursive edge.

## Reproduce the signed-zero correctness check

```sh
make test-quicksort-signed-zero
make test-quicksort-signed-zero NATIVE_EXECUTORS=1 QUICKSORT_AOT_FLAGS=--native
# Optional: require C, Rust, Julia, and SBCL as well.
make test-quicksort-signed-zero QUICKSORT_PORTS=1
```

This AI-authored check extracts the tracked stock sort kernels at build time.
It verifies numeric order, the signed-zero multiset, and the exact lower-center
Hoare tie permutation on five bounded nonempty inputs. Both two-element zero
cases swap their equal keys; this is not a stable sort or total-order guarantee.
The default checks Bender VM and AOT. With `QUICKSORT_PORTS=1`, all four other
ports are required via `PATH` or `CC`, `RUSTC`, `JULIA`, and `SBCL` overrides
(single executables). These shared-input fixtures do not compare the stock
wrappers' RNG, sinks, or timing work.

## What ran

The harness extracts `qsort!` and `sortperf` from the vendored `perf.ben`,
including its hint. `fill-input` is the exact preparation prefix of that
wrapper. A separate VM-only census reads real branch and call-edge counts
by original PC, checks flow conservation, and reconstructs **committed**
instructions (not poll attempts). The timed AOT image contains no census.
Native executors are emitted for `sortperf` and `fill-input`; `qsort!` runs
in the VM, as in the suite. Original scheduling stays enabled.

| Per sort | Seed 1776, uniform (suite) | Duplicate fixture |
|---|---:|---:|
| Frames / recursive edges | 2,146 / 2,145 | 1,769 / 1,768 |
| Partitions | 4,440 | 3,538 |
| Element-to-pivot comparisons | 85,572 | 67,288 |
| Array reads | 121,158 | 120,820 |
| Swaps / array stores | 15,573 / 31,146 | 24,997 / 49,994 |

For **each** input, the VM and the timing executable wrote all 5,000 input
and output doubles outside timing. All 40,000 bytes of each vector matched
the [existing golden hashes](../vector-check.json); the output also matched
an independent Python sort of the emitted input, byte for byte.

## Warm timing (diagnostic, not a parity score)

| Interval | What's between the clocks | Median |
|---|---|---:|
| Fill | Seed RNG, allocate array, fill 5,000 elements | 0.149 ms |
| Sort | `qsort!` on a fresh array filled **before** the clock; no copy | 2.251 ms |
| Full | Original `sortperf(5000)`, including fill, sort and selection | 2.406 ms |

Same optimized binary for all three. Each of the six orders ran once; one
warm-up and nine measured calls per fresh process, then median of the six
per-process medians. Sort accounts for roughly 94% of the full interval;
these are independent measurements, not additive charges. An earlier run
without the sampling entry point measured 0.141 / 2.099 / 2.246 ms and gave
the same split. There's no matched-input Julia timing in this diagnostic.

The [receipt](seeded-macos-arm64.json) includes all six block medians and the
SHA-256 of the [individual samples](macos-arm64-blocks.json). It keeps
process and offline build time separate. For the full phase, median
spawn-through-exit was 31.0 ms **for ten calls**; the no-work startup,
image load and exit together took 7.0 ms. Neither is a warm sort time.

## What the sample distinguishes

After timing, macOS `sample` observed the **same binary**, sorting 1,800
distinct prefilled arrays. Sampling began after preparation. Of 1,668
main-thread **wall-clock** samples:

- 1,214 ended in `run_vm`. Of those, 327 mapped to two lines of the
  conditional branch handler (`vm.c:2750,2753`) and 301 to the shared fused
  instruction handler (`vm.c:3066`). The latter line alone cannot separate
  an array read, its poll, and dispatch overhead.
- 9 ended in `bender_fiber_funcframe`. That's evidence about that helper
  only: argument pushes, arity dispatch, returns and GC checks can also
  execute in the VM. In particular, 150 `run_vm` samples had no source line.
- 202 ended in `kevent`. They stay in the denominator as wall samples; they
  aren't partition CPU or frame CPU. The receipt uses exclusive counts
  (child stacks subtracted), so these groups aren't counted twice.

This is enough to choose the next experiment, not to quote a percent speedup
for removing frames. Test the partition path with the original poll and
write semantics, both whole-vector checks, and a full-wrapper control.

## Reproduce

On macOS with a Make native-executor build (`build/bender`, `build/bender.h`,
`build/c/bender.c`):

```sh
make -j4 NATIVE_EXECUTORS=1 HAS_SHARED=0
python3 -IB bench/micro/aot-parity/quicksort/measure.py \
  build/quicksort-seeded --runtime "$PWD" --sample
```

Use a new scratch directory. The driver compiles the existing counter-free
diagnostic runtime and links the image there. `blocks.json` records every
warm sample; `receipt.json` contains the census, medians, hashes and optional
stack summary. Omit `--sample` for just the census, vector checks and timing.
