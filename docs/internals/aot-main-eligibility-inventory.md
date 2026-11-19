# Track B1: original PBM main eligibility and split-region blockers

AI-authored read-only code/descriptor inventory under user direction. No benchmark execution, timing, runtime edits or B2 implementation. Original source `bench/benchmarksgame/mandelbrot.ben`; descriptor obtained by evaluating only definitions before top-level os/exit, then disassembling actual main. Raw PC listing archived `/tmp/phase2-ab-inventory-GDcGLYyZ/pbm-main.txt`; paired reduction listing `/tmp/phase2-ab-inventory-GDcGLYyZ/reductions.txt`.

## Correction: unused [&] does not imply VARARG here

Although source line38 says `(defn main [&] ...)`, actual compiler descriptor is **vararg=false**, flags1625030656,16slots, no nested defs. The unused rest binding is eliminated. Therefore it is incorrect to rank VARARG as this actual main's concrete blocker. Exact flag/arity/environment/word metadata must be used for future eligibility claims, not source syntax alone.

Two different gates matter:

- Ordinary Tier-B loop executor `tools/loop-executor.ben:174–194` admits guarded calls/pushes/get/div boundaries, but **`borim` is absent** from its bitwise map/allowed op handling. Main contains borimPC52; this can prevent even ordinary loop descriptor selection.
- PC0 split `tools/native-pc0-entry.ben:5–28` intentionally admits only bounded call-free scalar operations; calls, pushes, get, division, borim and tailcall reject the whole definition. It does not presently split arbitrary interior regions out of an ineligible definition.

## Complete concrete rejecting-PC/effect inventory

All other PCs in the77word main are admitted scalar/control/constant loads under the current PC0 allowlist, subject to numeric/int32 execution guards. **Every PC0-rejecting instruction** follows:

| PCs | Original opcode | Meaning / effects |
| --- | --- | --- |
|1|callk1,0,0|dyn(:args), dynamic environment/C call |
|3|get0,1,2|argument collection lookup, nil/default branch |
|7|call1 1,2,0|scan-number, parse/error/C call |
|8|divim0,1,8|capacity arithmetic numeric fallback/VM boundary |
|15|call1 0,3,2|buffer/new allocation |
|17|push2 0,2|args for header push-string; stack capacity/GC seam |
|19|call2,3|buffer/push-string constant P4 header |
|21|push3 1,3,1|string header formatting args |
|23|push3|final newline formatting arg |
|25|call3,4|string n-space-n-newline allocation/formatting |
|26|push2 0,3|args for second header append |
|28|call4,5|buffer/push-string formatted header |
|34|div6,7,1|row coordinate `(2*y)/n` |
|43|div11,12,1|pixel coordinate `(2*x)/n` |
|47|push2 12,7|boxed cr,ci arguments, normal stack/GC semantics |
|49|call11,13|actual captured mandel-iter closure; resultslot11, callee13 |
|52|borim6,6,1|conditional bit-or1; immediate bitwise not in PC0/generic currently |
|56|push2 0,6|out/byte append arguments |
|58|call13,14|buffer/push-byte full-byte emission |
|68|push2 0,15|out/padded byte args |
|70|call10,12|buffer/push-byte final row partial byte |
|74|push2 3,0|stdout/out args |
|76|tcall3|file/write terminal C call/I/O |

Call target constants in actual main: dynconstant1, scan-number3, buffer/new4, buffer/push-string6, string9, mandel-iter11, buffer/push-byte12, file/write14. Constants stdout13, floating1.5constant10. Loads of opaque callable constants do not themselves invoke effects, but original call identity still needs runtime validation.

## Original nested-loop regions and numeric/control PCs

- Outer y headerPC30 `(lt5,3,1)`/PC31 exit→73; backedge72→30; row scaling32–35; resets36–38.
- Inner x headerPC39 `(lt10,9,1)`/PC40 exit→63; body41–61; backedge62→39.
- x coordinate41ldi2,42mul,43div,44ldc1.5,45sub; packing46slim byte<<1; call47–49;50eqim result==50;51jmpno→53;52borim;53bits++;54eqim bits==8;55jmpno→61;56–58append;59/60resetbyte/bits;61x++.
- Row partial-byte63gtim bits>0/64branch→71,65ldi8,66sub8-bits,67sl bytebycomputedcount,68–70append;71y++;72backedge.

