# Bytecode increment 3: control-context conditions and kill-aware dead stores

**AI-authored.** An agent implemented this increment and wrote this note.
The project owner set the scope: the remaining half of rank 2 ("copy
coalescing") from the earlier agent-generated audit
(`tmp/bytecode-quality-audit.md`). The owner also set the requirements:
re-measure the opportunity first, then do the profitable items, add a new
codegen generation with a kill switch that is byte-for-byte generation 2,
keep PGO per-PC staleness working, and keep results, errors, sourcemaps,
debugger locals and quantum poll points unchanged.

## Re-measured opportunity

The audit's estimate for rank 2 (9.9 M dispatches, 11.8%) was taken before
increments 1 and 2. It was re-measured on master b596e6da with
`-DBENDER_OPCODE_HISTOGRAM -DBENDER_TTFX_SITE_PROFILE` builds. Each
dispatch was attributed to its source form through the sourcemap, and
liveness was solved per function (ttfx from source, 5 effects, 400
frames, 59,346,758 dispatches in total). Every `movn` left was only
2.87 M (4.8%).

| Item | Remaining (estimate) | Measured after the change |
|---|---:|---:|
| (b) `and`/`or` in an `if`/`while`/`when` condition: join `movn`+`jmp`, the re-test, gensym copies | 2.52 M `movn`+`jmp` (4.25%) plus re-tests | **3.75 M (6.32%)** |
| (c) kill-aware dead-store removal | 0.75 M (1.26%) | **0.71 M (1.19%)** |
| (a) other binding target hints (value-context `or` joins, `var`/`set`/`each` copies, ...) | at most ~0.5 M (0.9%), spread over many small shapes | not done |

(b) and (c) were implemented, one commit each. (a) was left out. Its
largest single site is the value-context `(or (get color-strings fg) ...)`
join in `ctx-frame-string`, about 0.22 M. Removing it needs the gensym's
slot to double as the `if` target, which a later write to the same named
slot could corrupt. No other shape is worth more than about 0.1 M.

## (b) Conditions in control context (`specials_ctlcond.c`, `specials_ctlflow.c`)

Generation 3 compiles an `if` or `while` condition into jumps. It does not
compile the condition as a value and then test that value. A form compiled
with `want` falls through when its truthiness equals `want`. Its "away"
list collects the jumps taken otherwise, and its "thru" list collects the
jumps to its own fall-through point.

- `(not x)`, `(nil? x)`, `(= nil x)` and `(not= nil x)` use the
  increment 1 classifier.
- After macro expansion, the `if` and `do` specials are compiled
  structurally: `and` and `or` are nested `if`s.
- Everything else is a leaf. It is compiled by `benderc_value` exactly as
  before and tested with one conditional jump.
- Inside an `if`, a branch that is the very symbol its condition tested has
  a known truthiness on that path, and so does a literal constant branch.
  This covers the `and` expansion `(if (def s v) rest s)` and the `or`
  expansion `(if s s rest)`. Such a branch emits no code.
- A gensym binding whose only use is that branch is not bound at all, so
  its value is tested directly: `(do (def _g v) (if _g _g rest))` and
  `(if (def _s v) rest _s)`. Only the exact `_XXXXXX` format of
  `bender_symbol_gen` qualifies, and the symbol must not occur in `rest`.
  A gensym is unique when it is created, so a form can only refer to it
  if it was handed the symbol, and `rest` would then contain it. A
  user-chosen `_x`, which a macro inside `rest` could emit, keeps its
  binding.

`(when (and (>= r bot) (<= r top) (>= c vleft) (<= c right)) ...)` was
`gte; movn; jmpno` ×3 + `lte; movn; jmp; movn; jmp; movn; jmp; jmpno` (17
dispatches). It is now `gte; jmpno` ×4 (8 dispatches). `(or (= nil prev) ...)`
starts with a single `jmpni`.

Exactness rules:

- **Leaves** are compiled with default options, in the order and under the
  sourcemap mapping that the value path used. A nested `(= nil x)` that is
  lowered still lends `x` its tuple's mapping and frame. Their instructions, faulting
  sourcemap entries, macro expansions (each macro still runs once), lints
  and errors are therefore identical.
- **Jumps** carry the mapping of the enclosing form, as the jumps that
  `if`/`while` emitted did. A condition that is a single leaf emits exactly
  the generation-2 instructions.
- **Quantum poll points are unchanged.** The control code is only forward
  jumps. A nested `(nil? x)` or `(not x)` operand stays a call, as it was
  in value context: only the `ldn; eq` of a nested `(= nil x)` /
  `(not= nil x)` is lowered, and those never poll. The lowering of
  `nil?`/`not` calls stays where increment 1 put it, in the condition
  itself.
- **Constants** are known only where the value path saw a constant slot: a
  constant leaf, possibly under `not` or `nil?` or as the last form of a
  `do`. An `if` form is never a constant condition for its consumer, so
  the consumer still compiles both of its own bodies. Nested constant
  `if`s keep their swap-and-throw-away (and its "dead code" lint).
- **Errors.** After a compile error the code behaves like the value path,
  which yields constant nil, so error results and lints are unchanged. A
  dropped `def`/`if` frame still counts towards the compiler recursion
  limit. A skipped symbol is still resolved: captures, deprecation lints
  and use marks happen as before.

## (c) Kill-aware dead stores (`bytecode_liveness.c`)

The dead-store pass (`movopt_full`) propagated each block's upward-exposed
uses into every predecessor without subtracting the block's own writes.
When some later block read a slot before writing it, which is common after
register reuse, the slot counted as live everywhere, and its dead writes
survived. The typical case is the for-loop binding copy `movn c i` that
value numbering made dead. For definitions stamped generation 3 or later,
the pass now solves live-in = use ∪ (live-out − def) and starts each
block's removal scan from that block's live-out set. Captured slots,
pinned (side-effecting) instructions and the per-instruction rules are
unchanged.

The kill-aware deadness only removes instructions that can neither fault
nor dispatch a method: moves, loads (`ldn`/`ldt`/`ldf`/`ldi`/`ldc`/`ldu`/
`lds`) and `clo`. The pass also removes other instructions whose output
is dead: arithmetic, compares, `get`/`in`/`length` and their immediate
forms. Those can raise on bad operands or call `:+`, `compare` or similar
methods on tables and abstract types. They keep exactly the generation-2
deadness, which is computed alongside, so the kill-aware analysis never
drops an error or a method call that generation 2 kept. (Generation 2
already drops such an instruction when its result is dead under its own
analysis, for example `(+ x 1)` in statement position. That upstream
behaviour is unchanged.) An agent review found the widening, which the
first version of this increment had: a dead `(+ c "a")` in a loop raised
under generation 2 and ran silently under generation 3. The suite now
covers it with logging `:+`/`:-`/`compare` methods, an abstract operand
and faulting operands.

Generation-2 and hand-assembled (generation 0) code keep the old pass.
The symbol-map maintenance scans the jumps once per redirected or
resumed binding, which is quadratic in the worst case on huge functions.
Functions here have at most a few hundred instructions.

**Debug locals.** A removed store to a named slot would leave the binding
showing a stale value. The symbol-map entry is fixed instead:

- A removed copy `movn d s` that starts a binding redirects the binding to
  `s`, for as long as both provably hold the copied value. The redirected
  range ends before the next write to `s` or `d`, and before the first pc
  that control can reach other than forward from inside the range. A
  captured `s` is never used.
- Any other removed store that starts a binding hides the binding until the
  next store to its slot, from which control only flows on.
- A removed store in the middle of a binding's range ends the range there.
- While a redirected entry exists, an earlier store to its slot is kept.

`debug/stack` therefore never shows a binding before it is assigned or
with a value it no longer has. In generation 2 the for-loop binding `c`
disappeared from the symbol map entirely once its slot was compacted away.
In generation 3 it is visible, with the right value.

## Native executors: push room at fused call sites (`tools/loop-executor-call.ben`)

The frozen timing gate on the first images found the fannkuch native image
1.79x slower than master, with branch / kill switch = 0.553. Executor
counts were unchanged, so the cause was only visible at run time.
`--work-profile -` showed `count-flips` entered and left 15 M times instead
of 0.49 M. Instrumenting every executor exit, through a `CC` wrapper over
the generated `native.c`, located the exits at each of the function's
container reads, `(q i)`, `(perm i)` and `(q 0)`. None of them was
refused by the read itself: a fused (`call1`/`calli`/`callk`) site exited
whenever the fiber stack had no room for one push, `stacktop + 1 >
capacity`.

Only the FFI-alias and continuation paths of such a site push. The
container and core-predicate reads do not, and the VM's own superop fast
path checks only `maxstack`. So nothing ever grew the stack, and a frame
that ends exactly at the stack's capacity runs every container read
through the VM. Generation 3 shrank `fannkuch-core`'s frame by one slot,
which put `count-flips`' frame (top = start = capacity = 64) right on
that boundary. `count-flips`' own bytecode is identical in both
generations.

The fix applies to generation-3 definitions: the capacity check moves to
the two pushing paths. It sits before the alias path's poll, so the VM's
re-execution polls exactly once, and before the continuation's push.
Earlier generations emit exactly the old C, so the kill-switch golden
stays byte-identical. `test/suite-native-executor.sh` (`make
test-executors`) pins the fannkuch case at size 7: before the fix it had
99,504 VM exits for 5,040 calls. The cliff itself predates this increment
and is still present for generation-2 code; any generation-2 frame that
lands on the boundary hits it.

## Generation 3 and the kill switch

- Default: generation **3** (FuncDef flag bits 29-30 = 3).
- `BENDER_CODEGEN_COALESCE=0`, or a truthy `:no-coalesce-codegen` in the
  compile environment: generation 2, byte for byte.
- `BENDER_CODEGEN_SUPEROPS=0`: generation 1. `BENDER_CODEGEN_LEGACY=1`:
  generation 0. Both are unchanged.

Generation 3 is the last value of the two-bit field (bits 29-30). A
generation 4 must first widen it or move it out of the flags. That means
teaching vm.c's profile rows, `tools/profile-merge.ben`'s 0..3 range check
and `tools/native-pure-leaf.ben`'s mask (`bender.h` records this). The
unused `benderc_superop_generation` was removed;
`benderc_codegen_generation` (`specials_ctlcond.c`) stamps every
generation.

PGO uses the existing mechanism. Profile rows carry `:codegen 3`.
`profile-merge` never accumulates across generations, and
`callgraph-profile` tags rows whose generation differs from the analysis
compiler's as `:stale-codegen`, so every per-PC fold skips them.
`test/suite-codegen-pgo-stale.ben` checks both directions between
generations 2 and 3.

Byte-for-byte proof: the 12,251-function canonical corpus dump covers the
ttfx modules, the boot image, and fly-compiled `tools/`, test suites and
examples. It has the same SHA in all three pairings:

- master 023b50d7 against the branch runtime built and run with
  `BENDER_CODEGEN_COALESCE=0`;
- with `BENDER_CODEGEN_SUPEROPS=0` added to both;
- with `BENDER_CODEGEN_LEGACY=1` added to both.

The dump's stderr (all compile lints and errors) is identical as well.
Under the default codegen, 505 functions change words, and static words
drop from 218,703 to 214,154 (−2.1%; `movn` 6,135 → 3,182). Lints and
compile errors over the whole corpus are identical between generation 3
and generation 2.

## Observable differences (inherent)

- PCs are renumbered. `debug/fbreak` at an explicit PC and
  single-instruction stepping see fewer PCs.
- The gensyms of `and`/`or` that are tested directly are not bound, so a
  debugger does not list them.
- Fewer stores means a stale (dead) value may now stay in a slot that no
  binding shows.

## Tests

`test/suite-codegen-inc3.ben` (in `make test`) compiles every case three
ways: generation 3, the kill switch and the legacy codegen. It covers:

- shapes and stamps;
- about 2,700 condition × input cases: values, error values, frames
  (name/line/column/tail/faulting op) and side-effect order;
- closures over condition bindings, the while-iife path, `break` and
  `yield` in conditions, `try` and `label` early exits;
- compile errors and lints, including in bodies behind constant-folding
  conditions;
- the recursion limit;
- debug locals at a breakpoint on every instruction;
- quantum interrupt traces;
- marshal and verifier round trips;
- the profile generation tag.

The interrupt-trace check fails if nested `nil?` operands are lowered.
`suite-codegen-superops.ben` pins generation 2 (`:no-coalesce-codegen`).

## Measured (no wall-clock timing)

All numbers are from master 023b50d7 and the final branch. "Kill switch"
is the branch runtime built and run with `BENDER_CODEGEN_COALESCE=0`.

Interpreted dispatches (`-DBENDER_OPCODE_HISTOGRAM` builds, ttfx from
source, `--seed 42 --max-frames 400`, every run byte-identical to the Rust
dumps). The kill switch reproduces master exactly, effect by effect.

| Effect | master | branch | change |
|---|---:|---:|---:|
| wipe | 7,361,309 | 6,783,564 | -7.85% |
| highlight | 7,728,425 | 6,990,350 | -9.55% |
| expand | 13,523,394 | 12,687,147 | -6.18% |
| randomsequence | 12,380,174 | 11,307,788 | -8.66% |
| scattered | 18,353,456 | 17,119,744 | -6.72% |
| sum | 59,346,758 | 54,888,593 | **-7.51%** |

Of the −4.46 M, (b) is 3.75 M and (c) is 0.71 M; the split was measured
with a private build that disables (c). Restricting (c) to non-faulting
instructions (the review fix) changed no ttfx dispatch count.

Instructions retired (`/usr/bin/time -l`), ttfx five-effect sum (median of
3):

| | branch / master | kill switch / master |
|---|---:|---:|
| plain `--aot` image | 0.984 | 1.000 |
| native AB image (five-workload `--pgo`) | 0.978 | 1.000 |
| from source (includes compiling the program) | 1.007 | 1.001 |

From source, compilation costs more. Generation 3 compiles the conditions
in control context, and it solves liveness twice: kill-aware, plus the
generation-2 sets for instructions that may fault.

Benchmarks Game, instructions retired per image cell (one run each, at
the frozen gate's sizes: nbody 5,000,000, spectralnorm 2000, fannkuch 10,
fasta 700000, binary-trees 16, mandelbrot 1600, the three stdin readers on
a 400000-line FASTA input). Branch / master:

| Program | plain image | native AB image |
|---|---:|---:|
| nbody | 1.0000 | 0.9865 |
| spectralnorm | 0.9999 | 0.9957 |
| fannkuch | 0.9959 | 0.9851 |
| fasta | 0.9792 | 0.9872 |
| binary-trees | 0.9999 | 1.0005 |
| mandelbrot | 0.9999 | 1.0001 |
| revcomp | 0.9999 | 0.9930 |
| k-nucleotide | 0.9922 | 0.9850 |
| regex-redux | 0.9996 | 0.9999 |

No cell is worse than +0.05%. On every cell the kill switch is within
±0.05% of master, and every cell's output equals master's. Before the
push-room fix, the fannkuch native image was 1.79x slower (frozen gate).
Now its interpreted dispatches and VM exits equal master's (1,386,788 and
1,349,291 at size 9), with 1.8% fewer native ops. spectralnorm's native
counters equal master's.

