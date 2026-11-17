# AI-authored SBCL compile-only static review

No kernel function, MAIN, benchmark timing, or clock function was invoked by this agent. Compilation and original-FASL extraction only. Parent owns all semantic execution gates and trials. The compiler's own compilation-duration diagnostic remains unmodified in compile.log; it is not a workload measurement.

## Frozen build

- Baseline 12192618; `/opt/homebrew/bin/sbcl` reports SBCL 2.6.10.
- Source SHA256 `12023d1e529515f7cb1baf45316c5b7189421763109c28f8854a92b2791b8a4b` was sent to parent and independently reviewed before parent authorized compilation.
- Exactly one compilation; original FASL SHA256 `98d56c365feafed675e2a1b17a5b070277fe3bd238ecd4e2b5b6bf19d6fdcbf1`.
- COMPILE-FILE warnings NIL, failure NIL; 18 compiler optimization notes retained. No source changes after compilation.
- Extraction script uses the prior `/tmp/bender-study-kernel-compile-xO2n0b/export-code.lisp` mechanism and loads the original FASL without recompiling or reconstructing assembler.

## Boundaries and bytes

| Function | XEP prefix | Body | XEP+body | Text | Code area |
|---|---:|---:|---:|---:|---:|
| branch-weighted | 84 | 156 | 240 | 272 | 288 |
| branch-extra | 84 | 172 | 256 | 288 | 304 |
| branch-copy | 116 | 156 | 272 | 304 | 320 |
| branch-root | 84 | 240 | 324 | 356 | 368 |

The 16-byte simple-fun entry header printed by SBCL as `.ENTRY` is not an executable instruction and is excluded from XEP-prefix/body. It remains in text/code-area snapshots. Those larger snapshots additionally retain component constants and metadata/trailer material. Raw bytes are a snapshot of this FASL load, so relocated addresses should not be expected to reproduce across processes. All disassembled instruction words were checked byte-for-byte against the raw XEP+body snapshot.

## Actual machine observations

Read each `*.component-disassembly.txt`, not a normalized or invented instruction listing. All four contain separate FMUL/FADD/FSUB and no FMADD, FMSUB, FNMADD, FNMSUB, FMLA, or FMLS mnemonics. Safety-3 XEPs retain arity and boxed double argument checks.

- **weighted:** D0 induction, D1 total, D2 scale, D4 bound. Threshold compare at component line31 and loop bound at37; two separate multiplication paths. Boxed double return has TLAB allocation/interrupt handling. No explicit loop-body polling instruction appears in this straight-line arithmetic loop.
- **extra:** D0 induction, D1 extra, D2 total, D3 scale, D5 bound. Actual two accumulators remain separate. Final FADD D0,D2,D1 remains at line41. Boxed return handling follows loop.
- **copy:** D2 starts from scale D3 at line36, actual FMUL D2,D0,D2 at40 precedes dynamic cutoff compare D0,D5 at41, copied scale is reloaded by FMOV D2,D3 at44. Forwarded local needs no separate move. Dynamic cutoff remains an argument with its own XEP double check.
- **root:** Opaque ROOT arrives in R2 without a numeric type check. Loop positive arm FMUL at line33 is followed by a real boxed carry allocation/write into R2 (lines34-48), and total is updated afterward at49. The final FCMPE D3,0 at54 and BMI L9 at55 preserve the n<0 dynamic return: negative input skips total boxing and returns existing R2 via MOV R0,R2 at71. The numeric overwrite is NOT removed; carry allocations occur in the first three iterations for the frozen N. Nonwriting arm FSUB is at76. Carry allocation has pending-interrupt machinery; later pure arithmetic iterations have no explicit dedicated poll shown.

## FP metadata and comparison limits

Metadata-only inspection found default traps `(:OVERFLOW :INVALID :DIVIDE-BY-ZERO)`, rounding `:NEAREST`, fast mode NIL. The narrow dynamic trap mask yields traps NIL, same rounding/fast defaults; underflow/inexact policies were not globally rewritten. Current/accrued INEXACT flags were already present. MAIN checks effective rounding/traps/fast metadata and reports finite-binary64 policy.

`internal-time-units-per-second` is 1,000,000. MAIN's elapsed_ns is an honest integer unit conversion, not a claim of a nanosecond-resolution clock.

The full SBCL and Bender source workloads are semantically matched but have different runtime ABIs. SBCL boxes each numeric function return, conditionally boxes root carry updates, uses SBCL native calling/allocation/interrupt machinery, and may allocate bignums for unsigned 64-bit result stability checks. Bender uses its own boxed arguments/frame/fiber/reset/polls/checks. These costs were retained, not tuned away. Static instruction counts include cold code and are not dynamic iteration counts.
