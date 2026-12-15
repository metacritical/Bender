# Goose representations, allocation and exits

AI-authored recovery notes. See [GC prerequisites](gc.md) and [common
qualification](README.md). Numbered headings correspond to Goose tickets.

## 2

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

Focused strip and native-record checks passed. The comparison script
discards stdout; verify output separately against the extended oracles
before trusting its counters. Repeat bench three times and log both
variants in native and VM modes. Require **≤33G native nbody-records**,
proof the strips executed, no changed numerical answers and an explanation
for any >3% instruction or RSS increase. Repeat with binarytrees,
merkletrees and LRU. C6 does not depend on B2.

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

**Resume from `b3b05cfc6`.** In `tools/infer.ben` and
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
make NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_BASE=fd87bf2c5 </dev/null
```

Agent-reported focused results at `b3b05cfc6`: 48 shape, 30 struct, 64
array, 148 alias checks and 18,573 superops. Independently verify pending
arguments across arithmetic, `pwrite`, branch joins, arity and zero-arg
stack emptiness. Inspect emitted C for the two reproducers, then full tests,
goldens, matched instructions/RSS and independent review.

**Only then** choose one fresh, nonescaping destination. Before an effect
either refuse or prove complete rollback, including nested aliased writes
in reverse order. After success, publish the first unexecuted original PC
and exact boxed frame, pending arguments, roots and poll state. Never
replay committed child work. Check the return of raw target installation.
Compare allocation timing, GC pressure and fresh identity across repeated
calls. Force misses before allocation, after each store, after callback or
redefinition, before return and at interrupt. Require the mutant matrix in
the exit audit, including forced deopt and refill on/off, before enabling.

## 10

**General bounds elimination** extends existing whole-nest proofs. Start
with [S4](analysis.md#s4) on one indexed loop. Prove integrality, sign,
extent and stable backing on every path. Break the proof on alias writes,
resize, callback, overflow, yield or reentry. Keep source-PC bounds and
error behavior on the cold path. Test −1, zero, last, length, fractional,
nonfinite and empty receivers, including array growth versus failing reads.
Run `test-native-int-ranges`, `test-native-loop-nests` and
`test/suite-native-array-store.ben`. Inspect eliminated checks, then
measure QSort and Nsieve against unchanged controls.

## 11

**Local escape first.** Inventory a single fresh `mkarr` or table in
`tools/infer.ben`; track aliases, reads and final use within one function.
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
observe captures. On `5df8c4353`, read `docs/internals/goose12-local-captures.md`
and run `make NATIVE_EXECUTORS=1 test-local-capture-audit </dev/null` plus
`BENDER_NO_PROFILE=1 ./build/bender test/suite-local-captures.ben </dev/null`.
The original checks passed 13/13 and 33/33. Reopen with [S6](analysis.md#s6)
only if representative closures show removable storage and debugger,
marshal, mutation and shared-cell behavior remain exact.