Both loops and conditional append edges must retain original call/backedge poll ordinals. Header/scratch/root slots include out0,n1,y3,ci7,byte6,bits8,x9 and computed/scratch10..15. Real frame remains main's actual function and savedPC; no synthetic caller must replace it merely to manufacture eligibility.

## NX_BUFFER_PUT is not push-byte

`NX_BUFFER_PUT` at `loop-executor.ben:755–756,777–778` calls existing-index `bender_native_buffer_put_fast`, implemented `src/core/value.c:825–847`: integerkey/value, index≥0 and **index<buffer.count**, single byte overwrite, no growth, no count update, no append return value. It correctly refuses before mutation on growth.

Actual buffer/push-byte is `cfun_buffer_u8` (`buffer.c:273–283`), variadic at least1arg, loops over byte args validating each integer and calls `bender_buffer_push_u8`; `buffer.c:156–159` does `buffer_extra(1)` (possible realloc), writes at oldcount then increments count; returns original buffer. Treating append as `NX_BUFFER_PUT(buffer,count,value)` always refuses, while extending count first would reorder observable errors/state and cannot be inferred from capacity. No source rewrite to put/new-filled is authorized by this inventory.

## Can inner loop be split with captured-call + existing fast-put?

**Not as stated.** Captured-call transition is one necessary piece; existing fast-put does not implement append, and division/borim/interior-region attachment/poll/frame reentry still need coverage. A defensible staged strategy is materialized *ordinary boxed* main region around original39–62, keep division43 and append58 as original-PC VM boundaries, add captured-callee continuation under actual-closure frame contract, and return/reenter at current real main PC. That is less native residency than an all-native loop but preserves unsupported effects and can separately attribute dispatch wins. It is not automatically eligible for the call-free certified-region emitter or its deferred-publication observer assumptions; those must remain excluded on calling/effectful regions.

## Blockers ranked by proof/implementation cost

1. **Low/local: borim support or explicit VM boundary.** Mirror original integer bit-op guards/unsigned-shift behavior; allow descriptor validation and region mask without silently changing numeric/error semantics. Bounds byte/bits proof optional if keeping generic guarded operations. This alone does not authorize calls/effects.
2. **Moderate: interior region selection for actual main.** Descriptor must bind all original words/metadata, permit safe entries at39 and relevant post-boundary PCs, enforce no hidden predecessors and exact argument/scratch state; no whole-definition PC0 claim. Keep vararg issue based on actual descriptor, not source. Ordinary emitter already supports many boundary operations, but selecting subregion from a currently rejected main and resuming after calls needs explicit region masks/trampoline re-gating.
3. **Moderate: captured Bender call transition.** Existing `call_enter:650` refuses envcount>0. Reviewed §6 proposal can lift only under actual closure installed as frame.func before collection, live LDU per-instance reads, no captured-value cache, metadata/epoch gates, trace/profile/breakpoint fallback, exact one call poll/deferred return GC savedPC. Requires capture mutation/on-stack alias/realloc/GC/firing callee interruption tests, not a name-based Mandel bypass.
4. **Moderate to high: division43.** Safest initial region boundary preserves original arithmetic order `(2*x)/n` then -1.5; native divide needs numeric/domain/zero/error/strict-rounding guard policy and dynamic-method fallback. Do not algebraically hoist2/n, which changes PBM boundaries.
5. **High if admitted natively: append58.** New append-ready/commit contract must prove exactcfunidentity/argc/types/arity, capacity/countoverflow, errors before mutation, original one poll, returnedbuffer/resultslot/pushedargs reset, PC committed before side effect, post-call GC, realloc/no stale pointers, synchronous observer contract. Existing buffer/push-string ready/commit path is a precedent, **not** proof NX_BUFFER_PUT can append. Initial boundary avoids this proof.
6. **Unnecessary initial scope: outer y tail/padding/header/I/O.** Keep buffer/new/headerformat/stringappends, row partial-byte70 and terminal file/write outside inner region. Their allocations/IO/finalizer/error/root behavior need no new fast path for B1's inner-loop experiment.

B2 should separately choose minimal ordinary boundary-rich region vs fully native append/divide, declare counter/activation evidence per dynamic edge and preserve existing fullPBM output semantics. No code or timing is authorized by this read-only note.
