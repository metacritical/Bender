# S4: whole-function specialized executors (and S4b direct C calls)

*AI-authored (S4 agent). The user set the direction (the S0 design,
`tmp/native-specialization-design.md` §2.4: guarded unboxed native versions
of the hot loop-free leaves, exact deopt, exact polls, kill switches, an
instructions-retired pre-filter before any timing). The agent implemented and
measured everything below. Base: master 5815b147. Every number is an untimed
counter (instructions retired from `/usr/bin/time -l`, work-profile
counters); no wall-clock timing was run.*

## What it is

**S4** (`tools/native-spec.ben`, runtime `src/core/native_spec.c`). A
PGO-hot (≥ 1000 profiled calls, `BENDER_NATIVE_S4_MIN_CALLS`), loop-free
definition that is not already an executor, an S1 shape, a Tier-A kernel or
an FFI-alias wrapper gets one executor descriptor whose body is a direct C
translation of its bytecode:

- It runs on the live VM frame `s` from an entry PC to its first exit. Every
  slot write is stored through to `s`, so the frame holds exactly the VM's
  state at every instruction boundary.
- **Exit ("deopt") at PC k** = charge the polls made so far
  (`bender_native_poll_consume`), `*pc = k`, return to the VM, which executes
  k once. No op writes anything before all of its guards passed, so no
  partial effect of k is ever visible. `ret`/`retn` exit the same way and the
  trampoline's `bender_native_ret_pop` pops the frame natively.
- **Unboxed values.** A number produced or checked once lives in a C double
  (`nxd<slot>_`); later uses skip the tag check and the unbox. A comparison
  result feeding a branch stays a C int. Facts (number, tag, boolean,
  loaded constant) die when the slot is written and at merges where a
  predecessor lacks them; one C variable per slot makes merges free.
  Branches on proven facts are decided statically.
- **One entry guard** per entry PC (`bender_native_s4_enter_ok` plus the PGO
  `:params` tags of the parameters the body reads, at PC 0): run-time bit 1,
  no recording profiler, no breakpoint, no pending native-stack overflow, no
  pending arguments, and room for every poll on the longest path from that
  entry (`bender_native_poll_room`). A failed guard returns to the VM at the
  entry PC: the function runs interpreted, as on master.
- **Polls.** Each call-family op (call, callk, calli, call1) is one VM poll;
  a core predicate is its body's count (`bender_native_core_predicate_n`).
  They are counted in a local and charged at every exit and before every op
  that can raise (the put barrier), so an interrupt can never fall inside a
  body and the quantum count is the VM's at every exit.
