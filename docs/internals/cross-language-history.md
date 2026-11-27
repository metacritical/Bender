# Cross-language benchmark history (AI-authored)

One row per program and measurement. Ratios are paired median wall-time ratios;
smaller is faster. Missing ratios are shown as an em dash. Git HEAD identifies
the source revision, while the result root manifest contains toolchain,
artifact, selection, and quiet-check provenance.

| Date | Git HEAD | Program | Size | Best Bender arm | Best Bender / sbcl-best | Best Bender / C | Best Bender / Rust |
|---|---|---|---|---|---:|---:|---:|
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | fasta | perf | bender-native | 10.348621 | 10.436755 | 10.254947 |
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | binary-trees | perf | bender-native | 16.721306 | 7.434113 | 7.353894 |
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | mandelbrot | perf | bender-native | 9.279549 | 11.563017 | 11.939084 |
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | revcomp | perf | bender-native | 2.696580 | 1.847011 | 13.480268 |
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | k-nucleotide | perf | bender-native | 1.127472 | 10.429623 | 8.483682 |
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | regex-redux | perf | bender-plain | 1.716159 | 0.786183 | 3.316984 |
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | nbody | perf | bender-native | 40.950306 | 49.924840 | 50.992624 |
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | spectralnorm | perf | bender-native | 19.189779 | 26.975066 | 26.987945 |
| 2026-11-25 | d3ad955add66da8b038dc159eebbb0148a0b723f | fannkuch | perf | bender-plain | 13.653904 | 20.972725 | 16.298812 |
