# SBCL benchmark codegen verification

AI-authored inspection of the agent-implemented benchmark ports, captured with SBCL 2.6.10 on ARM64. This is static machine-code evidence, not a timing or correctness result. Run `SBCL=/opt/homebrew/bin/sbcl make sbcl-codegen` to regenerate; the manifests identify source and FASL hashes, policy and compiler warnings. Disassemblies are deliberately ignored by Git; excerpts below preserve the evidence for the observations. The source-wide `notes.txt` files are not per-function notes. FASL code is load-address dependent. `sbcl-best` uses lower safety in several programs: its bar is conditional on its declared input and array invariants, not a claim of equivalent invalid-input behavior.

This inspection selects one representative hot kernel per program, not all benchmark work. Verdicts describe the selected path: **CLEAN** = no observed generic operations, allocation, full calls or residual type/bounds checks in that path; **CHECKED** = type/bounds checks; **CALLS** = full/indirect calls; **BOXED** = boxing/allocation; **GENERIC** = generic arithmetic. Multiple labels apply. Ordinary loop/algorithm comparisons are not type/bounds checks. Instruction counts below are static ARM64 instructions for explicitly identified paths, including branch and loop control; not retired instructions, cycles, or cost of called functions. Branch-dependent loops, recursive calls and library calls do not have one fixed whole-iteration cost: ranges or partial counts are explicitly marked rather than inventing a total. Code blocks show excerpts, not complete loops. `BL` to a local entry is not an FDEFN full call; an indirect hash-table call through `LEXENV` is a full indirect call even without a literal FDEFN annotation.

| Program | Hot function / unit | Shipped verdict | Best verdict | Best-arm inner-iteration bar and comparison |
|---|---|---|---|---|
| binary-trees | item-check / node | GENERIC, CHECKED, CALLS | CHECKED, CALLS | Recursive, no fixed count per node; two local recursive `BL`s on an internal node and fixnum/tag checks. Best replaces generic additions; construction remains allocation-intensive. |
| fannkuch | count-flips / swap | CHECKED | CHECKED | 20 instructions per swap on the successful loop path including backedge; two vector bounds checks. Same code in both arms. |
| fasta | write-random / emitted base | BOXED, CALLS, CHECKED | CHECKED | Data-dependent selection scan: seven instructions per nonmatching entry, plus outer generation/output path; no single fixed total. Best removes the shipped `FLOOR` full call and potential integer boxing. |
| k-nucleotide | count-kmers / window | GENERIC, BOXED, CALLS, CHECKED | BOXED, CALLS | 63 instructions in the best loop's straight caller body (1F88–2080), plus allocation/copy/hash callees; one vector allocated per window, three further calls. Best removes generic increment; algorithm still allocates keys. |
| mandelbrot | mandel-iter / complex iteration | CLEAN | CLEAN | 16 instructions for a nonescaping iteration including loop control; early escape executes 13. Both arms' kernel is the same. |
| nbody | advance / body pair | GENERIC, CALLS, CHECKED | CLEAN | 80 instructions for the pair loop C3C–D78, including loop control, no full calls, boxes or array bounds checks in that loop. Shipped generic arithmetic and generic vector access replace direct FP operations. |
| regex-redux | count-eight-mer / candidate | GENERIC, CALLS | CALLS | 24 caller instructions for a nonmatch, 25 for a match, including loop condition; plus matcher callee. Best replaces generic index increments with fixnum operations but retains the per-candidate matcher call. |
| revcomp | emit loop / base | GENERIC, CALLS, CHECKED | CALLS | Best local `emit-bases` code is embedded in GAME-MAIN: 49 caller instructions on the normal non-newline path (24C0–2560, then 24A0–24BC), plus two callees. Best substitutes table lookup for complement dispatch and character output, but calls vector helper and push-extend per base. |
| spectralnorm | AU / matrix element | BOXED, CALLS, CHECKED | CLEAN | 24 instructions per inner `j`, including four loop-control instructions; direct double-float loads and arithmetic. Shipped calls `SPECTRALNORM-A`, checks boxed values/bounds; result boxes on the outer row path. |

## Per-program evidence

### binary-trees

The best `BINARY-TREES-ITEM-CHECK` is recursion, not a loop: internal nodes perform two local recursive calls, with child cons checks and a result fixnum test; no generic arithmetic or node allocation in this checking function. The construction function allocates a cons per node and also recurses. The shipped checker is heavily recursively inlined (2,152 static instructions) and uses `TWO-ARG-+`; static size is not a per-node count. Local recursive calls are distinct from FDEFN calls.

