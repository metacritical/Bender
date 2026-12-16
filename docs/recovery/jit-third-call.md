# Third-call JIT, loop pilot and PGO coverage

AI-authored experiments and AI-run measurements at the user's direction.
Base `fa910bb8c`. The original candidates remain preserved.

## Combined integration

At the user's direction, merge `38c94ed44` combines the third-call
experiment with the direct JIT pilot. Third-call admission and
exact-match collision probing apply to macOS direct ARM64 leaves only;
the opt-in loop pilot still waits for 256 qualifying entries. The combined
test runs both options simultaneously and checks the original loop count.

AI-run qualification: ARM64 default and loop builds, both full suites
(ordinary and GC/heap-verified), C6 records and GC gates, VM inlining,
GCC-16 syntax, installed AOT, both PGO harnesses, and 542 byte-identical
goldens against `fa910bb8c`. Rosetta x86-64 passed focused direct JIT and
loop checks. Linux IA-32 passed target-generated explicit, automatic and
hard-off ELF32 image checks, mixed-ABI refusal, original-PC resume and 512
whole-frame comparisons under QEMU. The package mirror needed a retry
with IPv4 and longer provisioning limits; the runtime and image checks
were the same.

With hard JIT off, 48 bench-size pairs produced identical outputs versus
`fa910bb8c`. Geometric mean instruction/RSS changes: native
−0.196%/+0.176%, VM −0.030%/+0.876%. The largest instruction increase
was +0.513%. Five alternating-order pairs reduced median VM peak-RSS
increases to +0.17% for record LRU and +0.25% for SHA-256. VM OpenSimplex
retained a +10.24% median paired peak-RSS increase (separate medians
12.52→13.44 MiB). Instructions were flat, no GC ran on either side, and
the separately reported peak memory footprint fell 0.62% on median paired
measurements. The difference is in the process RSS counter; its precise
attribution remains open. No JIT speedup is inferred from the off panel.

## Compile on the third qualifying call

`cluster2/jit-third-call` at `c1838bfff`, worktree
`/private/tmp/bender-jit-third-call`: `BENDER_JIT_EARLY=1` compiles on the
third qualifying call on the direct ARM64 backend. The first two calls
interpret; rejected inputs don't advance the counter. A hash picks the
starting cache slot. Exact words, length and frame layout are still checked.
If changed bytecode collides with a published plan, probe the remaining
bounded slots and warm the different bytecode separately. Old plans stay
immutable; a full cache or an in-flight publication falls back to the VM.
The option keeps AOT precedence and hard `--no-jit`. The 256-call control
and the Clang/TinyCC compilation policies are unchanged.

Fifteen alternating-order blocks used the same native AOT image with an
`eval`-created 24-operation leaf. Median first-batch milliseconds, including
any compilation, excluding startup:

| Calls | Off | Compile on 256 | Compile on 3 |
|---:|---:|---:|---:|
| 3 | 0.002 | 0.003 | 0.014 |
| 64 | 0.010 | 0.011 | 0.018 |
| 256 | 0.035 | 0.052 | 0.028 |
| 2,048 | 0.270 | 0.152 | 0.128 |
| 200,000 | 26.512 | 11.258 | 11.256 |

Direct compilation/publish was about 0.006–0.008 ms. Third-call admission
helped the medium-reuse case and lost on short-lived calls. These are
single-host diagnostic timings; the synthetic leaf does not justify
changing the production default or assuming all eligible sites pay back.

Full `make test` with `BENDER_JIT_EARLY=1`, the inlining gate, and source,
AOT, PGO, worker and hard-off execution checks passed on macOS ARM64. The
focused test holds bytecode endpoints and layout constant while changing an
interior word, and calls both versions after publication.

```sh
make -j4 NATIVE_EXECUTORS=1 </dev/null
python3 -I test/auto-jit-policy.py </dev/null
BENDER_JIT_EARLY=1 make NATIVE_EXECUTORS=1 TEST_JOBS=6 test </dev/null
python3 -I bench/micro/desktop-jit/third-call.py build/third-call-fresh.json </dev/null
```

## Resume a running loop

`cluster2/jit-loops-c6` at `f6a62d27d`, worktree
`/private/tmp/bender-jit-loops-c6`: staging of `fe11b611f` on C6. The Make
and Meson merge preserved C6's shared GC gate and the JIT headers. The
initial C6 tail-capacity check exposed a conditional `BenderVM` layout:
the probe build and its separately compiled C witness disagreed about
field offsets. `f6a62d27d` gives them the same layout. Probe dispatch stays
opt-in. Direct JIT policy, C6 record/GC checks, inlining and full suite
passed. Focused records and both GC gate targets also passed with heap and
GC verification. These runs don't replace independent integration review
or fresh combined-tree qualification on the other target architectures.

The pilot preserved original-PC resume, exact values, guards, polls and
debugger visibility. Six paired runs saved **15.19% retired instructions**
on the eligible 17-operation loop, with **+0.07% peak RSS**. The short
negative control compiled nothing (+0.006% instructions). LRU, idiomatic
N-body, SHA-256 and OpenSimplex had **zero native loop entries** on the
checked inputs. Their outputs matched with the pilot enabled and disabled.
The current subset is arithmetic-only; measured coverage remains the
reason to widen it, not a reason to lower the loop's threshold blindly.

```sh
make -j4 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit test-direct-jit-loop test-native-record test-run-vm-inline </dev/null
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-loop \
  ARGS='--pairs 6 --out build/jit-c6-fresh' </dev/null
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 TEST_JOBS=6 test </dev/null
```

## What built-in PGO identified

All 11 extended check-size outputs passed with the existing VM collector
enabled. The saved profiles have call counts and sampled per-original-PC
edge observations. Example call counts: LRU `lcg-next` 20,000, SHA-256
`lsr` 3,335,808, OpenSimplex `contrib` 4,194,304. Counts show frequency,
not exclusive CPU time; one long invocation can do more work than many
tiny calls. Rank backedges and call sites by observed work and verify the
actual bytecode before selecting a candidate.

The separate 50,000-step idiomatic N-body profile recorded 500,000
`pull-pair` calls, 500,000 inner closure calls, and 300,015 `reduce` calls.
Offline PGO passed replay and emitted guarded frame executors for
`pull-pair` and `move`; it emitted no raw kernels and didn't cover the
`reduce` traversal as a native region. This separates locating hot
code from verifying and lowering it. The next region should include
counted iteration and verified closure calls, with original-PC exits.
Use PGO offline to pick work; keep a cheap call/backedge signal for live
admission. Full profiling deliberately suppresses the experimental JIT
during collection and should not be required on the production hot path.

```sh
d=$(mktemp -d)
src=bench/micro/extended/nbody/bender/nbody-idiomatic.ben
env -u BENDER_NO_PROFILE BENDER_PROFILE=1 BENDER_PROFILE_OUT="$d/nbody.jdn" \
  timeout 120s build/bender --no-jit "$src" 50000 </dev/null
XDG_CACHE_HOME="$d/cache" BENDER_TOOLS="$PWD/tools" timeout 120s \
  build/bender --aot "$src" --native --no-jit --pgo "50000" -o "$d/nbody" </dev/null
```

Private receipts and a verified two-ref Git bundle:
`~/Bender-Recovery/2026-12-16/jit-third-call/`. The 114 checksums, a fresh
bundle restore through `fa910bb8c`, both ref tips and `git fsck --full`
passed. Bundle SHA-256:
`b0aa8ed5e7127da72703d8d9f84590166f4af2456b1240f20ec5f698fcdccd88`.
