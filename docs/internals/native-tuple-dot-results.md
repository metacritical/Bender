# Verified native two-tuple dot product

AI-authored, user-directed continuation of the native-efficiency roadmap. Baseline `f8062a0c`. This extends the useful read-only-region mechanism to one new ordinary-source shape, not a general dot-product intrinsic or a new representation. `BENDER_NATIVE_TUPLE_DOT=1` enables generation; C `BENDER_NATIVE_TUPLE_DOT=0` removes exactly the new path. Default stays off. The earlier one-tuple fold is unchanged.

## Proof and compatibility

The normal producer emits the same single public executor descriptor for both arms, and the selector recognizes exactly 11 original instructions, 9 slots, arity 3, exact flags/words and canonical decoded operands, without constants, captures or nested definitions. Existing native registration validates the descriptor against the live bytecode. Guard both boxed immutable tuples and the exact int32 index/trip-count relation `0 ≤ i ≤ n ≤ min(lhs.length, rhs.length)` before beginning. Original receiver slots keep both tuple payloads and all elements rooted. No callback or allocation occurs in the resident region; the existing nonallocating poll stays at each original taken backedge. The generic path is still present.

Both original GETs commit in order. A nonnumeric or nonfinite operand hands the two boxed elements to unexecuted MUL at PC6. The finite-operand multiply executes once, in source order; nonfinite product commits before exiting at ADD PC7. Sum overflow commits once and resumes at increment PC8. The successful resident path does separate strict binary64 multiply and add; no FMA. Latch interrupt materializes all executed writes at PC9 before the original jump retires. Normal completion leaves RETURN PC10 to the ordinary path. Zero-trip preserves signed zero and untouched boxed scratch. No allocation, GC barrier or frame removal is claimed.

- Independent review covered the design and the implemented lowering. Its frontier-test gap was addressed with an all-nine-slot oracle, exact frame header/flags/indices, unchanged receiver identity, exact local continuation and a per-PC retirement census from actual PC2 entry. Generic/native/interpreter are also compared at public error/interrupt boundaries and for result bits. Tests deliberately do not require the generic native control to exit at the resident tier's internal nonfinite frontier.
- **27** selector assertions; **seven** native exact-state configurations, including budgets 1/2, portable, non-NaN-box, no-interrupt, compiled kill, ASan/UBSan (existing custom-stack diagnostic). Test fixtures include aliases, arrays, independently short lhs/rhs, fractional limit, failures on either operand, nonfinite inputs, product/sum overflow, zero trip and GC while parked. Initial harness mistakenly expected PC8 at latch; corrected to PC9 and retained the failed pre-seal evidence.
- Generation off matches baseline emitter; compiled-kill active C equals generation off. **160 suites, 33,566/33,566 assertions, zero skips; 492 golden cases byte-identical**. The specialized symbols confirm indexed loads from both tuple views, `fmul`, `fadd`, the original poll and no fused operations or test hooks. Static parsed executor bytes **1,488 → 2,256**; dynamic process retirement decreased. This is not a reduction of all code size or memory traffic.

## Fresh paired experiment

[Protocol](native-tuple-dot-protocol.md): same generated source, descriptor coverage and runtime object, separate linked binaries selected by the compile flag. Apple M2 Pro, strict binary64. Two caller-owned dyadic tuples constructed outside the timed region; two warm full calls; exact result/checksum in full reset/continue repetitions. Eight paired observations per case and four excluded warmup children; no retries or exclusions. All **93** sealed inputs, **8** no-clock controls, **36** raw children and **6** summaries passed audit. Attribution controls show 12,000/512 specialized entries and zero for the respective generic controls.

| Case | Generic native median | Specialized median | Elapsed on/off [95% paired interval] | Process instructions | Process cycles |
|---|---:|---:|---:|---:|---:|
| Short: 64 elements, 12,000 calls | 6.773 ms | 3.919 ms | 0.577 [0.562, 0.592] | 0.599× | 0.730× |
| Scan: 4,096 elements, 512 calls | 13.727 ms | 5.921 ms | 0.437 [0.424, 0.455] | 0.461× | 0.578× |

That is **42.3% and 56.3% lower elapsed time** on these two matched cases. Process PMU includes startup, tuple construction and warm calls. The result supports extending resident work through an independently admitted read-only region. It does not cover mutable arrays, unboxed storage, allocating or call-heavy code, broader dot-product bytecode, an SBCL comparison or changing production defaults. [Retained raw evidence](native-tuple-dot-evidence/).
