# Fannkuch numeric arrays and loop residency: investigation

AI-authored under user direction. Inspected HEAD `f5c784c9f56397c1ec41d2daaaf2269b7dc99c9e`; tracked tree was clean at start. No production code was changed. The existing `build/bender` was used rather than rebuilding it, so its identity is recorded below, not asserted to have been built from this HEAD. Generated C was freshly emitted by that executable from the HEAD benchmark and current tools/runtime inputs. A concurrent untracked document appeared later and is unrelated.

## Decision

**Reject transparent packed `BenderArray` storage as a near-term optimization.** Public C ABI exposes `count`, `capacity`, and `Bender *data`; VM, collector, native executors and extensions directly depend on boxed elements. Changing this representation, or caching an unsynchronized shadow, would change FFI and alias semantics across the runtime, not just the hot loop. An internal representation experiment is not justified by the present data. Instead, investigate an opt-in **guarded resident region over the existing boxed arrays**, with no persistent raw pointers and no relaxed poll or error semantics. The experiment must prove a material end-to-end gain independently; the raw C comparison below is not such proof.

## Workload and object flow

`bench/benchmarksgame/fannkuch.ben`: main creates four independent ordinary `array/new-filled` arrays. For N=10, `perm1`, `count`, and `q` have count 10 and `out` count 1, all initially containing numeric zero; `n` is a scanned number. `fannkuch-core` receives all four; it initializes `perm1[i]=i`, fills/decrements `count`, rotates `perm1`, and finally writes `out[0]`. `count-flips` receives `q` and the same `perm1` object, copies the latter into the former each call, then swaps `q` in-place. Array reads use callable-container syntax, not an independently typed array opcode. Main reads `out[0]`. In the benchmark the four objects are distinct, fixed-size, and all stored values and indices are nonnegative small integers (count entries range through n; permutation values through n-1). Checksum/sign/flips are scalar numbers. These are workload facts, **not** function contracts: both functions can be called with aliased arrays, nonarrays, unusual lengths or values, and arbitrary runtime states; `:hint` is not proof of uniqueness or integer contents. Rebinding the captured `count-flips` binding or invoking through a different entry/resume path also matters. No user callback appears in the observed numerical path, but that must be guarded/proven rather than inferred from names.

Ordinary arrays have no prototype field. Tables/structs have prototype lookup semantics, and abstracts can implement effectful get/put; guards must reject these before treating a generic receiver as an array, rather than bypass their behavior. `bender_in` checks integral in-range indexes and panics otherwise; `bender_get` returns nil for invalid/out-of-range array keys; `bender_put` accepts an integral nonnegative index, grows with nil filling where needed, and barriers stored references. Buffer semantics differ (byte conversion/zero fill). These operations are not interchangeable. Check actual opcode/call behavior at each site and preserve evaluation order.

## Scratch experiment and scale

An AI-authored C translation of the source algorithm was compiled only under `/tmp/fannkuch-numeric-study` with Apple clang 21.0.0 `-O3` on arm64. It uses C `int` arrays and increments per-array read/write counters, with no Bender objects, dynamic dispatch, barriers, allocation/exception/GC semantics, or fiber polls. It is an **algorithmic ceiling and operation census**, not an instrumentation of runtime execution or a valid isolated numeric-array intervention. It assumes 1 <= N <= 20 and its C integer arithmetic is not a general Bender semantics implementation.

For N=10 it counted:

| Object | Reads | Writes | Source-level pattern |
|---|---:|---:|---|
| perm1 | 52,387,390 | 16,099,400 | initialize, copies, rotate |
| count | 12,470,600 | 8,841,801 | initialize/decrement |
| q | 141,791,160 | 152,280,926 | copies, flips, swaps |
| out | 0 | 1 | final write (main read excluded from translated core) |
| total | 206,649,150 | 177,222,128 | 383,871,278 accesses |

The translation counted 3,628,800 calls, 22,169,434 flips, 57,996,463 swap iterations and 9,864,090 rotation iterations. These are algorithm-level modeled counts, not retired VM/native instruction counts; validation of the output does not establish a runtime profile or exact internal call count.

Exact byte comparison (`cmp`) against the freshly generated image passed for N=7,8,9,10; N=10 also matched `build/bender bench/benchmarksgame/fannkuch.ben 10`. N=10 stdout, including newlines:

```text
73196
Pfannkuchen(10) = 38
```

SHA-256 `26f4debed9b9f8db7609e17f35756a3f72c1d85d40977a4377a1ef34ffc4d4c8`. N=7/8/9 respectively yielded `228 / 16`, `1616 / 22`, and `8629 / 30` (checksum / max flips). One unpaired, host-uncontrolled `/usr/bin/time -p` N=10 run reported raw instrumented C 0.62s wall, 0.17s user; interpreter invocation 3.67s wall, 3.52s user; native image 3.69s wall, 3.19s user. This crude range shows possible combined headroom, **not a measured 5.9x representation speedup or even a reliable performance ratio**. The wall/user discrepancy and concurrent load preclude attribution. No measurement isolates boxed versus raw array representation or poll cost.

