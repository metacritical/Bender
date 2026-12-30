# Reproducing the December 18 CPU refresh

AI-run on an Apple M2 Pro (Mac14,10, 16 GiB) at Bender `ccdb102e0`, which
includes the plain-fiber GC pace change from 96 to 128 bytes per live block.
The host was not quiet: pre-launch load and swap were high, and all 27 timed
Benchmarks Game blocks were load-flagged. Treat this as a local screen, not
a quiet-host language ranking.

The Bender source columns use the same `DIRECT_JIT_LOOPS=1` build and differ
only in `BENDER_JIT_LOOPS`; verified native AOT is a separate control. The
indexed-reduction pilot is not enabled by these panel arms (it additionally
requires `BENDER_JIT_INDEXED=1`) and is reported separately in
[the indexed-JIT screen](../../../docs/recovery/source-jit-indexed.md#matched-multilingual-cpu-screen).

```sh
make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 </dev/null
export OPENBLAS_PREFIX=/opt/homebrew/opt/openblas
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools"
langs=bender-loop-jit,bender-jit,bender-aot-native,julia,c,rust,sbcl
sh bench/micro/bench-all --no-build-bender --blocks 3 --suites eight-row \
  --matrix-threads 8 --matrix-julia-threads 1 --langs "$langs" \
  --out build/cpu-refresh-eight </dev/null
sh bench/micro/bench-all --no-build-bender --blocks 3 --suites extended \
  --langs "$langs" --out build/cpu-refresh-extended </dev/null
python3 -B bench/benchmarksgame/game_fasta_reference.py \
  bench/benchmarksgame/expected/input.400000.fa </dev/null
python3 -B bench/benchmarksgame/compare-languages.py build build/cpu-refresh-game \
  --arms bender-loop-jit,bender-jit,bender-native,julia,c,rust,sbcl-best \
  --size perf </dev/null
python3 -B bench/benchmarksgame/compare-languages.py measure build/cpu-refresh-game \
  --arms bender-loop-jit,bender-jit,bender-native,julia,c,rust,sbcl-best \
  --size perf --pairs 3 --skip-quiet-check </dev/null
python3 -B bench/micro/desktop-jit/competitive-table.py \
  build/cpu-refresh-eight build/cpu-refresh-report \
  --extended build/cpu-refresh-extended --game build/cpu-refresh-game </dev/null
```

The FASTA input is generated and git-ignored; the generator verifies its
digest against the pinned reference. If a Game run stops on that missing
input in a fresh worktree, generate it and rerun with `--resume`.

Raw panel JSON, Game receipts, logs and build logs are retained under
`~/Bender-Recovery/2026-12-18/cpu-refresh-ccdb102e0/` with `SHA256SUMS`.
Generated benchmark C, objects and executables remain in the output
directories above, not in this report.
