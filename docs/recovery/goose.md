# Goose representations, allocation and exits

AI-authored recovery notes. See [GC prerequisites](gc.md) and [common
qualification](README.md). Numbered headings correspond to Goose tickets.

## 2

**Integrated C6.** At the user's direction, local `master` advanced from
`70194ee75` through merge `c2d212515` (candidate `8d4400263`) and two
AI-authored VM dispatch corrections to `6547d9879`. The first merged build
had seven VM instruction increases over 3%. On macOS arm64, Clang emitted
33 calls to `bender_gc_gate_scoped` in `run_vm`. `f5c34ff48` forced that
predicate inline and added it to `test-run-vm-inline`; inlining alone
still left seven increases. `6547d9879` moved the unlikely branch back
to the base nursery threshold. The scaled check still uses the shared
predicate, and a declined scoped check still reaches the global one.
`run_vm` returned to 325 out-of-line calls, down from 404 in the merge.

AI-run bench-size panel at `6547d9879` against `baa58271b` (same `src/`
as `70194ee75`): all 48 outputs matched. Geometric mean changes in retired
instructions / peak RSS were −6.00% / +0.22% native and +0.002% / −0.40%
VM. No VM instruction delta exceeded 0.29% in either direction. These are
whole-process counters, not wall-clock speedups.

| Native records | Baseline instructions | Integrated instructions | Change | Peak RSS change |
|---|---:|---:|---:|---:|
| N-body | 171,483,694,416 | 30,637,651,425 | −82.13% | −0.56% |
| Merkle trees | 15,194,256,482 | 16,923,524,177 | +11.38% | +0.03% |
| LRU | 77,301,267,973 | 86,761,435,472 | +12.24% | +5.42% |

The panel and four more alternating-order pairs with the same build hashes
gave median native RSS changes of +0.28% for ordinary LRU and 0.00% for
record LRU. The record LRU instruction increase persisted (+12.26% median).
GC counters matched on all three native record rows above. Investigate
guard and stack-reload costs in `cal-hash` and `lru-put` (see generated-C
review below); retain the pre-store exits and rooted caller return checks.