Reproduction: `BENDER_NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 ./build/bender --aot bench/benchmarksgame/fannkuch.ben --native --no-auto-pgo -o /tmp/fannkuch-numeric-study/image`; run image with N and compare its stdout to the interpreter and the independent raw translation. Source SHA-256 `eb1ba508dec95f6fdba7f3db3d7460472f11a8bb22396fe5fa612189129c06ab`; generator binary SHA-256 `a0e5563dc00a80fef4cd935a2267cca2398b91c157756440472f129d9b62f899`; image SHA-256 `71d7457d0e25b5b73382460c6c1a39b18870219f2b36f8e28bc60f7c24a9e990`. Scratch translation and raw outputs remain in `/tmp/fannkuch-numeric-study` for this session, not as durable evidence. Repeat on freshly rebuilt clean HEAD before treating timings as current-HEAD measurements.

## Generated and VM work

Fresh image build reports `native-executor 1 count-flips` and `native-executor 2 fannkuch-core`; conventional native kernels for these loops were skipped because resumable VM quantum polls are required. Registration says two available, not that every dynamic instruction stayed native. Generated `image-native/native.c` has frame-slot loads/stores and numeric guards; callable reads dispatch through `bender_native_container_call_fast` with call-poll handling; guarded array writes use `bender_native_array_put_fast`, falling back at the original PC. Backedges poll, and generic calls/unsupported cases can exit to VM; `fannkuch-core` calls the separate `count-flips` function. `src/core/vm.c` executes generic PUT/IN/GET and fallback calls. Thus saving packed bytes alone would not eliminate call dispatch, boxing, guards, polls, frame traffic or transitions. This experiment did not measure their current dynamic distribution. Historical, different-build N=10 counters and pre-barrier-change A/B are in `bender-sbcl-dynamic-instruction-economics.md`; they must not be attributed to this image.

## Bounded experiment contract

A candidate resident region keeps *ordinary boxed arrays as the only authoritative storage*. Enter only after guards verify exact array types, valid counts and numeric bounds, and any required identity/alias conditions. Prove scalar ranges and actual callable target and stable captured environment; never assume benchmark name, hints, n=10, or that separately passed array arguments are distinct. Either support aliases faithfully in source order, or explicitly guard all required pairwise inequality and fall back before side effects. Preserve externally visible array identities. Do not hoist access through a call, yield, poll or other point where mutation/reallocation or replacement can occur without revalidation. Read current `data` and count after such a boundary; do not retain raw pointers across it.

For each access, either prove/check index validity and value representation before mutation or exit to the exact original instruction PC with all previous effects committed exactly once and the failing instruction unexecuted. Deopt must reconstruct all live boxed frame slots, temporaries, stack and callee state, including partially completed copies/swaps/rotations and arbitrary-PC resume. No restart from loop entry after a side effect. Invalid/nonintegral/negative/large indexes, growth and nil filling, nonnumeric values, overflow, and errors must follow the actual original operation and error PC. Direct numeric stores are immediate and cannot introduce a GC reference, but bypass a barrier only after an exact immediate-value proof; otherwise use the existing barrier and preserve old-to-young bookkeeping. Never substitute integer wrapping for general numeric semantics without range proofs.

Root live arrays and all boxed references in collector-visible frame slots at any allocation, poll, fallback, error or call; ensure local state can be reconstructed at a moving stack or fiber transition. The array owns its backing allocation according to existing GC/inline-array rules; the collector scans boxed `data` (`gc_mark.c`) and sweeps it under existing ownership (`gc_sweep.c`). Neither temporary unboxed copies nor C raw pointers are GC roots. Any hypothetical shadow must be synchronized before **every** alias/FFI/GC observation, including arbitrary C extensions, and handle mutation, realloc, root liveness, barriers and teardown: no complete invalidation protocol is presently established, which is why that approach is rejected. Preserve polling quantum, interrupt timing/progress, fiber suspension and resume behavior; a fast loop cannot simply remove polls. At an interrupt preserve the same PC/state obligations as the existing executor. No pointer survives a poll unless the runtime explicitly guarantees stability and visibility, which this proposal does not assume.

## Gates before implementation or promotion

1. Rebuild clean HEAD and separately instrument actual per-PC reads/writes, array types/identity, store values, native ticks/dispatches, VM exits, polls and calls, using scratch-only instrumentation; validate output bytes and quantify overhead. Confirm whether residency and callable reads dominate before designing representation changes.
2. Differential interpreter/native tests for all alias partitions, short/empty/growing arrays, zero/negative/fractional/NaN/infinite/huge indexes and values, nil/GC objects, invalid receivers, abstract methods, tables/prototypes, rebound callee, failures after partial mutation, arbitrary-PC resume and matching error PC/trace. Exercise all exits before and after stores.
3. Stress minor/full/incremental GC, old-to-young stores, weak arrays, inline storage and FFI access/mutation/reallocation; verify roots, barriers, ownership, no stale backing pointers or double frees. Sanitizers and GC verification required.
4. Force interrupts and fiber yield/resumption at each relevant poll and deopt boundary, stack growth and error path; compare observable mutation order and completion against interpreter. Ensure fairness and quantum are unchanged.
5. Exact benchmark outputs across sizes and independent randomized differential tests; compile portability and full runtime suites. Controlled paired blocked benchmarks on an otherwise quiet host, include unrelated workloads and code-size impacts; compare guarded boxed baseline against the candidate, record variance and fallback/activation rates. Do not infer representation-only payoff from raw C or historical studies. Obtain independent VM/GC/native review before any production landing.
