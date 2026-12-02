# Cross-process cache measurement

AI-authored diagnostic for the opt-in Darwin desktop JIT. This times the
public launcher from process creation to exit, not an in-process call to a
cache lookup. The workload performs nine calls of 100,000 ordered reciprocal
squares. The first call is interpreted even on a hit. Each later call must
reach the actual native return boundary and match the interpreter result.

The three arms have the same inputs and scheduling:

- **Uncached (`off` in raw data):** ordinary `BENDER_JIT=clang`, code cache
  off. This arm still runs native code.
- **First use:** a fresh private cache directory for this launch.
- **Hit:** a fresh process using the same previously primed private cache.

Twelve complete blocks use all six launch orders twice. Each hit must report **zero
compiler invocations**; both other arms must report one. A separate audited
fresh-process hit uses different numeric arguments and checks the exact
signed-zero result. The Python process-launch audit fails if the controller
tries to launch Clang or the linker; it complements the runtime's actual
native entry and return counts. This is reuse of validated locally generated
machine code, not a new PGO optimization or a faster warm arithmetic loop.
All three timed arms request native execution; the comparison does not
recommend compiling rather than interpreting a nine-call program.

The [discovery-at-launch baseline](discovery-baseline.md) records the
initial negative result that motivated moving toolchain selection out of
each hit. The pinned-recipe audit permits only the native host as a child
of the controller.

The [native PGO experiment](../native-pgo/README.md) tested recompiling the
same JIT unit with execution counts. That profiled library is not inserted
into this cache. A future promoted variant would need its own recipe and
profile identity, semantic replay, and a demonstrated gain; it must not
overwrite the selected code of a running VM.

```sh
make desktop-jit
python3 -I bench/micro/desktop-jit/code-cache/measure.py build/bender-jit NEW_SCRATCH
python3 -I bench/micro/desktop-jit/code-cache/replay_hit.py build/bender-jit NEW_SCRATCH/reused NEW_REPLAY
python3 -I bench/micro/desktop-jit/code-cache/constant_check.py build/bender-jit NEW_CONSTANT_CHECK
```

### Pinned-toolchain result

On arm64 macOS, a hit saved about **109 ms** compared with recompiling on
each launch. A first-use miss cost about **107 ms extra**. These are
differences of medians from [12 paired blocks](results.json) on public-base
candidate `b7ed6fc64`, not a prediction for other functions or machines.
The paired geometric-mean hit/no-cache wall-time ratio was **0.749**
(95% log-paired *t* interval 0.725–0.774).

| Median, milliseconds | No cache | New cache | Hit |
|---|---:|---:|---:|
| Whole process, launcher start to exit | 429.17 | 536.39 | 320.40 |
| Live C emission | 8.13 | 8.17 | 8.17 |
| Cache lookup and checks | — | 23.79 | 62.36 |
| Compile and link, including input preparation | 164.35 | 132.36 | — |
| Load library and find export | 171.07 | 170.83 | 170.55 |
| Publish verified artifact after native execution | — | 113.61 | — |
| Eight post-threshold calls together | 2.10 | 2.10 | 1.35 |

Each timed process performed 4,024 native entries and 6,404,048 native
operations, completed eight native returns and produced
`0x3ffa519be5fbb345`. Loading the library remained the largest measured
cost on a hit. The short warm samples varied within each arm; this
startup experiment does not establish improved kernel throughput.

The audited fresh hit used new arguments, preserved negative zero, and
launched only the host. [Replay on the staged dylib](replay.json) matched
all 14 completed results and 27 park records byte-for-byte against the
existing trace. [Changing only a numeric constant](constants.json) left
the bytecode words identical but caused a miss and changed the result;
restoring the original constant hit the original entry.
