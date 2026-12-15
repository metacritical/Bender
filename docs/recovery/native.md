# Native code generator

AI-authored continuation of the [general tier design](../internals/native-general-tier-design.md).
Start from `baa58271b` or a reviewed successor. Use ordinary VM bytecode,
not a parallel IR. The [direct JIT](profiles.md#p3) is a separate backend;
success there does not qualify C AOT. Use the [common gates](README.md)
after each focused change. B3's shared deoptimization work is [P4](goose.md#9).

## B1

**Tagged calls for all functions.** Step 1 light frames and the GC gate
after tail construction landed at `f9388f4e0` and `d3878098a`. The earlier
−41.5% binarytrees result was a probe, not coverage of all functions.
Read `src/core/native_frame.c`, `src/include/bender-native-frame.h` and
`tools/native-gen-{select,frame,ops,exit}.ben`.

1. Balance `native_traced` on attach/detach, tracing changes, panic and
   teardown; test nested trace changes and parked VM state. Ensure
   dispatch refreshes the gate on every transition.
2. Verify `frame_contract` compatibility before entering generated code.
   Provide a deliberately incompatible descriptor and prove refusal
   without a partial frame. Check constant identity at attach and
   mutable or redefinable bindings at each call.
3. Bound `NF_DEPTH_MAX` against measured generated C frames on the
   smallest supported Windows worker/fiber stack. Exercise 100,000
   recursive calls under MSVC, including a non-tail path and depth-cap
   handoff. An ARM64 success cannot establish Windows headroom.
4. Extend generic tagged parameters/results one refusal class at a time.
   Keep values ordinary `:function` objects. Use inline index, tag,
   record and allocation checks only with live proofs; retain helpers
   for the rest. Reload moved stacks after every potential safepoint.

```sh
make NATIVE_EXECUTORS=1 test-native-general-step1 test-native-call-edges test-native-call-resume </dev/null
make NATIVE_EXECUTORS=1 test-native-captured-state test-native-record test-native-known-call </dev/null
BENDER_NO_PROFILE=1 ./build/bender test/suite-native-abi-types.ben </dev/null
```

Require identical error frames, trace callbacks, return tags, poll counts,
GC reachability and VM fallback under forced refusal. Report admitted sites
and actual entries, not just fewer diagnostic messages.

## B2

**Resumable main loops.** Begin with one refused loop from
`tools/native-main-select.ben`. Map header, taken backedge, pending argument
segment, live boxed slots and first unexecuted PC through
`tools/native-main-region.ben`, `tools/loop-executor.ben` and
`src/include/bender-native-poll.h`. The original branch owns its poll.
Publish before suspension, preserve earlier writes, reload after refill,
and forbid another charge for an already completed instruction.

Force expiry at the first, middle and last iterations with refill enabled
and disabled. Pair taken/untaken, zero-trip, nested call, aliasing write,
GC, debugger breakpoint and external interrupt controls. Compare quantum,
resume flags, PC, frame and full output. Run:

```sh
make NATIVE_EXECUTORS=1 test-forced-quantum test-native-poll-v2 test-native-poll-visible test-native-call-resume </dev/null
BENDER_QUANTUM_REFILL=0 ./build/bender test/suite-aot-quantum.ben </dev/null
./build/bender test/suite-quantum-refill.ben </dev/null
```

Require an actual native loop and a witnessed VM resume. C6 record strips
and P3's arithmetic-only blocks do not complete this ticket.

## B4

**Runtime inlining.** Measure `native_frame.c`, allocation and array/table
helpers in emitted hot bodies first. Attribute call/return and TLS cost
separately from hashing, barrier or GC work. Select one demonstrably hot
helper and compare a small inline header against the existing call and
an LTO control with identical runtime flags. Inspect assembly for eliminated
calls and accidental code duplication. Preserve the public ABI, barrier,
fallback, overflow and pressure checks. Exercise installed AOT, GCC,
amalgamation and modular builds. Run `test-native-inline-helpers`,
`test-run-vm-inline`, `test-install-aot` and `test-gc-alloc-fast-parity`.
Keep only net gains on matched LRU, trees and JSON; do not turn this into
a compiler-size project.

## B6

**Unboxed hot values.** Start with a SHA-256 u32/shift chain using
[S4](analysis.md#s4), then raw string byte reads, then record fields.
Inspect `tools/native-loop-strip-int.ben`, `tools/loop-executor-shift.ben`
and `tools/native-gen-record.ben`. Prove conversion, width and range at
entry; never rely on undefined signed overflow or an invalid C shift.
Keep bytes unsigned and distinguish nil-producing reads from bounds errors.
Guard record layout and invalidate cached fields at aliases, calls and GC.
Materialize exact boxed slots on every exit before resuming.

Run `test-native-int-ops`, `test-native-int-ranges`, `test-native-strict-fp`,
`test-native-record`, `test/suite-native-string.ben` and kernel-int-exact.
Include zero, maximum, oversized and negative shifts, embedded NUL, high
bytes, empty strings, stale record layouts and changed backing. Compare
SHA-256 digest, instruction counts and RSS without changing the algorithm.

## B7

**Copy, fill and reduction patterns.** Already landed: vectorizable float
kernels, guarded RNG/buffer calls, affine updates on arm64 macOS AOT and
original-PC print fusion. The print probe went 11.331→5.294 ms with
1,177,795 exact bytes and zero live JIT entries. Keep
`BENDER_NATIVE_ARRAY_SCAN_C_BATCH=1` opt-in after the QSort regression.

Start with `tools/native-loop-strip-plan.ben`, `native-loop-strip-vector.ben`
and `native-array-affine.ben`. Match a counted copy with proven extent and
nonoverlap before using `memcpy`. Overlapping or strided loops must preserve
the source traversal semantics. For fill, prove the byte pattern and GC
barriers; for reduction, preserve FP order, status and signed zero. Split
work at required polls. Test alias directions, empty tails, vector
remainders, mutation, NaN, early break and mid-copy interrupt. Run
`test-native-loop-nests`, `test-native-array-scan-words`, `test-native-nan-order`
and `test/suite-native-loop-strip.ben`. Check generated code and [D2](followups.md#d2)
including QSort, matrix and print controls.

## B8

**Remaining type refusals.** Record actual PCs and dynamic values for
“branch condition is number not bool” and “slot mixes nil/long/array”
in `tools/native-gen-select.ben` and the relevant callgraph reports.
Handle truthiness with the VM predicate, including zero, nil and false.
Distinguish register reuse from a real join using [S2](analysis.md#s2).
Split local live ranges when proven; keep a tagged join or guarded fallback
otherwise. Never reinterpret a union as its most frequently observed tag.
Exercise both incoming paths in one warm process, with nil and arrays
alternating across calls. Compare `test/suite-native-dispatch.ben`,
`test/suite-native-abi-types.ben`, `test-native-diff` and full goldens.
Measure newly executed native work and deopt frequency; reject apparent
coverage that only moves refusal into a more expensive guard.
