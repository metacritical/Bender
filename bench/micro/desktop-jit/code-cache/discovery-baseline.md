# Why pin the desktop toolchain at build time?

In an AI-authored six-block exploratory panel on arm64 macOS, a validated
hit **skipped Clang but lost to recompiling**. The public-base candidate
was `67d772fa8` (equivalent implementation: `66f686798`). An audited fresh
hit launched the native host and three `xcrun` queries: `--find clang`,
`--find ld`, and `--show-sdk-path`. Timed launches were unaudited.

| Whole process, ms | No cache | New cache | Hit |
|---|---:|---:|---:|
| Block 1 | 476.40 | 758.30 | 479.43 |
| Block 2 | 437.50 | 854.78 | 455.83 |
| Block 3 | 419.53 | 729.41 | 480.11 |
| Block 4 | 427.60 | 760.70 | 456.94 |
| Block 5 | 413.12 | 810.15 | 470.67 |
| Block 6 | 424.56 | 746.31 | 573.47 |
| **Median** | **426.08** | **759.50** | **475.05** |

Every permutation of launch order ran once. Each launch made one interpreted
and eight native calls. A hit took a median 242.56 ms for cache lookup and
validation; the no-cache arm took 188.85 ms to compile and link. Loading
the library and finding its export still cost 149.61 ms on a hit. Warm
execution of all eight calls was 1.388 ms both with and without the cache.
The geometric mean of the within-block whole-process hit/no-cache ratios
was 1.120 (95% log-paired *t* interval 1.003–1.250). These measurements
describe the discovery-at-launch candidate only.

For the subsequent design the question is whether pinning tool selection
at package time saves wall time **after** revalidating the on-disk build
inputs. Skipping Clang alone did not answer it.
