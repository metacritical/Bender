# Phase 8: specialization of a guarded numeric tuple fold

AI-authored, user-directed. Based on `683005b8`. This is a narrow data-access and residency improvement, not a numeric-array representation, allocation, or SBCL claim. `BENDER_NATIVE_TUPLE_READ=1` enables generation, with `-DBENDER_NATIVE_TUPLE_READ=0` retaining the exact original compiled path. Default remains off.

## Proof and implementation

The checked nine original words are exactly those of `residency-tuple-fold`: initialize index and accumulator, compare/branch, GET, ADD, increment, poll/backedge, RETURN. Require canonical disassembly, exact flags and arity/slot/layout with no constants/environments/nested definitions. The ordinary descriptor still validates against live words before execution. No new instructions or representation. A rooted boxed receiver must be an actual tuple (scratch objects and mutable arrays are rejected), with an integer bound and current index inside the length. After that guard, the original index progression proves every read below length; retain the original boxed element, type-check it before unboxing, keep the sum scalar. The nonallocating poll is still at every original taken latch. No callback or GC can run before state is boxed and handed back. Merely labelling any data structure immutable is not a license to cache across a GC/exit/reentry.

- Nonnumeric element: commit original GET and leave at the original unexecuted ADD with exact boxed operands. No hidden overloaded arithmetic.
- Nonfinite numeric sum: compute once, commit the same boxed result as generic ADD, leave at the original unexecuted increment, no replay.
- Interrupt: flush all actual writes and park at the unexecuted original latch. Completion flushes and leaves normal RETURN unexecuted. Zero-trip preserves untouched slots. Read-only region: no write barrier or allocator operation has been optimized away.

## Verification and retained limits

25 selector tests include changed words, changed decoded operands, changed-but-formerly-mask-allowed flags and other shape/metadata refusals. Seven exact-source C configurations passed: quantum budget 1/2, portable dispatch, non-NaN-boxed, no-interrupt, C kill, ASan/UBSan with the existing qualified custom-stack warning. Tests verify direct untouched refusal versus old executor, overflow commit at increment, bad element commit at ADD, finite/signed-zero/nonfinite results, exact interrupted PC/frame/slots, GC while parked, native source activation and boundary cases for short tuples, fractional counts and mutable receiver. Breakpoint/profile exclusion is inherited from the common outer native gate, not a new optimization-specific instrumentation feature. Unchanged policy flags are not a claim of new exhaustive independent breakpoint/profile tests. Initial C-kill comparison differed only in included math header declarations; gating the extra headers made the entire active source identical. The pre-seal diagnostic is retained. Native suite: **159 suites, 33,539/33,539 assertions**, zero skips; default-off golden **492** byte-identical cases.

## Linked and paired evidence

The before path repeats type and int-key work (`fcvtzs`), receiver dispatch and bounds checking, VM-slot traffic and original poll. The admitted linked scan path uses a receiver view already proven bounded at entry, post-indexed element load, a numeric guard, ordered `fadd`, a nonfinite test, original poll and integer progression. It still includes the full generic fallback. The linked symbol's parsed instruction bytes **1,064 → 1,468** grew; the dynamically executed instruction total fell. No timing hook or counter probe is linked in the timed images.

[Sealed protocol](native-tuple-read-protocol.md): Apple M2 Pro; two binaries with identical generated source and coverage, control/treatment selected by C flag; exact dyadic tuple, normal root and attachment, two untimed warm calls, full reset/argument/continue/result-check/checksum timing. Allocation of the single input tuple is outside the inner interval. Process counters include startup, construction and warmups.

| Case | Control median | Specialized median | Paired elapsed ratio [95% interval] | Process instructions ratio | Process cycles ratio |
|---|---:|---:|---:|---:|---:|
| Short: 64 elements, 12,000 calls | 5.277 ms | 3.378 ms | 0.637 [0.625, 0.649] | 0.652 | 0.789 |
| Scan: 4,096 elements, 512 calls | 9.638 ms | 4.589 ms | 0.474 [0.466, 0.483] | 0.487 | 0.627 |

Elapsed was **36.3% and 52.6% lower** in these two bounded cases. All 36 status-zero trial children, eight no-clock controls (including one actual raw entry per full call vs zero), six summaries and 90 sealed inputs passed offline audit. No reruns. This demonstrates a gain versus the same coverage generic *native* executor on one exact shape. It does not justify widening to mutable numeric arrays, unboxed backing types, allocation avoidance, or enabling a default. Broader data types, aliasing, allocation lifetimes and comparable SBCL representation studies remain separate.

[Raw evidence](native-tuple-read-evidence/), [design](native-tuple-read-plan.md).
