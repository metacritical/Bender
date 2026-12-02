# Matrix statistics: row offsets

[Full-suite results versus Julia, selective VM fill, and integration decisions](suite-results.md).

This AI-authored source screen follows the user's requirement to keep the
algorithm and poll cadence fixed. [The patch](index.patch) applies only to a
scratch copy of the eight-workload Bender suite. It does not change the
canonical suite, runtime, or other workloads.

- `matmul!` computes the two row bases outside the innermost loop. It still
  clears `c`, reads `a` once per `(i,k)`, and reads and updates each `c` entry
  in the original order.
- `gram!` carries the input row base in its inner loop and hoists the output
  row base. For valid matrix sizes, the integer row base is exactly `k*n`.
  The dot products still multiply and add in increasing `k` order.
- `randmatstat` computes the block row bases once per row and the input index
  once per cell. The repeated reads of `b`, `c`, and `d` are intentional.
  Matrix writes, RNG draws, allocations, both trace vectors, and the returned
  statistic are unchanged. The change is only to index arithmetic; it does
  not reorder floating-point operations on matrix values.

## Build and verify

On the Apple arm64 build used for the screen, run from the repository root:

```sh
python3 -I bench/micro/matrix-index/build.py "$NEW_SCRATCH"
```

`$NEW_SCRATCH` must not exist. Omit it to use
`${TMPDIR%/}/opencode/suite-index-screen-v1`; add `--verify-existing` to verify
existing images without replacing them. The default tool VM and link archive
are `opt-vm` and `opt.a` in `${TMPDIR%/}/opencode/pi-integrated.8lrdcpXy/`.
`--integration` can point at a relocated copy. The archive must match the
[integrated driver receipt](../pi-sum/results-2026-12-02/integrated-driver.json).
This also uses the repository's AOT tools, `build/bender.h`, `src/include`,
and Apple `cc`. Both arms use native executors, scalar strips, and
`--no-auto-pgo`, and link against that same archive with FP contraction off.
No suite runs or timing panels are launched by this script. Keep
`BENDER_NO_PROFILE=1` when running the images, and use identical settings for
both arms. The matrix checks use `BENDER_TIMESLICE=1` and
`BENDER_ROOT_TURN_REUSE=1`.

The script saves `baseline`, `candidate`, both generated C images, native
manifests, trace files, logs, and `build.json` (commands and SHA-256 hashes for
tools, sources, archive, and output images). On the original scratch build at
`433ab2481`, the binaries were:

| Image | SHA-256 |
|---|---|
| `baseline` | `be1100a07e13aa12adaba79c518b51402b9f012a848afbdfc49a0e59ba749d00` |
| `candidate` | `908d61fb8ce8eb703a8315eb7ca0e77963e75615bfaa89c09b99e33e30f90389` |

Key build inputs: canonical `perf.ben`
`000c61e0c4535d7551d6e9637c83edfd1243a2e7e78c337f35bcb705886c5aca`,
patched `perf.ben`
`0c04f77224b630d04f84b873491c4903778beab93483b717e03fd4bc6eb0bae2`,
`opt-vm` `ded405786dd454d1ecc21061083775bd253ccf3c95473eee2bd50b94d0ee95a5`,
and `opt.a` `978099793d344714edf57f34606e2645897dcf14271c9cc4e6a1b5d22058060c`.
The live AOT tool hashes are recorded in `build.json`, since the workspace
also had pre-existing tool edits.
The committed patch uses zero lines of diff context; applying it was separately
verified to reproduce the exact patched `perf.ben` hash above.

## Checks

The emitted C was byte-identical outside the three changed executor bodies
and their descriptors. Both builds emitted the same 17 executors and pi-sum
scalar strip. Static poll and array-access site counts matched in each changed
executor.

The matrix-only harness compares serialized binary64 bytes, not printed
decimals. Baseline and candidate matched in the VM and in `-e` evaluation
using the actual linked images. The uninstrumented helper tests covered
5,319 values, including empty and rectangular matrices, aliased inputs and
outputs, sentinel tails, signed zero, subnormals, infinities, NaN, cancellation,
and multiple RNG seeds and cache states. A second test recorded 36,806 values
from instrumented copies: generated input blocks, `P`, `Q`, Gram matrices,
squares, fourth powers, trace vectors `v` and `w`, RNG state and next draw, and
the first trace vector's final standard deviation and mean.

A separate two-trial matrix driver used the same emitted `native.c` and
normal AOT registrations. It returned `0.17401073107578868` in both arms.
Entries, backedges and exits matched; the reduced native operation counts
below are probe counters, not timings.

| Executor | Entries (each) | Backedges (each) | Baseline ops | Candidate ops |
|---|---:|---:|---:|---:|
| `matmul!` | 581 | 40,317 | 502,688 | 428,863 |
| `gram!` | 101 | 7,077 | 84,446 | 78,527 |
| `randmatstat` | 30 | 62 | 2,949 | 1,739 |

These checks do not substitute for full-suite result and print-byte
verification.
