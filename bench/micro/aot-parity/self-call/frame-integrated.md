# Fibonacci Candidate A: opt-in same-archive suite arm

AI-authored integration and verification under user direction. The new
`combined_amortized_mandel_fib_frame` arm is the amortized matrix + Mandelbrot
control with **one exact ten-word Fibonacci shape** enabled. It is not a
general recursive tier, a suite parity result, or a default change.

`--native-fib-frame` requires `--native --no-auto-pgo` and an enabled macOS
arm64 Clang static runtime. Admission compares the CFG, encoded words,
six slots, exact flags, fixed unary arity, and empty constants, nested defs
and captures; a renamed exact clone still matches. The image publishes a
hidden descriptor. The runtime verifies the live definition independently,
and ordinary images never publish it. Native execution starts only at PC 0
with default FPCR and an exact integer `+0..20`. Each panel binary links the same
archive; the Fib arm reuses the exact sealed control image C, and panel
builds reject any native C change beyond descriptor publication.

## Untimed checks

- All 21 `fib(0..20)` output boxes matched the shared vector SHA-256. A
  no-flag image linked against the **same** archive did not attach the
  descriptor and returned the same bytes. Julia confirmed 21,891 frames
  and result 6765; Bender matched the 58/51 retry split at PCs 5/7.
- The 1,265-case differential matched 1,811 real resumes, 1,010 parks and
  109,008,706 ordered trace words. It forced a collection at each GC gate,
  exercised both 64-transition exit directions, observed two stack growths,
  entered all nine nonzero PCs via the VM, and refused 16 structural
  mutations. A queued peer saw PC 7; the worker finished through 109 parks.
  The audit also passed with ASan/UBSan; ASan emitted its existing
  stack-switch `__asan_handle_no_return` warning.
- LLDB checked the **unmodified smoke binaries** in `build/fib-production-smoke`
  (`bbc8336f` control, `4462745e` opt-in): `timeit`'s Fibonacci thunk
  passed literal 20 as `0x4034000000000000`. That tail frame stayed in the VM;
  the first ordinary recursive child entered the guarded native body with
  19. The matched control completed with zero hits at the same breakpoint.
  Disassembly showed a TLS lookup and calls to the cold collection seam
  only, not generic frame, poll or GC-predicate calls.
- The unscored smoke panel verified all eight rows, full print bytes,
  installed native work, full DGEMM inputs/initial zero/output, Mandelbrot
  differential and full vectors, and the Julia preflight. The no-flag
  callgraph golden gate passed 497 cases against `6ba541be1`, including the
  suite. All seven existing Bender arms' native C/sidecars and the tested
  desktop JIT leaf/loop units were byte-identical to that revision. Two
  independent plain `--aot` emissions can reorder the marshaled lookup
  table; the launcher and lookup set matched, and actual VM/AOT output
  bytes matched their respective baselines.

The product executor has no per-edge audit counters. Do not infer frame
counts from executor entries, or infer Fib chained-call parity from the
legacy `native_continuations`/`native_returns` fields: those do not count its
private transitions. The separate audited build records entries and actual
pushes, pops and parks. Unsupported configurations do not admit the tier.
The portable-switch runtime rejected the flagged image. The split module
was compile-checked; Meson was wired but was not available to run. The speed
measurement below applies to the tested macOS arm64 Make build.

## Reproduce or score

From the worktree, with Julia and Xcode CLT installed:

```sh
mkdir -p build
make -j8 NATIVE_EXECUTORS=1 HAS_SHARED=0 > build/fib-runtime.log 2>&1
python3 -IB bench/micro/aot-parity/self-call/frame-integrated.py \
  build/fib-proof --julia julia --sanitize
python3 -B bench/micro/aot-parity/panel.py build/fib-smoke \
  --runtime "$PWD" --runtime-build-log build/fib-runtime.log --julia julia \
  --direct-print --normal-prep bench/micro/aot-parity/normal.py \
  --matrix-calls --mandel-register --fib-frame --cycles 2 --smoke
python3 -IB bench/micro/aot-parity/self-call/frame-suite-attest.py build/fib-smoke
```

The scored nine-arm panel ran on `5629e59fd` with two cycles (18 blocks,
`build/fib-full-panel-final/results.json`):

```sh
python3 -B bench/micro/aot-parity/panel.py build/fib-full-panel-final \
  --runtime "$PWD" --runtime-build-log build/fib-runtime.log --julia julia \
  --direct-print --normal-prep bench/micro/aot-parity/normal.py \
  --matrix-calls --mandel-register --fib-frame --cycles 2
```

## Scored panel

| row | control | fib arm | Julia |
| --- | ---: | ---: | ---: |
| `recursion_fibonacci` | 0.5355 ms | **0.1940 ms** | 0.0242 ms |
| process | 482.33 ms | 481.78 ms | 2025.89 ms |

The scored binaries (`4f4357de` control, `54157163` opt-in) were timed without
LLDB. The receipt records their hashes under `scored_panel`, separate from the
smoke run under `suite_attestation`. The Fibonacci row won all 18 pairs
(median ratio 0.365). The other seven median paired ratios were near 1
(parse 1.000, Mandelbrot 1.009, quicksort 1.002,
pi 1.001, matrix statistics 0.999, matrix multiply 0.995, print 1.004), and
all eight Bender checks and the full print bytes matched the live VM. The
separate Julia preflight passed. The arm is still 8.0× Julia's Fibonacci time.

`5629e59fd` moves the v2-activation fallback macro outside the `BENDER_AMALG`
guard so the module also compiles on the public branch, which has earlier
v2 activation code but lacks the frame-attachment counters. The final local
archive passed the untimed differential with the same counts and was used
for the scored rerun. The public cherry-pick was build-checked separately.

To check the [path-free receipt](frame-integrated.json) against the retained
original runs (a rebuild may produce different binaries):

```sh
python3 -IB bench/micro/aot-parity/self-call/frame-suite-attest.py \
  build/fib-production-smoke --verify-scored build/fib-full-panel-final
```
