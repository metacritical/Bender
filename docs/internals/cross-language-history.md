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
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | fasta | perf | bender-plain | 9.798721 | 9.785696 | — |
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | binary-trees | perf | bender-plain | 15.404087 | 7.911759 | — |
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | mandelbrot | perf | bender-native | 3.934055 | 5.081979 | — |
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | revcomp | perf | bender-plain | 2.588322 | 1.847614 | — |
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | k-nucleotide | perf | bender-plain | 1.111699 | 10.341491 | — |
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | regex-redux | perf | bender-plain | 1.773799 | 0.820281 | — |
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | nbody | perf | bender-native | 37.316222 | 44.807876 | — |
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | spectralnorm | perf | bender-native | 15.530658 | 20.707948 | — |
| 2026-11-28 | 7b2708b18f67c9d62766e372db8648c5b2b85c30 | fannkuch | perf | bender-native | 13.168661 | 17.264364 | — |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | fasta | perf | bender-plain | 10.783339 | 14.396633 | 14.413828 |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | binary-trees | perf | bender-plain | 16.411652 | 8.055224 | 7.054988 |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | mandelbrot | perf | bender-native | 4.699305 | 6.292103 | 5.655739 |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | revcomp | perf | bender-plain | 3.958228 | 2.124707 | 23.992267 |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | k-nucleotide | perf | bender-plain | 1.008355 | 10.369689 | 9.107299 |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | regex-redux | perf | bender-native | 1.773572 | 0.799170 | 3.599853 |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | nbody | perf | bender-native | 39.280484 | 48.523372 | 55.209349 |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | spectralnorm | perf | bender-native | 15.597732 | 21.392861 | 20.878574 |
| 2026-11-28 | b08173f0a26d6acd6349eb7677c8e294b86f99bf | fannkuch | perf | bender-native | 14.232464 | 19.135554 | 18.412240 |