```text
best:  BFC: MOV NFP, NL1          C04: BL L0
       C18: LDR R0, [R2, #1]     C1C: AND NL1, R0, #15
       C50: BL L0                C5C: ADD NL1, NL2, R0, ASR #1
       C68: TST NL1, #13835058055282163712
shipped: D7DC: LDR LR, [NULL, TMP] ; SB-KERNEL:TWO-ARG-+
         D7E4: BLR LR
```

### fannkuch

Both ports have the identical swap path in `FANNKUCH-COUNT-FLIPS`, L3 through the L4 backedge (20 instructions). Each swap loads and compares the vector length twice before accessing it; no boxing, generic arithmetic or calls in that path. A separate flip-counter increment has an overflow trap. The emitted copy loop and outer permutation generator are different paths, so 20 is not the cost per permutation.

```text
AC8: LDR NL2, [R0, #-7]    ACC: CMP NL2, NL0
AD0: BLS L8                AD8: LDR NL4, [TMP, #1]
AE0: LDR NL3, [R0, #-7]    AE4: CMP NL3, NL2
AE8: BLS L9                AF0: LDR NL2, [TMP, #1]
B04: STR NL4, [TMP, #1]    B10: CMP NL0, NL1
B14: BLT L3
```

### fasta

`FASTA-WRITE-RANDOM` includes the inlined LCG and cumulative search. On the best nonmatching search path L1–L2 there are seven instructions per comparison, with no bounds trap there because the scan termination controls the index. The outer emission includes array bounds, string-representation and byte-range checks; the scan may stop at different entries and newline emission adds work. Shipped has a conditional bignum allocation path and FDEFN `FLOOR` call for the unbounded fixnum modulo; best replaces it with bounded integer reciprocal multiplication and subtraction. No full call or allocation was observed in the best ordinary emission loop.

```text
best:    1C8: MOVZ TMP, #3877    1CC: MUL NL0, NL2, TMP
         1E8: UMULH NL1, NL0, NL2  204: SUB NL0, NL0, NL1
         228: ADD TMP, R4, NL0, LSL #2  22C: LDR D0, [TMP, #1]
         230: FCMPE D1, D0       234: BMI L3
         238: ADD NL0, NL0, #2   23C: CMP NL0, NL1  240: BLT L1
shipped: 2CC: LDP TMP, LR, [THREAD, #112] ; mixed-tlab
         308: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN FLOOR>
         318: BLR LR
```

### k-nucleotide

`KN-COUNT-KMERS` creates a new subsequence for each window in both arms. Best L0 through loop branch is 63 instructions in the caller, excluding the four callees: allocation, `UB8-BASH-COPY`, indirect hash lookup and indirect update. The `CSEL` copy-length comparison remains, but is algorithm/copy control, not an observed type trap in that path. The shipped path calls `SUBSEQ`, generic `TWO-ARG-+`, and indirect hash methods, and has a conditional integer overflow allocation. The allocations are not float boxing.

```text
best:    1FB0: LDR LR, ... ; SB-VM::ALLOCATE-VECTOR-ON-HEAP
         1FB4: BLR LR
         1FF4: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN SB-KERNEL:UB8-BASH-COPY>
         2004: BLR LR        2034: BLR LR        2068: BLR LR
shipped: 206C: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN SUBSEQ>
         20C8: LDR LR, [NULL, TMP] ; SB-KERNEL:TWO-ARG-+
```

### mandelbrot

Both `MANDEL-ITER` disassemblies have the same recurrence body: five FMUL, four FADD and one FSUB, plus constant, floating comparison, conditional exit, counter increment, count comparison and backedge. Thus a continuing iteration is 16 instructions; an escaping one stops after 13. No generic arithmetic, allocation, full calls, or type/bounds tests appear in this kernel. This is the standalone inline-declared function; its inlined caller has additional pixel/output work.

```text
best: 50: FMUL D2, D1, D1    54: FMUL D3, D0, D0
      58: FMUL D0, D1, D0    5C: FADD D0, D0, D0
      64: FSUB D1, D2, D3    74: FADD D2, D2, D3
      7C: FCMPE D2, D3       80: BGT L2
      84: ADD NL0, NL0, #2   88: CMP NL0, #100  8C: BNE L0
shipped: 94: FMUL D2, D1, D1  C0: FCMPE D2, D3  D0: BNE L0
```

### nbody

`NBODY-ADVANCE` pair loop best L1–L2 spans 80 instructions per continuing pair. It has direct `LDR/STR D` array accesses, scalar FP including hardware `FSQRT` and `FDIV`, and only the pair-loop comparison. No generic arithmetic, boxing, full call, type or bounds checks in that pair loop. The shipped version uses generic vector access and arithmetic routines (which may box their numeric results); it also calls `SQRT`. Counts exclude the subsequent position-update loop.