Native coverage is unchanged:

- ttfx AB image, master and branch: 109 executors, 84 S3-lite field-read
  sites, 5 S1-a inline sites, 9 Tier-A kernels and 1,601
  superinstruction sites, with identical per-function counts;
- all nine Benchmarks Game native images have the same executor and
  Tier-A counts;
- the kill switch's `native.c` is byte-identical to master's for ttfx and
  for all nine programs.

All 54 Benchmarks Game image runs (9 programs × plain and native × three
builds) match the expected outputs.

`test-callgraph-golden` runs one binary against the tools at two
revisions. Here it was run once with each binary against 023b50d7:

- **Head tools vs base tools.** With master's binary and with the kill
  switch, all 492 cases are byte-identical. The changed emitter is
  gensym-neutral and leaves earlier generations untouched. With the
  branch binary, 38 cases differ, all in `native.c` and only in the
  intended lines: 134 fused call sites move their capacity check to the
  pushing path, and 8 continuation sites gain one.
- **Outputs compared across binaries.** Master and the kill switch: all
  3,512 output files are identical. Master and the default branch: 78
  files in 69 cases differ, every difference following from the new
  bytecode:
  - 53 `native.c` files have the same executor, field-site, S1-a and
    kernel counts, but their code follows the new bytecode;
  - 25 stdout files differ in instruction counts and in the
    gensym-numbered extern names the emitter assigns while walking that
    bytecode;
  - one fixture profile has 136 rows instead of 137. The VM's profile
    table is keyed by FuncDef address, and a dead definition's entry is
    replaced when its address is reused, so the different allocation
    pattern drops a run-once top-level thunk row.

The corpus dump now has 12,251 functions; master 023b50d7 has more test
files than before. The proof of the kill switch is unchanged: master and
the kill switch have the same SHA (486e2543), including stderr. With
`BENDER_CODEGEN_SUPEROPS=0` added to both the SHAs also match (f63c443b),
and with `BENDER_CODEGEN_LEGACY=1` added to both (f02263a9). Lints and
compile errors are identical between generation 3 and generation 2.

## Finding during this increment

Repeated compiles near the compiler recursion limit in one process
crashed the collector (bus error, or `gc.c:1136: non-string block on
string heap`). That bug predated this increment and is fixed on master by
ba7c80fe (mark-depth deferrals drained before scoped sweeps). The suite
still runs its depth probe in one child process per mode.
