# Matrix multiplication phase profile

This AI-authored diagnostic profiles the stock `matrix_multiply` operations
in [Bender](../micro/upstream/bender/perf.ben) and
[C](../micro/upstream/c/perf.c). It emits a standalone JSON report; it does
not contribute to the microbenchmarks score or modify the benchmark ports or
the linked Bender library.

From the repository root, with `build/bender` built from the checkout:

```sh
python3 bench/profile-matrix/run.py --bender build/bender
```

Requires Python 3.8+, a C99 compiler, little-endian IEEE binary64, and CBLAS
from OpenBLAS. The runner finds OpenBLAS with `pkg-config`; on Homebrew pass
`--blas-prefix "$(brew --prefix openblas)"`. It uses the same SHA-256-pinned
dSFMT 2.2.4 archive as the C microbenchmark build, downloaded via `curl` unless
you give `--dsfmt-archive /path/to/v2.2.4.tar.gz`. See `--help` for inputs.
The runner builds and runs its two arms serially. It requests one OpenBLAS
thread (including OpenMP builds) and verifies the reported setting. Bender
uses its built-in automatic CPU policy; `BENDER_NUM_THREADS` can cap it.

Defaults: 1000×1000, one untimed warmup and five recorded samples per arm.
The isolated workloads advance their own RNG stream, seeded once at 1776
(Bender) or 0 (C). They do not recreate the earlier benchmark rows' draws.
Bender executes the traced API wrappers in the VM with the supplied runtime's
linked RNG, allocation and GEMM helpers and worker pool. The runner checks
the unmodified wrappers' bytecode against the live procedures before adding
the probes. C compiles the stock dSFMT and CBLAS calls at `-O2` and invokes
OpenBLAS directly. The diagnostic has extra clock probes and uses a monotonic
clock for both arms; a duration of zero can be below clock resolution.

## Phase boundaries

| Phase | Bender | C |
| --- | --- | --- |
| Matrix generation | Two uniform RNG fills into allocated tensors | Two dSFMT fills into allocated buffers |
| Allocation | Input and result tensor creation, including zero initialization | Three `malloc` calls, without explicit zero initialization |
| Library dispatch | Matmul entry, validation, preparation and return, exclusive of the result allocation and GEMM call | Included in DGEMM; the CBLAS entry point does not expose its internal dispatch |
| Data conversion | Absent: CPU, contiguous row-major f64 | Absent at the call site: native column-major f64; any library-internal packing stays inside DGEMM |
| Multiplication | Linked `la-gemm-raw`, including the worker setup and synchronization when applicable | Complete CBLAS DGEMM call |

The report gives individual durations in seconds for present phases and
explicit statuses for the others. Remaining driver and RNG-wrapper work,
`C[0,0]` observation, and cleanup are labeled separately. Bender's explicit
collections are outside the clock. C input frees are within the clock; the
result free is timed separately, with final capture before the last free.
Clock-probe overhead is not subtracted. Setup, process startup, fixture
capture, interchange conversion and verification are outside the phase
samples.

## Equivalence

The two native RNG streams and layouts differ. For the final sample, the
Bender driver confirms bit-identical inputs and output against the linked
untraced RNG and matmul. The C driver replays the same saved dSFMT state to
recover the input pair and compares the entire product against untraced
`randmatmul`. Each pair then goes through the **other** backend outside the
clock. The runner checks that the consumer's two operands serialize
bit-for-bit back to the producer's row-major f64 little-endian interchange,
and compares all output cells using
`abs(replay - native) <= 1e-12 + 1e-12 * abs(native)` to allow for different
floating-point accumulation orders. The report includes operand hashes,
comparison counts and maximum errors. Invalid input bits, nonfinite products
or tolerance failures prevent a report.

## Tests

```sh
python3 -m unittest discover -s bench/profile-matrix -p 'test_*.py'
python3 bench/profile-matrix/run.py --bender build/bender \
  --size 20 --samples 2 --warmups 1
```

The second command is the integration smoke: it exercises both source paths,
all phase records, and both directions of full-product replay. On Homebrew,
append the same `--blas-prefix` as above. It requires OpenBLAS and either
network access or the pinned local archive.