- **Ops in place:** loads, moves, `+ - * /` (and immediates), comparisons,
  `=`/`not=` (bender_equals without hooks; same-type tuples, structs and
  abstracts exit), forward branches, `len`, `get`, `geti`, `in`, `ldu`;
  container reads through call syntax (S3-lite keyword hint path, a table
  receiver required where the PGO receiver profile saw only tables;
  array/tuple index; `bender_native_container_call_fast` otherwise); pushes;
  `put`/`puti` (in-range array, existing table key -- a hinted bucket store
  with both barriers -- and pure-key nil removal, `bender_native_table_remove_fast`);
  core predicates; link-installed Tier-A kernels (`bender_native_linked_shim_ok`,
  one poll); pure C functions (S4b's test). Nothing allocates, so every GC
  point stays the VM's.
- **Calls of Bender functions** exit at their PC with the pushes done; with
  run-time bit 2 the body first tries `bender_native_call_enter` (all or
  nothing) to enter the callee's executor directly. The PC after such a call
  (or after any other non-terminal op the body hands to the VM) is a
  **resume entry** of the descriptor; a resume entry that is a `ret` just
  hands back so `ret_pop` chains up natively.
- **Continuations into S4 bodies** from ordinary executors (ttfx's
  `ctx-update` → `ctx-motion-move`, `ctx-step-animation`) are added as `:s4`
  continuation sites, gated by run-time bit 2 (`tools/loop-executor-call.ben`).

**S4b** (`tools/native-spec-cfun.ben`, `tools/loop-executor-call.ben`,
`tools/loop-executor.ben`). Ordinary executors used to exit at every C
function call and every division. The call ladder now asks
`nx_s4_pure_cfun(cf, argc, argv)` -- emitted after the wrappers it names --
whether the callee (a cfunction, or the wrapper behind an FFI-alias shim) is
a core math function at its arity or the wrapper of a clean numeric Tier-A
kernel (all parameters and the return doubles; no extern, abort, panic,
exit or print path, transitively), with all arguments numbers. Then it makes
the call's one poll, calls it in place and continues. Only the C frame
(visible only to an error or a traceback, impossible here) and the
post-call GC check (timing only) are skipped -- the S1-a precedent. The test
is emitted only where the callee can be such a function (a cfunction
constant must be a core math function). `div`/`divim` on two numbers run
natively.

## Switches

| Switch | Effect |
|---|---|
| `BENDER_NATIVE_S4=0` at emit time | nothing of S4/S4b is loaded or emitted: `native.c` byte-identical to master (checked: ttfx and the bench images, `test-callgraph-golden` against 5815b147) |
| `BENDER_NATIVE_S4_CFUN=0` at emit time | S4 without S4b |
| `BENDER_NATIVE_S4=<mask>` at run time (default 7) | bit 1 S4 bodies, bit 2 continuations into/out of them, bit 4 S4b direct C calls and division |
| `BENDER_NATIVE_FORCE_DEOPT=1` | every S4 entry declines (and every S1 inline guard fails) |
| `BENDER_NATIVE_FORCE_DEOPT=2` (test) | every S4 entry deopts at a rotating op (1..13) inside the body |

## Evidence

**Tests.** `test/native-spec.c` with `test/fixtures/native-spec{,-lib}.ben`
in the native-diff matrix (budgets 1, 2, portable, no-interrupt, default,
default-off, ASan+UBSan), each case also at run-time budgets 11 and 37 and
eleven odd budgets: result, error text and interrupt PC trace equal to the
VM oracle for the linked kernel before/after installation, prototype records,
a struct record, a fractional id, an operand that makes the VM raise, large
tables with displaced keys, a callee that removes, re-inserts and rehashes
the record between body segments, FORCE_DEOPT 1 and 2, run-time masks 0, 1,
3, 5, a traced callee and forced collections. ttfx: all five effects
byte-identical to the Rust dumps with the normal image and with
`BENDER_NATIVE_FORCE_DEOPT=1`, `=2` and `BENDER_NATIVE_S4=0`, `1`, `3`, `5`.
An independent AI review signed off the exactness argument; its findings
(bit-4 gating of in-body C calls, a float-to-int cast, predicate trace and
headroom, resume entries after predicate and kernel sites) are fixed.
Known inherited debts: the Tier-B ladder's direct paths (container,
predicate, push-string, S4b) do not repeat JOP_CALL's `stacktop >
maxstack` check, and resume entries at a `ret` ignore run-time bit 1
(exact either way).

**Instructions retired** (median of 3; five-workload `--pgo` native AB
images; M = master 5815b147, S4off = this branch emitted with
`BENDER_NATIVE_S4=0` (its `native.c` is byte-identical to M's), S4 = this
branch at 76a1ee40):

| ttfx effect | M | S4off | S4 | S4 vs M |
|---|---:|---:|---:|---:|
| wipe | 572.26M | 572.42M | 542.90M | −5.1% |
| highlight | 575.41M | 575.14M | 551.80M | −4.1% |
| expand | 1005.36M | 1006.36M | 954.31M | −5.1% |
| randomsequence | 773.87M | 774.55M | 727.59M | −6.0% |
| scattered | 1093.18M | 1093.78M | 1045.57M | −4.4% |

Interpreted dispatches fall 39-61% (wipe 1.61M → 0.94M, scattered 3.29M →
1.39M); S4off's work counters are identical to M's.

| Benchmarks Game (AB, one training workload) | M | S4off | S4 | S4 vs M |
|---|---:|---:|---:|---:|
| nbody 500000 | 25.918G | 25.935G | 24.100G | −7.0% |
| spectralnorm 800 | 18.579G | 18.568G | 12.079G | −35.0% |
| fannkuch 9 | 5.903G | 5.903G | 5.900G | −0.1% |
| fasta 250000 | 10.072G | 10.042G | 10.023G | −0.5% |
| binary-trees 14 | 8.473G | 8.449G | 8.447G | −0.3% |
| mandelbrot 800 | 4.846G | 4.840G | 4.838G | −0.2% |
| revcomp | 1.790G | 1.790G | 1.787G | −0.2% |
| k-nucleotide | 10.523G | 10.502G | 10.508G | −0.1% |
| regex-redux | 4.726G | 4.729G | 4.724G | −0.0% |

All outputs identical to the master interpreter's.

## What S4 does not reach (next steps)

- The Benchmarks Game hot code is loops (nbody's `advance`, mandelbrot's
  `mandel-iter`, fannkuch's `count-flips`) or Tier-A kernels (spectralnorm's
  `A`); no program has a hot loop-free leaf, so S4 selects none there. The
  loops are boxed loop executors: nbody's `advance` runs ~60 instructions per
  boxed op and its AB image still executes 33% more instructions than the
  plain native image, which interprets it. That is S5 (unboxed locals through
  loops), not S4.
- `ctx-frame-string` (ttfx) is likewise S5.
- The PGO `:keysets` are not used beyond the dynamic S3-lite hints: a
  capacity guard with precomputed bucket indices is possible but the home
  bucket check already reads the keyword's stored hash.