Both full suites, the release light-frame tests in both verifier arenas,
return-GC matrix, native record and call tests, GC policy and live tests,
VM inlining, GCC syntax checks, installation, PGO and 542 byte-identical
goldens against `70194ee75` passed. Use the [common gates](README.md#qualification-and-integration)
and [paired runner](../internals/gc-qualification.md) in a clean checkout
of `6547d9879`. For the focused checks:

```sh
make NATIVE_EXECUTORS=1 test-native-record test-native-return-gc test-run-vm-inline test-vm-gc-gate-policy test-vm-gc-gate-live </dev/null
make NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_BASE=70194ee75 </dev/null
```

### Earlier C6 experiments and review

**Records, Step 9 C6.** `baa58271b` already includes C1–C5, C7 and the
four record ports. Nbody-records fell from 355.6G to 169.6G instructions;
the array control was 27.70G. `b85271481` admits six strips via
`tools/native-loop-strip-record.ben` and the receiver, call, nest and plan
modules. Read `git show b85271481:docs/internals/records-step9-design.md`.
Check `callk` live receiver identity on entry and each reload, layout
changes, mixed joins, alias invalidation, exact FP order/status, index
ranges and VM-visible state on a taken poll. Keyword-as-callee `(:field r)`
needs separate evidence; it is not implied by a receiver check.

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
make NATIVE_EXECUTORS=1 test-native-record test-install-aot </dev/null
BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 make NATIVE_EXECUTORS=1 test-native-record </dev/null
bash bench/micro/extended/records-compare.sh "$PWD" check nbody </dev/null
bash bench/micro/extended/records-compare.sh "$PWD" bench nbody </dev/null
```

**Native N-body gate passed at `b85271481`.** The 2026-12-15 AI-run
comparison used a clean `baa58271b` control, rather than the earlier
169.6G historical reading. Both toolchains used the same inputs and byte
oracles on Darwin arm64, one thread, lanes off, no profiling or JIT.
All 32 outputs matched: four implementations × two compilers × one
1,000-step check and three 8,000,000-step bench runs. Whole-process medians:

| Native implementation | Instructions base → tip | Peak RSS bytes base → tip |
|---|---:|---:|
| Records | 171,484,013,115 → 29,992,951,531 | 11,534,336 → 11,567,104 |
| Array | 27,440,709,860 → 27,466,066,438 | 11,616,256 → 11,517,952 |
| Raw typed vectors | 770,712,984,859 → 771,087,243,153 | 11,583,488 → 11,370,496 |
| Experimental columns | 803,435,425,458 → 803,587,692,392 | 11,993,088 → 11,960,320 |

Records used **82.51% fewer instructions** at **+0.28% peak RSS**.
All three readings were below the 33G limit. Each control moved by less
than 0.1% in instructions. These are counters, not elapsed-time results.

The quick `records-compare.sh` above discards stdout. For the checked
comparison, use the separate harness from `c8c0761c5` as below. It selects
each binary's own tools and the same fixture library for both sides.
This does not require merging columns. Start from the repository root
with fresh paths, Python 3.10+, a host C compiler and macOS `/usr/bin/time -l`:

```sh
root="$PWD/../c6-replay"
mkdir "$root" || exit 1
git worktree add --detach "$root/runner" c8c0761c5
git worktree add --detach "$root/base" baa58271b
git worktree add --detach "$root/tip" b85271481
for arm in base tip; do
  make -C "$root/$arm" -j2 NATIVE_EXECUTORS=1 </dev/null || exit 1
  for size in check bench; do
    repeats=1
    if [ "$size" = bench ]; then repeats=3; fi
    python3 -B "$root/runner/bench/micro/columns/measure.py" --mode native --suite nbody \
      --bender "$root/$arm/build/bender" --size "$size" --repeats "$repeats" \
      </dev/null >"$root/$arm-$size.json" || exit 1
  done
done
```

The original four JSON receipts are in the local recovery directory under
`addenda/c6-b85271481/`. Inspect `trials` and `medians` for `records`;
the harness's columns limits are unrelated to C6. Next witness strip
entries in a separate diagnostic pass, run VM controls, and compare
binarytrees, merkletrees and LRU. Require independent review, full tests
and matched integration gates. C6 does not depend on B2.

Sol's read-only review found no C6-specific blocker but identified an
inherited parity issue: the VM may collect after a successful record
`put` (`src/core/vm_tvec.h`), while both C5's boxed ladder and C6 omit
the check. Force pressure at the store and compare the original-PC
continuation and collection order, not just publication at the latch.
An AI-run debugger probe at `b85271481` charged 20,000,000 bytes on
entry to `two-calls` with budget 3. The VM collected at store PC 7 with
two credits left. Both the forced boxed path and the admitted strip
first collected in the harness at PC 10 with zero credits. A successful
latch test alone masks the difference. Route pressured stores to the VM
before mutation; never replay an already stored value or collect with
unpublished strip-local roots. The new local field-site analysis still
needs the requested Opus signoff.

`e08fc7499` guards the strip before borrowing roots and returns pressured
boxed stores to the VM before mutation. The AI-authored regression also
checks an earlier array store, fused C call, rejected numeric store and
next-PC native re-entry. Review found that explicit pushes can collect
first. With one credit, `early-push2` on this revision interrupted at
the call without collecting. A pre-push VM exit collected with saved
frame PC 3 instead of 0: the interpreter's push does not commit its PC.
`92faab2d1` publishes the boxed arguments, checks GC, invalidates cached
verdicts after collection and resumes in the VM at the following word.
The tests check all three widths, caller identity, pending values, credit,
continuation and re-entry. They passed normally and in both verifier
arenas using the `b85271481` runtime. Rerun §8.3 of
`git show 92faab2d1:docs/internals/records-step9-design.md`. Check light
frames separately, minor pressure, scheduler refill and the opt-in
format-fusion path (pressure can rise between formatting and mutation).
Repeat the N-body gate on the combined correction.

**Keep `92faab2d1` out of master.** Review found additional saved-PC
cases outside the single-major fixtures: `(string (r :real) n)` executes
a `callk` that commits in the VM but not on a boxed record hit. A push
requiring capacity growth exits through a boundary that commits the push
PC. Consecutive `push3; push2` can have separate scoped and global minor
checks, with a different saved PC after the first exit. Compare the
saved frame PC, original resume PC and pending arguments separately.

**AI-authored follow-up `0e1d4e73f`** stages `59cd4b436` on `ab7a70b4d`.
`29996091d` uses bit 2 in the existing frame contract for record writers
with explicit pushes. Bit 1 still means a light frame. Keep the saved
frame PC separate from the VM resume PC. Review cleared `NEXT`, partial
strip exits, in-place latch refill, light VM exits and inline tail return
at `a09c3721b`. Its `-O0` runtime passed 11 allowlist tests, native
records, nine call-edge sites, GCC syntax checks and both verifier arenas.
Do not promote its staging merge `60b299fae`: all six N-body strips
compiled but the first `advance` nest never ran.

`f2f8bd6c2` uses physical C-frame room instead of the logical safety
margin and preserves the VM push for a fused tvec read at capacity 15.
`a8470e50a` and `59cd4b436` preserve light `array/new-filled` header
growth in record images. VM and both light entries collect at CALL PC 3
with capacity 16 → 40 or 20 → 20. Both focused suites passed normally
and with arena 0/1 verifiers; the live N-body probe requires 1,000
executions of each outer `advance` loop, exact energies and zero refusals.
Non-record binarytrees C matched `baa58271b` including three constructor
sites. Check inline tail **entry** growth independently of return, then
run the optimized gates and remeasure the panel. Rerun `make
NATIVE_EXECUTORS=1 test-native-record </dev/null` and consult
`git show 59cd4b436:docs/internals/records-step9-design.md`.

**AI-authored nested and inline checkpoints.** `fc634f6a9` propagates
store sensitivity both ways over light call edges. A tail allocation
returns through the light chain; the first non-tail caller pops, roots
the result, checks GC and reloads its frame. `b4bafcd1a` covers physical
replacement and nested call capacity at profiled inline tail entry.
`69b20575a` reproduces three failures on `59cd4b436`. With `7d3a91746`,
the growing second call collects at leaf PC 0 with two polls left and
neither result published. Array and record tail constructors collect at
writer CALL PC 1 with one poll left and the result rooted. The probes
witness real internal entry. All three scripts (light GC, strip, tail
capacity) passed normally and with both verifier arenas. Sol review
cleared the scoped code changes for qualification. `566376360` stages
this on `ac29d8960`. `e776e4943` adds test-only `21b160d6c`: both IEPs
entered through one intervening tail hop, no VM fallback before collection,
same rooted result checkpoint in all three configurations. Carry this
test forward; repeat optimized gates and the paired panel.

**AI-run checkpoint qualification.** `566376360` passed the optimized
build, allowlist, native records, call edges, private-call matrix, inline,
installation, compiler parity, PGO, both record verifier arenas, GCC and
542 goldens against `baa58271b`. It stopped at `test-native-return-gc`:
the direct return bypassed the trampoline's observation hook. Disabling
direct edges restored the witness. `1d4d46814` includes the multi-hop test;
`d2c5e1222` adds a separate `BENDER_NATIVE_EDGE_RETURN_GC_HOOK` and checks
both routes. The focused overlay passed (VM 8, native 11, direct 6).
The matching `d2c5e1222` build passed the focused tests, light checks in
both verifier arenas, GCC and `make NATIVE_EXECUTORS=1 test-native-return-gc </dev/null`.
All 12 runs (default, budget 1, portable, non-NaN-boxed, no-interrupt and
sanitized, each with and without direct edges) observed VM 8 and native
11. Direct observations were 6 except no-interrupt (8), and zero in every
trampoline control. Both full suites passed. In the AI-run bench-size
panel against `baa58271b` all 48 pairs matched. Geometric mean changes
in retired instructions / peak RSS: native −5.73% / −0.06%, VM +0.04% /
+0.27%. Native N-body records fell from 171,500,715,705 to 30,641,616,484
instructions (−82.13%, RSS +0.57%), below the 33G target. **Earlier hold**:
native instructions rose for record Merkle trees (+11.15%), record LRU
(+14.85%) and integer parsing (+5.76%); ordinary native LRU RSS rose
4.02%. The GC counters matched in all four cases. Receipts:
`bender-c6-return-check/build/qualification-d2c5e1222/pairs/`.

Independent AI review compared generated C. `cal-hash` gained a
pre-store pressure check, pre-call pressure and capacity checks, and a
return gate with stack reload. The two LRU entry variants together gained
61 static pressure checks (32 stores, 18 pushes and 11 call edges).
Measure a cheaper live check at the same PCs. Integer parsing emitted
identical native C; page faults rose from 6 to 36 on the candidate.
That is a correlation only. Repeat parse and ordinary LRU in both orders.

**Live pressure check.** `448c6bd31` inlines the same pressure test at
the existing checkpoints. Its interim entry symbol cannot link to ABI 4.
Regenerate those artifacts with `b4b042b45`, which uses the existing
entry symbol and enforces assertions after caller flags. Both ABI 4/5
mixes linked and fell back to the VM. Independent Sol review cleared
the correction. The combined staging point `8d4400263` passed optimized
correctness checks against both `d2c5e1222` and `baa58271b`. See the
integrated results above for the remaining cost tradeoffs.

**AI-authored format candidate, separate from C6.** `2ae71ca25` protects
spare destination bytes on errors and observes both CALL polls. `cbb583e79`
refuses scratch reuse (`mkscr`) and failed-frame inspection (`err`) before
the elided result dies. It admits the buffer length/compare path with a
live number guard. A blanket 20-byte bound per decimal still declined
100,000/100,000 print calls. Counting actual digits restored 98,989 hits.
`0917738a2` uses integer classification before polling: the earlier helper
raised `FE_INVALID` on a signaling NaN even with one credit remaining.
`29f493b2a` combines this with `02a4bcfad` using `gc_minor_extra` and gave
98,148 print hits. Both runs matched all 1,177,795 independently checked
bytes (SHA-256 `4d7473befa4e99ff5943720b5d265f0c7572c26840dbda1a0c683d768408a808`).
The 15-case differential matched with 5,003 hits in each. These are
coverage counts from `-O0` runtimes; repeat optimized instruction/RSS,
sanitizer and full gates before promotion. GCC-16 syntax checks passed.

`826586f02` fixes a second FP problem: Clang's x86-64 unsigned conversion
raised `FE_INEXACT` when sizing `%d` with `7` before a first-CALL park.
Signed conversion and negation are exact within the validated ±2⁵³ domain.
The Rosetta regression failed on the parent and passed after the fix.
The differential and print counts above repeated on `826586f02` and
`f11ab39ff` (with 5.6); the latter passed the GC policy, dispatch and
scoped-mode controls. Use `4e330f456` for the isolated optimized gates.

**AI-run isolated qualification.** `4e330f456` passed normal and verified
full suites, both leaf verifier arenas, Rosetta, GCC-16, ASan/UBSan,
VM-inline, panel PGO, installation and 542 byte-identical goldens against
`dd5673f94`. The optimized print run retained 98,989 hits, 1,011
refusals and the same 1,177,795 bytes. `f8e3986a6` stages this on
`164565163` with only task and recovery notes differing.

All 48 bench-size pairs matched `baa58271b`. Geometric mean changes
(instructions / peak RSS) were +0.328% / +0.051% native and −0.063% /
+1.318% VM. **Hold:** native print rose 769,151,722 → 841,637,348
instructions (+9.42%), with identical peak RSS, six majors and three
fiber minors. The path now validates integer widths, tests prospective
pressure, formats into private bytes and polls twice. Isolate that cost
before promoting. No quiet-host timing claim. Repeat the >3% RSS rows:
native N-body records +3.79% and LRU +3.44%; VM binary trees records
+4.19%, Merkle trees records +4.50%, SHA-256 +6.43%, OpenSimplex
+10.03% and matrix statistics loops +4.20%. Each had identical recorded
GC counters. Receipts: `bender-format-master-check/build/qualify-4e33/panel/`.

**AI-authored follow-up `e6fe12b99`.** The signed decimal subset uses
the already proven width to write backwards into private scratch after
the first poll. Both formatters share the VM's digit-pair writer. The
prospective check subsumes the zero-growth check. The pressure test now
exercises an already-due major, every decimal power through 10¹⁵, ±2⁵³,
negative zero, escapes, NUL termination, an unused argument, a 512-byte
exact fit and overflow. The ARM64 `-O0` and Rosetta optimized helper
checks, GCC-16 modular and amalgamation syntax, leaf and differential
checks passed. The 15-case trace and print hash and counts matched the
parent. Use `bender-format-decimal-qualify/build/decimal-e6fe/` for the
optimized comparison; do not infer a win from the reduced work alone.

```sh
make NATIVE_EXECUTORS=1 test-native-format-x64 </dev/null  # macOS Intel or Rosetta, Apple Clang
make -j2 NATIVE_EXECUTORS=1 CFLAGS=-O0 test-native-leaf-call check-native-format-fusion </dev/null
# On the GC 5.6 combination:
make NATIVE_EXECUTORS=1 CFLAGS=-O0 test-vm-gc-gate-policy test-vm-gc-gate-live test-vm-gc-gate-global test-gc-scoped-mode </dev/null
```

## 3

**Stopped by design §11.** Preserve `cluster2/integration` at `c8c0761c5`.
The library, builder, freeze/slice/marshal support, GC stress, packaging,
pool experiment, runner and million-row witness belong together there.
The implementation passed 1,025 builder, 29 marshal, 150 pool and 103 GC
assertions. The frozen representation scaled well but construction failed
all three VM gates. The [decision and exact replay commands](../internals/defcolumns-gate.md)
record baseline subtraction, byte oracles, inputs and thresholds.

Use explicit typed vectors for structure-of-arrays. Reopen only with a
different construction strategy that preserves atomic append, validation,
failure state and width/encoding errors. Repeat all three gates before
bringing back prelude, install or pool changes. `40189c7ee` includes columns;
its passing qualification does not apply to `cluster2/qualified`.

## 8

**Form A — deferred.** Read the [link design](../internals/goose-narrow-index-links-design.md)
and `git show e8d767d75:docs/internals/goose8-link-probe.md`. Depth-10
output checks passed, but both generated controls still used wide links.
The proposed 16-byte offset unit cannot represent successive 24/40-byte
strides. After C6, specify offset unit, nil sentinel, address bounds and
wide fallback first. Verify round trips at every alignment and at the
largest encodable offset. Compare wide, padded narrow and compact narrow
layouts with the same allocator and source. Inspect emitted loads and GC
tracing. Require ≥4% fewer cycles **and** ≥2% fewer instructions; ordinary
tree output alone cannot qualify a new layout.

**Form B — stopped with [#3](#3).** `744a1ab21` has checked `:u32` pool
links with zero reserved for nil. Keep handles, ownership and out-of-range
tests. If #3 ever reopens, check backing replacement, invalid links,
capacity and marshal round trips as separately labelled library workloads.
Never substitute a custom pool in the binary-trees comparison.

## 9

**Destination passing and [P4](profiles.md#p4) share one exit contract.**
Read `git show fd87bf2c5:docs/internals/goose9-p4-exit-audit.md` and
`git show fd87bf2c5:docs/internals/tier-a-deopt-replay.md`. `cdf6e7ac4`
reproduced `@[7 9.5]` instead of `@[4 9.5]` when a successful child's
write replayed. `dc600c5bc` refuses unsafe composition; `0e6e9aaca`
requires actual bytecode `tcall` for tail emission. Eighteen retained
bodies matched byte-for-byte. Subsequent fixes through `fd87bf2c5`
guard pushed-slot lifetime, hidden arguments, callable container indexes,
`:u64` allocation and branch boundaries. That revision still has two bugs.

**Resume from `3c0ee3a31`.** Its ancestor `0460f3036` merges `b3b05cfc6` onto `583e03b40`
and adds the original mixed-literal `tail-get` alongside the bound-value
positive case. On the parent repair the original suite passed 29/30:
the reused field-value slot prevented native admission, but the result
matched the VM. Keep this as an explicit negative case until a sound
snapshot proves both admission and field values. In `tools/infer.ben` and
`tools/callgraph-tier-a*.ben`, check the per-PC alias proof for `movn`
and `movf` and kill keyword evidence on register writes and block changes.
`test/suite-native-shape-lifetime.ben` runs the same assembled definition
in the VM and through real inference. Before repair:

* A numeric `movn 2 3` before `mktab 3` disappeared because slot 3
  became shaped later. The VM returns 17; generated C read uninitialized
  `s2`. Require the numeric move and permit elision only at proven aliases.
* `ldc 0 :a`, `ldi 1 10`, `addim 0 1 1`, `push2 0 1`, `mktab 2`,
  `callk 3 2 :a` returns nil, not 10. Repeat for an explicit pushed read
  and a write. Resolve a pushed key at push time; overwriting a pushed
  field value still requires boxed fallback.

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
for t in native-shape-lifetime native-struct-shape native-array-result native-arith-alias native-kernel-int-exact; do
  BENDER_TOOLS="$PWD/tools" BENDER_NO_PROFILE=1 ./build/bender --no-jit "test/suite-$t.ben" </dev/null || exit 1
done
make NATIVE_EXECUTORS=1 test-native-tier-a-deopt test-native-call-edges </dev/null
make NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_BASE=583e03b40 </dev/null
```

Sol review found two more failures on `0460f3036`. The AI-run native
images returned `2.25` rather than `2.75` on a skipped integer assignment
and failed C compilation with duplicate struct and variable declarations
when an earlier numeric-key table shared the later table's slot (34/38).
`c6b4639cb` fixed both. Follow-up review found that a preceding `callk`
could move the constructor and that a missing incoming value could leave
an uninitialized C local (59/61 lifetime checks). `3c0ee3a31` uses the
remapped `taccs` constructor PC and drops the width proof if either
incoming path lacks a value. Read its `docs/internals/tier-a-deopt-replay.md`.

With the matching `583e03b40` runtime and revised tools, 61 lifetime,
38 native struct and 65 array checks passed both normally and under GC,
heap and old-holder verification. Also passed: 148 arithmetic alias,
43 exact-integer and 18,573 superop checks. Independent Sol re-review
cleared the remapping and missing-slot fixes and repeated 61/61 lifetime
checks in both modes. The broader deopt signoff is still open. Verify pending
arguments across arithmetic, `pwrite`, branch joins, arity and zero-arg
stack emptiness. Inspect emitted C for the two reproducers, then full tests,
goldens, matched instructions/RSS and independent review.

`3c0ee3a31` passed optimized deopt, call edges and inline. Its expanded
goldens failed: 40 stdout differences and three `cg-struct` C files
that initialized an unused `:double`. `20067073a` rolls back the literal
pool on rejected kernels and dispatch groups. All 40 affected cases and
`cg-struct.plain` now match the `583e03b40` artifacts; the `table-open`
and `Point/set-*` refusal diagnostics still differ. Review them against
`git show 20067073a:docs/internals/tier-a-deopt-replay.md`. Focused
lifetime, struct and array checks passed 61/61, 42/42 and 65/65.

Both `583e03b40` and `20067073a` emitted standalone C with missing
`BenderKeyword` and literal storage, then passed `false` to the numeric
oracle printer. `2b1570b71` refuses library-only samples before registering
a callable kernel, drops their literals and pairs boolean C inputs/results
with real boolean VM values. The AI-authored
`test/suite-native-standalone-samples.ben` compiled, ran and byte-compared
the remaining mixed grid (9/9 ordinary and verified). Both optimized full
suites passed at `2b1570b71`. The expanded golden command returned 2:
40 stdout differences relative to `583e03b40`, with matching generated
files, status and stderr. Four were `Point/set-x` or `Point/set-y` refusals
and 36 were added `table-open` reports (`thunk` and `make-lru`). Do not
apply this classification to later compiler changes.

All 48 `2b1570b71` bench-size pairs vs `583e03b40` matched output.
Geometric mean instruction / peak RSS changes were −0.136% / −0.499%
native and −0.029% / −1.599% VM. VM OpenSimplex alone exceeded +3%:
11,943,936 → 13,320,192 bytes (+11.52%), with slightly fewer instructions
and no collections. `src/`, Makefile and Meson were identical but the
compiler binary hashes differed. Five AI-run matched rounds using
`834482ced:bench/micro/extended/gc-qualification.py` with `--size bench
--only opensimplex` did not reproduce the increase. All ten pairs matched
output, with the original binary/library hashes and zero collections.
VM peak RSS changed −0.56% at the median (−1.12% to −0.11%), native
+0.82% (−2.11% to +2.87%). Median instructions changed +0.001% VM and
−0.005% native. See `bender-tier-a-samples/build/tier-a-2b15/peak-recheck/`.

**AI-authored fallback registration repair.** `d2654d271` on `2b1570b71`
reproduces a conflicting `sq` registration. The integer call returned 81
but the dynamic `1.5` call reached a stale closure and returned 777 instead
of 2.25. The installer returns the current boxed closure on refusal and
the wrapper on success. A bare call shifted later capture slots, refusing
executors 5 and 6; the final constant-true `if` reserves the slot first.
The dispatch suite failed 28/29 on the parent, passed 29/29 after repair.
Plain and PGO kernel/executor coexistence and dispatch passed normally
and in verifier arenas 0/1; joint dispatch 27/27 and signed-zero AOT
34/34 passed normally. The AI-run expanded comparison against `2b1570b71`
returned 1: 68 of 677 cases differed, exclusively in `gen/native.c`.
All 68 textual diffs replaced the ignored install result and nil return
with a return of `argv[1]` on refusal or the wrapped C function on success.
See `bender-boxed-install/build/boxed-goldens/`. This explains that
installer delta only; compare later emission changes separately.

Independent AI review found the environment still exposed the rejected
wrapper. An alias obtained via `curenv` before the definition and a lookup
after it both returned 777. `455b738da` keeps the `native/<name>` C
registry identity but omits that environment binding for entry wrappers
needing boxed originals. The lexical installer picks the callable. Both
lookups now fall back to `sq` and produce 2.25. Dispatch went from 29/30
to 30/30. Plain and PGO coexistence, deopt, imports, cross-VM marshalling
and a standalone embedding smoke passed. The non-entry and standalone
bindings remain public. For manual AOT builds define `BENDER_AOT_NATIVE_INIT`
on **both** C files. Inspect the split registry deltas separately from
the earlier installer-only diff. **Do not integrate `455b738da`**: the
`(or late sq)` check masked a missing binding. A core `identity` homonym
returned 9 instead of 81 and the standalone registration order changed.

**AI-authored authority follow-up.** `d4c002847` publishes the selected
callable at its definition and keeps the original standalone registration
order. `3f77c6344` rejects duplicate entry names (4 vs 102) and raw calls
without an exact callee load. Follow the owning frame and require a single
dominating closure write before capture, including a veto for sibling and
descendant `setu`s. A reassigned capture previously returned 49 vs 107.
`66e999302` combines these branches. The unprefixed import `outside`
still returned 64 for 8 but panicked on `1.5` (37/39 dispatch assertions).
`c7f7b3dd5` certifies the real scalar import and rechecks it in mkimage
before installing the boxed original. Changing just a module constant
between builds leaves the new bytecode in control (28 and 5.25).
See `docs/internals/native-linked-kernels.md` on the candidate.

Authority 52/52, dispatch 39/39, linked 13/13 and joint dispatch 27/27
passed normally and in both verifier arenas. Callgraph 265/265 and Tier-A
deopt passed normally. Array results initially failed 61/65: a function
parameter with just a call-map entry cannot justify a raw call. Test-only
`e77b362dc` assembles an actual owner with immutable captures and retains a
negative function-argument case. Array results passed 66/66 in all three
configurations. These runs used the compatible `583e03b40` build. Rebuild
at the candidate and run `test/suite-native-{entry-authority,dispatch,array-result}.ben`
individually with `./build/bender --no-jit` before the complete gates.
Review generated changes, check kernel and executor coverage and measure
costs. The candidate has earlier S1 ancestry; it is not a joint signoff.

**AI-authored corrections after independent review.** The review of
`c7f7b3dd5` found that the surviving closure can belong to a *nested*
definition. In `52c184d5a`, require the source and position of the root
`clo` to match the unique top-level declaration. `6c0fa3646` carries the
refused names through `native-entry-boxed.txt` and publishes the original
at its definition. The nested call and later `eval` give 81 and 102,
including same-line controls. `40eaca856` stages these fixes with S1;
the fresh `-O0` build and 14 focused suites passed, including entry
authority 70/70, array results 66/66 and callgraph 265/265.

`b3f44d6e6` prevents user `get`, `put` or `curenv` bindings from
intercepting compiler-generated publication. It also keeps declaration
metadata and separates the installer registry key from a hinted entry
named `dispatch-set-boxed`. Dispatch 51/51, authority 52/52 and plain
and PGO executor checks passed normally and in both verifier arenas.
Follow-up `f151d4084` covers plain hinted descriptors and the imported
installer homonym (dispatch 63/63 on the compatible runtime). A mechanical
merge calls a removed helper; `5692f55a1` consults the proven entry ID.

For inferred integer `x`, `(+ (+ x 1) (- 0 x))` at `2^53` returned 1
instead of the VM's 0. `e64a91eae` rounds unhinted additions, subtractions
and products at each operation. A product can lose precision even with
an input below `2^53`. The regression passed 15/15 and checks actual hits,
the raw caller and explicit hint ABI. A widened intermediate can lose an
integer-only raw edge: classify the generated diffs and measure coverage.
`bc3f84e9f` combines all three corrections. Rebuild there before running
`test/suite-native-{entry-authority,dispatch,inferred-rounding}.ben`
individually, then the complete native/PGO, golden, verifier and cost gates.
Independent review confirmed the unhinted rounding fix but found two
remaining cases. A return-only `:double` hint still computes 1 instead
of 0. Both `(get a (+ i 1))` and `(a (+ i 1))` lost native hits because
the index is now inferred as `:double`. Require the guarded numeric path
and real native hits before crediting computed-index coverage.

**AI-authored corrections.** `b81466d39` fixes both cases. Restoring
index admission exposed an unchecked element type: put `"hello"` in
slot 1 after a numeric trial and call `(+ 1 (get a (+ i 1)))` at `i=0`.
Native returned the string where the VM raised. All six variants failed
before `50fd07599`, which reads the live boxed element once and checks
its tag before any conversion. The write-then-read fixture must leave
slot 0 at 12 after two trials, including the failure. The standalone
oracle then failed on its fractional-only grid. `4a9fc20e0` propagates
index positions through raw calls and compares actual deopt flags with
boxed nil/index errors. The original `cg-arrbad.ben` golden input still
contains a double index. Classify the newly emitted kernel separately.

The joint `-O0` check passed `suite-callgraph.ben` 265/265, standalone
19/19, authority 70/70, dispatch 63/63 and signed zero 34/34. Both
verifier arenas also passed standalone, rounding 29/29, array result
66/66, exact integer 43/43, arithmetic aliases 148/148 and Tier-A
rollback. `bc3f84e9f` reached the disabled control but timed out at 400 s
before reporting a sanitizer result. The AI-run matrix at `4a9fc20e0`
finished in 515.80 s after a 13.90 s build. Both budget modes, portable,
no-interrupt, census, disabled and sanitized (ASan/UBSan) passed, including
mixed frames. See `bender-compiler-executor-recheck/build/executor-4a9f/`.
This explains why 400 s was insufficient for a comparable run, without
qualifying the earlier or later compiler. Rerun the entire matrix on
the final candidate and retain the trace and per-mode logs:

```sh
make -j2 NATIVE_EXECUTORS=1 CFLAGS=-O0 </dev/null
root=$(mktemp -d "$PWD/build/executor.XXXXXXXX") || exit 1
mkdir "$root/cache"
NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools" BENDER_AOT_TEST_ROOT="$root" \
  TMPDIR="$root" XDG_CACHE_HOME="$root/cache" timeout 1800s \
  sh -x test/suite-native-executor.sh </dev/null >"$root/trace.log" 2>&1
```

**Index widths.** Independent review of `4a9fc20e0` found two wrong
results. The AI-run image reproduced `2` for an array or tuple tail
read of `2.75` with `:returns :long`. The key `1.00000001` passed as
`:float` rounded to 1 before validation, allowing a write of 42 instead
of raising. `5500969fb` shares the explicit return-family proof with
tail reads and declines a raw call tree crossing both an indexed access
and a float32 boundary. The double control still enters its wrapper three
times, including the boxed relay. Rounding passed 33/33 normally and
in both verifier arenas, alongside array, rollback, exact-integer,
arithmetic alias and ABI checks. Callgraph passed 265/265.

**Standalone oracle follow-up.** Do not infer guard success from the
final boxed result. A child `get` can return nil before the parent adds
10, and `put` at `(+ i 8)` can grow the VM fixture where raw code must
decline. Require actual successful samples: `(+ i 0.5)` needs a fractional
seed, and integer `(- i 1)` can also leave the grid. `9ce4be664` adds
fractional seeds and rejects unexpected VM errors and fixture growth.
Joint `ce6fc41b5` still accepted four guards failing on `(get a (- i 2))`
inside a conditional whose boxed result was always 200. `2f32c04a5`
requires an actual native numeric sample per guarded numeric kernel. It
prints all rows, diagnoses every uncovered kernel on stderr and exits 1.
Successful neighboring kernels cannot hide the failure.

**AI-authored joint correction `cc198631c`.** `87bb509c7` extends return
compatibility to tail core calls and shaped fields. With `:returns :long`,
`(math/sqrt 2)` truncated to 1 and a field containing 2.75 returned 2.
Both now agree with the VM; compatible controls still execute natively.
A boxed parent could reenter a `[:double] -> :f32` identity wrapper,
turning the invalid `1.00000001` into key 1. Decline mixed float32
wrappers in both directions. A wholly float32 signature still explicitly
requests binary32 arithmetic. The `-O0` joint run passed rounding 36/36
and standalone 38/38 normally and in both verifier arenas, plus callgraph
265/265, dispatch 63/63, authority 70/70, ABI 18/18, arithmetic aliases
148/148 and signed zero 34/34. Run each with
`NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools" timeout 210s ./build/bender --no-jit test/suite-native-inferred-rounding.ben </dev/null`
or substitute `test/suite-native-standalone-samples.ben`. The frozen
`ce6fc41b5` run predates both fixes. Require fresh independent review,
optimized native/PGO, full and golden gates, paired instructions and RSS.

Review then found an explicit `ret` still accepting a `:u64` as a number.
At `9b251ef33` the AI-run helper and its relay both returned `:number`
instead of `:core/u64`, and a predicate declared `:double` returned 1
instead of true. `7c0b5363c` disallows both conversions in the common
return proof. Explicit `int/to-number` remains native. All 36 focused
runs passed, including rounding 37/37 in all three configurations.
Use `7b8b65da9` for the [lexical registration correction](analysis.md#s1)
and the remaining standalone case. Independent Sol review cleared the
result-family guard but found a pre-existing operand error:

```clojure
(defn convert {:hint {:params [:double] :returns :double}} [x] (int/to-number x))
(print (try (convert 7) ([err] :caught)))
```

The VM prints `:caught`; emitted C accepts 7. The non-tail version
`(def y (int/to-number x)) (+ y 1)` also needs an operand proof. Keep
the native positive case for `int/to-number` applied to `int/u64`.

AI-authored `c52ce509a` checks operands before the call overwrites any
slot. It rejects ordinary numbers at `int/to-number` and abstract values
at libm calls. `int/u64` accepts an existing unsigned abstract or a
checked integral number in [0, 2^53]. The initial generated check used
`bender_checkuint64range`, absent in standalone scalar C. `9f38cc292`
tests the bounds before casting and builds the square-and-convert case
with just `cc -std=c99 -O2 native.c -lm`. It prints 9, 1, 0, 1, 9.
Inferred rounding 46/46, exact integer 43/43, FMA 35/35 and standalone
38/38 passed normally and in both verifier arenas before the joint
[lexical oracle checks](analysis.md#s1) at `feac61d35`.

That first guard still allowed `(libm-leaf (int/u64 x))` through a
direct call to a `:double` parameter. The VM caught the `math/sqrt`
type error; the native tail and non-tail cases returned 2 and 10.
AI-authored `c6901b44b` excludes `:u64` from generic numeric widening
at kernel and extern calls. The positive integer-to-double control still
emits a raw call. Sol review cleared this fix. Joint `ec5ed73ef` passed
47/47 rounding checks normally and with both verifier arenas.

**Only then** choose one fresh, nonescaping destination. Before an effect
either refuse or prove complete rollback, including nested aliased writes
in reverse order. After success, publish the first unexecuted original PC
and exact boxed frame, pending arguments, roots and poll state. Never
replay committed child work. Require a valid fallback on every raw edge.
Compare allocation timing, GC pressure and fresh identity across repeated
calls. Force misses before allocation, after each store, after callback or
redefinition, before return and at interrupt. Require the mutant matrix in
the exit audit, including forced deopt and refill on/off, before enabling.

## 10

**General bounds elimination** extends existing whole-nest proofs.
The [S4](analysis.md#s4) diagnostic at `fbedda1ce` proves the final unit
increment in one immutable tuple loop. Prove integrality, sign,
extent and stable backing on every path. Break the proof on alias writes,
resize, callback, overflow, yield or reentry. Keep source-PC bounds and
error behavior on the cold path. Test −1, zero, last, length, fractional,
nonfinite and empty receivers, including array growth versus failing reads.
Run `test-native-int-ranges`, `test-native-loop-nests` and
`test/suite-native-array-store.ben`. Inspect eliminated checks, then
measure QSort and Nsieve against unchanged controls.

## 11

**Local escape first.** The AI-authored [S5 report](analysis.md#s5) at
`05f6d9fc2` handles one fresh `mkarr` and tracks copies, pushed arguments
and length reads. `73548c726` counts original array sites and reports
the last modeled use within each completed frame. `6880c6919` adds
one fresh table with scalar entries and frame-local lookups. The
existing `compile/escape-report` remains an inventory. Next measure
eligible sites separately from syntactic counts in `tools/infer.ben`.
Reject returned, captured, stored, identity-observed, yielded or unknown
call arguments. Start by reporting eligible sites and counts. Only replace
fields with scalars where allocation observability, GC seams and every
deopt exit are accounted for. Pair a positive local-only fixture with
one escape per channel and forced misses. Check VM values, allocation
counts, roots and RSS via the array-result and Tier-A tests above. Pass
validated summaries to [S5](analysis.md#s5).

## 12

**Local dead-capture removal stopped.** At `668225ffc` every one of 151
descriptors in 22 sources was used; zero orphan bits. Debuggers can
observe captures. From `8fc2d4aed`, read `docs/internals/goose12-local-captures.md`
and run `make NATIVE_EXECUTORS=1 test-local-capture-audit </dev/null` plus
`BENDER_NO_PROFILE=1 ./build/bender test/suite-local-captures.ben </dev/null`.
The original checks passed 13/13 and 33/33. Reopen with [S6](analysis.md#s6)
only if representative closures show removable storage and debugger,
marshal, mutation and shared-cell behavior remain exact.
