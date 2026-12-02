# Train the native code emitted by the desktop JIT

AI-authored experiment under user direction. There are two independent
questions: can the next process **reuse an existing artifact**, and does
**recompiling with execution feedback** make that artifact faster?
This experiment answers the second question for the reciprocal-squares
reduction. It does not install anything into a persistent user cache.

1. Capture the exact translation unit and private export envelope requested
   by the real, live JIT compiler callback. Check native execution and the
   result bits. There is no source-level approximation of the executor.
2. Compile that TU with Clang instrumentation. Run it in a disposable linked
   training host at three argument sets; accumulate the raw profiles using
   `llvm-profdata merge`. Both strip-friendly cases and the zero-divisor
   guard path are exercised. The three training runs saw 1,632, 2,416 and
   4,024 native entries. LLVM's merged `unit.c:nx_1` profile counted exactly
   **8,072** entries and contained 181 instrumentation counters. No instrumentation runtime is loaded in a normal
   JIT process.
3. Build two ordinary, uninstrumented dylibs from exactly that TU with the
   same strict Float64 options, one with `-fprofile-instr-use` and strict
   profile mismatch warnings. Check held-out values and real quantum replay.
   The two artifacts produced bit-identical interpreter/native traces for
   all 14 returns and 27 parks, including slot values, original PC and
   remaining credit. They are position-independent code; neither one's VM
   pointers or runtime state are saved.
4. Ten alternating pairs of fresh host processes use the saved artifacts
   through the normal JIT verifier. Each newly emitted TU must match every
   byte of the training unit. Each run executes 1,025 calls of the held-out
   100,000-term reduction with identical result, entry and operation counts.

**Result on the M2 Pro:** plain `-O3` 0.1610 ms per warm call, native PGO
0.1596 ms. The *paired* PGO/plain ratio was **1.002** (exploratory 95%
interval 0.983–1.023); PGO was faster in 6/10 pairs. No demonstrated
performance gain and no automatic promotion. Collecting counters, merging
and rebuilding was real additional work. A matrix/branch-heavy application
may have a different answer. Bender's existing `--aot --pgo` uses VM-level
evidence (types, calls and branches) for emitter decisions; these Clang
profiles optimize emitted native code and are not interchangeable with that
profile format.

```sh
make desktop-jit
python3 -I bench/micro/desktop-jit/native-pgo/run.py NEW_SCRATCH
python3 -I bench/micro/desktop-jit/native-pgo/replay.py NEW_SCRATCH
```

[Build costs, training inputs, ten timing pairs, and hashes](results.json) ·
[Exact replay results](replay.json). Only the experiment's private trusted
artifacts are reused here; this is not a loader for third-party `.dylib` files.
