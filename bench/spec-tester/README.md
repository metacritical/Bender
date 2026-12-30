# Spec tester benchmark

This AI-authored benchmark exercises `bender.spec.tester` and `s/valid?`.
Use Python 3.9+, macOS or Linux (`wait4`), and a C compiler. From a dedicated
checkout at the revision to measure:

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
python3 bench/spec-tester/run.py > spec-tester.json
```

The runner builds temporary native AOT (`--release --no-wpo`) and WPO
(`--production`) applications and runs the same source on the VM. Native
builds allow VM fallback. JIT, profiling and incremental builds are disabled.
The default is three fresh processes per mode in rotating order; use
`--samples 1` for a smoke test.

- Seed 12345 selects 4,096 pairs from the full signed int32 product.
  Validation checks those pairs and 4,096 invalid variants. Permutation
  generation enumerates all 720 orderings of six distinct integers.
- `property` checks addition on newly generated pairs. `detect_failure`
  measures one `t/check` through its first failure, row 3,072, without
  shrinking. `shrinking` times 64 two-row replays including detection,
  each reducing 1,000,000 to 37 in 28 probes.
- Serialization and deserialization each process 73,758 bytes in memory.
  `replay` checks the return Spec; `reference` compares addition with
  subtraction of a negated operand on the same decoded rows.

JSON includes raw monotonic wall seconds, median durations, rates derived
from the medians and source hashes. Timers exclude startup, compilation,
preparatory GC and result checks. Peak RSS in bytes covers the entire
workload process including setup and checks; the mode reports its maximum
across samples. An unexpected checksum, result, timing or changed source
fails the run. Compare results on an idle host with the same build settings.