```text
best:    C3C: ADD TMP, R5, NL1, LSL #2   C40: LDR D0, [TMP, #1]
         C4C: FSUB D3, D0, D1            C8C: FSQRT D1, D0
         C94: FDIV D2, D6, D0            D6C: STR D0, [TMP, #1]
         D74: CMP NL0, #10               D78: BNE L1
shipped: 074: LDR LR, [NULL, TMP] ; SB-KERNEL:TWO-ARG--
         07C: BLR LR
         200: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN SQRT>
         210: BLR LR
```

### regex-redux

`RR-COUNT-EIGHT-MER` tests candidate positions via a full `RR-EIGHT-MER-MATCH-P` call in both arms. Best caller paths execute 24 instructions for a nonmatch and 25 for a match (including the loop condition, excluding matcher); no generic arithmetic or boxing in that caller loop. The matcher is branch-dependent and has its own checks/calls, so these are not total regex costs. Shipped adds generic `TWO-ARG-+` calls to advance index and count. Both preserve the candidate-limit comparison; it is algorithmic rather than a type test.

```text
best:    4C: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN RR-EIGHT-MER-MATCH-P>
         5C: BLR LR          74: ADD NL0, NL0, #2
         94: CMP NL1, NL2    98: BLS L0
shipped: E20: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN RR-EIGHT-MER-MATCH-P>
         E58: LDR LR, [NULL, TMP] ; SB-KERNEL:TWO-ARG-+
         E60: BLR LR
```

### revcomp

Shipped `RC-EMIT-REVERSE-COMPLEMENT` calls the complement function and output machinery per base, and uses generic `TWO-ARG-+`/`=`. Best embeds its local `emit-bases` worker within `GAME-MAIN`; inspecting GAME-MAIN is necessary here, not a substitution of setup for the worker. Its ordinary non-newline path has 41 caller instructions (25 from 24C0–2520, eight from 2524–2540, eight from 2544–2560), then eight more from 24A0–24BC before the next iteration: **49**, excluding the data-vector and push-extend callees. These calls can perform allocation/checks internally; the shown caller has no generic arithmetic and does not itself allocate each base. Every 60th base adds the newline path. The adjustable vector helper, not a proven in-loop FDEFN type check, handles storage.

```text
best:    24EC: LDR LR, ... ; SB-KERNEL:%DATA-VECTOR-AND-INDEX
         24F0: BLR LR         24F8: LDRB WNL0, [TMP, #1]
         2500: LDRB WNL1, [TMP, #1]
         2510: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN SB-VM::PREPARE-VECTOR-PUSH-EXTEND>
         2520: BLR LR         2540: STRB WNL1, [TMP, #1]
shipped: CEC: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN RC-COMPLEMENT>
         CFC: BLR LR          D48: LDR LR, [NULL, TMP] ; SB-KERNEL:TWO-ARG-+
```

### spectralnorm

Best `SPECTRALNORM-AU` L1–L2 has 24 instructions per `j`, including conversion of two indices, FP denominator/division, vector load, multiply/add, increment and four control instructions. There are no full calls, allocations or dynamic type/bounds checks in the inner path under safety 0. `SPECTRALNORM-ATU` has the analogous transpose kernel. Shipped AU invokes `SPECTRALNORM-A` per element, tests the returned value and vector element for double-float tags and checks bounds. Its outer row result allocates a boxed double, not once per inner `j`; the called helper may allocate the returned value.

```text
best:    40: MOV NL1, NL2      44: UCVTF D1, NL1
         78: FDIV D1, D2, D1  80: LDR D2, [TMP, #1]
         84: FMUL D1, D1, D2  88: FADD D0, D1, D0
         98: CMP NL1, R0      9C: BLT L1
shipped: CA8: LDR LEXENV, ... ; #<SB-KERNEL:FDEFN SPECTRALNORM-A>
         CBC: BLR LR          CD8: AND NL1, R0, #15
         CE8: CMP NL1, #29    CF8: BLS L10
         D4C: LDP TMP, LR, [THREAD, #112] ; mixed-tlab (outer row)
```

## Related evidence

The earlier AI-authored [unboxing lessons](sbcl-unboxing-lessons.md) and [plan](sbcl-unboxing-lessons-plan.md) explain the representation issues; [fannkuch artifact analysis](fannkuch-sbcl-artifact-analysis.md) discusses its generated code in detail. The [scalar SBCL evidence](scalar-sbcl-evidence/) and [p1 code comparison](ttfx-p1-code-comparison.md) provide independent scalar and strict-FP context. Do not infer benchmark speedups from these instruction listings alone.
