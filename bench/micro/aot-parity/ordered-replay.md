# Julia comparison with identical ordered small-matrix work

AI-authored, **unscored** kernel diagnostic. Take the 1,000 `P`/`Q` pairs
from `normal_check.py --native-aot`, before the timed region. The Julia
replay uses concrete `Float64` buffers and SIMD across independent
columns. It retains increasing-`k` order in every output and does not
contract multiplication and addition. It computes all six matrices
and both trace vectors on every trial. A separate recording run checks
every published binary64 cell against the Bender VM oracle: 6,000
complete products (1.5 million values), 2,000 trace values and the first
statistic all match bit-for-bit.

| Warm prepacked replay, six alternating pairs | Median |
|---|---:|
| Bender native AOT + original metered library | 48.296 ms |
| Julia ordered kernel, reusable product buffers | 5.960 ms |

This is not a substitute for either scored suite row. The Julia
diagnostic deliberately reuses work buffers, Bender allocates them,
and Bender also keeps its normal polls and scheduler requeues.
Preparation of packed inputs is excluded from both arms. The elapsed
gap therefore includes allocation and boundaries as well as code
generation. It is not explained solely by BLAS choice or a difference
in the evaluated products. Whole-process samples include different
verification/JIT work and are not comparable; the practical comparison
is the warm prepacked replay.

```sh
python3 -B bench/micro/aot-parity/normal_check.py NEW_PROOF --native-aot
python3 -B bench/micro/aot-parity/ordered-replay.py NEW_PROOF NEW_OUTPUT --pairs 6
```

Omit `--pairs` to run only the exact full-product gate.
[Samples and artifact hashes](ordered-replay.json).
