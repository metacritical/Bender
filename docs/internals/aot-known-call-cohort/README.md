# Capability1c noncapturing registered-known-call cohort

AI-authored implementation and tests under user direction. **Pending parent/Luna review; not cleared for timing.** No timings, commits or pushes by implementation agent. Capture rejection in `vm.c:650` remains untouched. Previous studies are unchanged.

## Implementation scope

`BENDER_NATIVE_KNOWN_CALL=1` selects plain nonterminal call sites in existing fixed-arity eligible executors only when the immediately preceding original opcode is PUSH/PUSH2/PUSH3. The site certificate scans **every unconditional and conditional jump target, including backward edges**, and refuses any target that can bypass the push by landing on CALL. Fused call superops, optional signatures, captured callees, tailcalls, method/cfunction/container/FFI routes remain excluded. Dynamic argument count from live stacktop-stackstart is rechecked against the certificate and exact live callee arity; the static push count is not authoritative.

The live callee function must equal the actual caller slot's function, have no outer captures, and have a normal registered executor. Cold registry-generation/descriptor mismatch runs exact unique lookup: zero/ambiguous matches refuse, never first-match. Proof is stored on the GC-owned definition as native_known_code/staticdescriptor + registry generation, not a heap-def side cache. Warm path compares descriptor/generation/verified epoch; full bytecode match occurs only on cold lookup or required epoch revalidation. Registry publication changes generation so new ambiguity invalidates the proof.

The new gate delegates **all call effects** to unchanged `bender_native_call_enter`: original condition1 poll → commit callerK → ordinary real funcframe → collection. It returns FRAME to existing flat trampoline. Captures/debug/profile/trace/overflow/arity checks remain authoritative. Return stays existing deferred ret-pop, result slot then GC with saved callerK then commitK+1. No default poll/frame/GC/return core is replaced. Known calls increment distinct `BENDER_NATIVE_STAT_KNOWN_CALLS=18` in addition to normal continuation count.

New definition cache fields reset adjacent native_verified in allocator, unmarshal, native-link clone/body replacement and FFI alias-body replacement. Placeholder unmarshalling already memset-initializes all fields. Static descriptor pointers are nonheap like native_code and are not serialized as code capability.

## Concrete measurement workload and registration

Unchanged preexisting `test/fixtures/native-call-residual.ben` residual-direct caller4args → residual-add2args, PUSH2PC6/plainCALLPC7. PRIVATE/S1A/S4 disabled; normal leaf selector threshold0 deliberately emits normal leaf executors without enabling private producer. No PGO/edge profile is used in either arm; existing continuation manifest is empty. Both arms use identical source/runtime/compiler settings and explicit normal source-derived descriptor registration in a no-clock driver (`test/native-known-call-workload.c`). This is a registered-known-at-runtime function argument, not source-name monomorphism.

Builder `../build_known_call.py` runs baseline first and asserts zero known/continuations before candidate emission/verification. Cohort `/tmp/aot-known-call-o3n4rca1`:

| Work4096x32 | Control | Known-call |
| --- | ---: | ---: |
| Distinct known transitions |0|131,072|
| Interpreted Bender calls |131,072|0|
| Existing continuation count |0|131,072|
| stdout SHA256 | `384c13d72d81446a49169a06035f8a900d20fd11b6c1721807700135b34d130c` | identical |

Result checksum_bits=`41c004c000000000`; N1x1/N100x4/N4096x32 all match independent dyadic oracle `n*n+4.75*n`. Counter output is stderr and is part of the ordinary unhooked executable; no separate activation hook needed. Manifest includes argv, source/native/runtime/binary hashes, exact commands, checks and assembly. It remains `cleared_for_timing:false` until review.

## Linked path

Candidate caller `_nx_6` calls `_bender_native_known_call_enter` at`0x10000413c`; control lacks that gate at its call site. Successful route returns FRAME rather than dispatching JOP_CALL. Candidate gate:

- `0x1000178d0..0x1000178e4`: generation/code comparisons jump around cold unique lookup`...78ec` on warm match.
- `0x100017918..0x100017934`: verified-code/epoch comparisons skip revalidate`...793c` when current.
- `0x100017950`: delegates unchanged call-enter, then increments known counter only result1.

These static branches plus exact one-cold-lookup over100successes in a separate counted test prove the second/subsequent call uses compare-only warm uniqueness. Entry/epoch validation, TLS, publication, GC and layout overhead remain; no speedup is predicted.

## Completed test evidence

`test/native-known-call-sites.ben`: every forward/backward target class JMP/JMPIF/JMPNO/JMPNI/JMPNN; fused refusal. `test/suite-native-known-call.sh` uses ordinary source-derived control/candidate descriptors and no private ABI. Base test proves baseline0/candidate100; quantum1..4 result parity; paired parked frames at poll ordinals1..12 compare actual functions, PCs, frame indices/prevframe/flags, stacktop/start, quantum remaining and all slots; seven gate refusals preserve stack/frame/savedPC/quantum; duplicate publication invalidates unique proof. Added code mutation+invalidate/revalidate refusal/recovery and forced collection pressure.

Separate counted runtime asserts exactly **one** cold unique lookup for100successes (next99warm). Matrix normal, counted, portable-dispatch, no-NaN-box and ASan/UBSan; no fake header layout. Default golden492cases and full native/return-GC suite results are recorded in final handoff after completion. No claim that this covers captured calls or makes fullPBM main eligible.
