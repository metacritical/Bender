# VM shift semantics: options for a user decision

**AI-authored analysis. The user selected option A; numeric shifts now mask counts.** Scope: the three numeric 32-bit shift opcodes, their immediate forms, and the core functions built from them. Boxed/abstract integer overloads remain separate. Analysis uses the checked-out repository and locally available upstream ref; no network, builds, or test runs were used.

## Current behavior and promises

- `src/core/vm.c:2707–2723` maps `JOP_SHIFT_LEFT`/`_IMMEDIATE` to signed `<<`, `JOP_SHIFT_RIGHT`/`_IMMEDIATE` to signed `>>`, and `JOP_SHIFT_RIGHT_UNSIGNED`/`_IMMEDIATE` to unsigned `>>`. Register forms use `_vm_bitop` (`src/core/vm.c:704–726`); immediates use `_vm_bitop_immediate` (`:641–657`, `:684–685`). The signed 8-bit immediate is `CS` (`:78`), nominally -128..127; the decoding itself uses signed right shift. The compiler may choose register or immediate forms, so both must agree.
- With two numbers, left/right require an integral, finite int32 lhs; unsigned right requires an integral uint32 lhs; the register count must be an integral int32. `bender_checkintrange` and `bender_checkuintrange` are at `src/include/bender.h:962–963`. These are IEEE double *values*, not a separate integer type: integral doubles pass, fractions, NaN, infinities and out-of-range numbers error. Validation checks lhs first. Immediate counts are already integer bytecode operands. All results are boxed as numbers; unsigned results are 0..4294967295.
- Count <0 or >=32 invokes C undefined behavior (UB). Signed left of any negative lhs, including by zero, or of a nonnegative lhs whose shifted value is not representable in signed 32 bits invokes UB. Signed right of a negative lhs is implementation-defined in the C versions relevant here; common targets sign-extend. Valid unsigned right and nonnegative signed right are defined. UB is not merely an unspecified result: optimization may affect surrounding execution. CS decoding and unusual C integer-promotion targets warrant a portability audit too.
- If either register operand is nonnumeric, numeric checks are bypassed: `bender_binop_call` first tries lhs `:<<` or `:>>`, then rhs `:r<<` or `:r>>` with reversed argument order; failure raises an error (`src/core/vm.c:717–723, 861–876`). Unsigned and signed right share `:>>`/`:r>>` (superseded: unsigned right now dispatches `:>>>`/`:r>>>` with a `:>>`/`:r>>` fallback; see the last section). Immediate form invokes the lhs `:<<` or `:>>` method with the numeric immediate (`:641–650`); it has no nonnumeric RHS. Overloaded implementations define their own semantics.
- There are **no separate shift cfunctions** in `src/core/math.c`: `src/core/corelib.c:1361–1377` registers `blshift`, `brshift`, `brushift` as VM bytecode functions via `templatize_varop` (`:901–962`). Calls through those function values execute the same register opcodes; compiler-emitted operations may use immediate forms. The template returns 1 for zero arguments, computes `1 op x` for one argument, and left-folds successive operands for two or more (`:917–948`). The docs at `:1362–1376` say integer-only and shifting by the sum of shifts, and describe unsigned right as not preserving sign; they do not specify width, invalid counts, overflow, negative right, or errors. The sum wording is not generally equivalent to repeated shifts: e.g. reversal or masked counts can change the result. Preserve the actual fold unless a separate user decision changes the API; update docs accordingly. No separate exact edge-case promise was identified in the in-repo manual/docs search.
- Native shifts are currently VM boundaries, not an independent numeric implementation: see `docs/internals/binary-trees-native-refusal-analysis.md` and `test/suite-native-shifts.sh:8–9`. A comparison with a boundary tests routing/equivalence, not native shift semantics.

## Upstream and other languages

The locally stored `upstream/master` is `fe0e19804` (commit dated 2026-10-01); it is a snapshot, not a claim about the live remote. `git show upstream/master:src/core/vm.c` shows the same raw `_vm_bitop_immediate` at lines 142–161 and `_vm_bitop` at 180–202, including range checks but no count guard. Local `git log upstream/master -S '_vm_bitop(' -- src/core/vm.c` and corresponding immediate search identify `6b95326d7` (2018-12-27), the removal of a distinct integer number type; this search does not prove no changes under renamed macros. Thus no upstream fix is visible in the stored tip, and choosing a defined result can diverge from Janet's platform-dependent behavior.

C has the UB/implementation-defined rules above. Java masks 32-bit shift distances by 31 and 64-bit by 63; JavaScript Number bitwise shifts convert to 32-bit and mask by 31 (BigInt differs). Rust built-in shifts normally panic on overflow with overflow checks enabled (typically debug) and typically mask in unchecked/release builds; explicit checked/wrapping methods provide chosen behavior. Lua 5.4 integer shifts are logical, reverse direction for negative counts, and zero for magnitudes >= integer width (typically 64). These analogies do not imply adopting their type conversions or overloaded integer semantics.

## Common proposed numeric contract for A–C

Keep all existing operand validation, overload dispatch and left-fold behavior above. For valid numeric inputs let `u` be the low 32 bits of lhs, `s(u)` its mathematical signed two's-complement value (u if u < 2^31, otherwise u - 2^32), and `L(u,k) = (u * 2^k) mod 2^32`, for k in 0..31. Signed left returns `s(L(u,k))`; signed right returns floor(lhs / 2^k), i.e. arithmetic sign extension; unsigned right returns floor(u / 2^k). Thus signed overflow and negative signed left are deliberately modulo, and negative signed right is explicitly arithmetic, including k=0. Input domains remain different: negative lhs for `brushift` is still an error, not reinterpreted as uint32. All outputs are exact double integers. Invalid numeric inputs error before applying count policy. For A–C, per-step overloaded operations are untouched, even for large or negative counts; do not impose numeric semantics on user methods.

| Option | Count < 0 | Count 0..31 | Count >= 32 | Compatibility, hot path, native implementation |
|---|---|---|---|---|
| **A: mask** | Use `(uint32 count) & 31`, e.g. -1 becomes 31. | Common contract. | Mask to 0..31, e.g. 32 becomes 0. | Resembles common hardware and Java/JS, but old C UB offered no guarantee; differs on platforms/optimizations that behaved otherwise. One mask, often fused into hardware variable shift; explicit modulo-left and portable arithmetic-right may add instructions. Native code emits 32-bit mask/shift and sign extension, preserving guards and overload/error exits. |
| **B: Lua-like** | Magnitude >=32 returns zero; otherwise reverse direction by `-count`: left reverses to **logical** right of its 32-bit pattern, signed right reverses to modulo left, unsigned right reverses to unsigned modulo left. Signed results use `s`, unsigned results use u. Avoid negating INT32_MIN. | Common contract: signed right remains arithmetic, unlike Lua. | Zero for all three, including negative signed lhs on right. | Changes hardware-masked behavior: `(blshift 1 32)` becomes 0 rather than typical 1; `(blshift 1 -1)` becomes 0 rather than typical INT32_MIN. It is Lua-*like*, not identical: positive signed right remains arithmetic, and unsigned lhs restrictions persist. Range/direction branches and possible mispredictions cost more; native emits magnitude checks and reverse-direction paths. |
| **C: error** | Raise a catchable shift-count range error. | Common contract. | Raise the same range error. | Surfaces latent errors rather than a result, including `(blshift 1 32)` and negative counts. One unsigned `count < 32` check, predictable for normal workloads; VM/native slow paths must preserve identical error and state. Native may prove constant valid counts and omit check. |
| **D: keep C behavior** | C UB. | Raw C: unsigned right and nonnegative signed right defined; negative signed right implementation-defined; signed left negative/overflow UB. | C UB. | No intentional output change, but no portable meaning or reliable optimized result; documenting UB does not fix it. No additional VM cost. Native cannot safely promise VM equivalence on UB; retain boundaries for unsafe cases or only lower cases proven C-defined, with correct guards/fallbacks. |

For B, reversing signed left to logical right produces a nonnegative signed result for k>0; signed right reverse uses signed wrapping result. Unsigned reverse left returns an unsigned number. The table defines magnitude 32 and larger as zero even for arithmetic right, intentionally unlike saturating sign extension. A–C differ only on valid counts outside 0..31; all define previously UB signed left and implementation-defined negative right identically. Portably realize signed conversion without out-of-range unsigned-to-signed C casts: e.g. map high-bit-set `u` to `(int64_t)u - 4294967296` before boxing, and implement arithmetic right using unsigned operations with explicit sign fill or safe wider arithmetic. Never shift by 32 when forming masks/sign fill. Verify C integer promotions and target width, not just assembly output.

## Compatibility evidence and limitations

Searches of `test/` and `bench/` for the three function names found `test/suite-corelib.ben:29–39`: ordinary cases, rejection of signed 0x80000000, unsigned input 0x80000000, and explicit expected `brshift -1 16 == -1` in both immediate and dynamic forms. This depends on implementation-defined sign extension, preserved by A–C. `test/suite-unknown.ben:97–110` shifts 1 left sixteen times, within the C-defined range. `bench/benchmarksgame/mandelbrot.ben:53,63` shifts byte values; `bench/benchmarksgame/binary-trees.ben:52` has a dynamic count dependent on depth, normally small but potentially outside the domain at extreme input, and `1 << 31` is signed-left UB. There may be dynamic or generated calls not discoverable by this grep; no claim of exhaustive runtime coverage is made.

`test/fixtures/native-shift-boundary.ben:8–18` explicitly exercises -1, 31, 32, 63, 64 and invalid numbers, but `test/suite-native-shifts.sh` compares native-boundary output against the same VM on that platform, not a portable expected value. Its observations can change under A–C and are not normative. `test/fixtures/callgraph-golden/cg-u64.ben` and `cg-xor64.ben` use 32..56 with `int/u64` abstract values; overload dispatch, not numeric int32 semantics, governs them. Preserve them and test the distinction. Existing documentation `docs/internals/perf-plan.md:132` warns that negative left counts are not a right shift; B would contradict that note and requires updating it if selected. Tests and benchmarks were searched, not executed; no runtime or performance measurements are asserted.

## Required implementation verification after a decision

1. Add exact-output tests for all six opcodes and indirect function calls: counts INT32_MIN, -33, -32, -31, -1, 0, 1, 30, 31, 32, 33, 63, 64, INT32_MAX; lhs 0, 1, -1, INT32_MIN, INT32_MAX, unsigned 0x80000000 and UINT32_MAX. Include left overflow and negative lhs, arithmetic right, and immediate signed extrema/encoding versus register forms. Test variadic zero/unary/multiple and cancellation/repeated shifts explicitly.
2. Check integral doubles, fractional, NaN, infinities, out-of-range lhs/count, signed versus unsigned validation and error ordering; dynamic and immediate paths; overload lhs, reverse rhs, missing methods, side effects, exceptions, abstract int/u64, and unchanged overload arguments. Assert actual error types/messages where part of contract.
3. Build a **scratch-copy** UBSan-instrumented VM with shift checks and run the dedicated shift suite, including 0 and 31, negative lhs, overflow and out-of-range counts; require no shift UB in A–C. Include optimized builds and at least two architectures/compilers where practical. D cannot pass such a suite on its invalid inputs; sanitizers are diagnostic, not its semantics.
4. Once native code really implements shifts rather than exiting to the VM, differential-test native versus interpreter results, exceptions, overload calls and evaluation order across the full matrix; assert that native shift paths actually execute, alongside fallback tests. Retain boundary tests until coverage exists. Run existing suites and representative benchmark workloads; measure VM hot paths and native throughput, not just instruction counts.

## Recommendation — user decision required

**Recommend A (five-bit mask), subject to explicit user approval.** It totalizes all valid numeric int32 counts, best matches typical existing hardware results for out-of-range counts, is inexpensive, and permits straightforward native lowering. Explicit modulo-left and arithmetic-right remove the remaining C undefined/implementation-defined behavior; preserving dispatch keeps boxed 64-bit use separate. This is nevertheless a language semantics decision: user code relying on out-of-range behavior could change, including relative to the local upstream Janet snapshot. If surfacing mistakes is more valuable than hardware-style compatibility, choose C instead; B has a materially different negative-count meaning. Do not silently implement any option without the user's choice.

## Implementation decision

Option A is adopted. Shift opcodes remain VM boundaries except for the existing
guarded boxed-main in-region `slim 1` path, which executes natively within its
validated nonnegative, non-overflowing domain and therefore agrees. Broader native
lowering can be implemented and independently tested in a follow-up.

**Native follow-up (AI-authored).** Ordinary frame executors now lower all six
shift opcodes natively (`tools/loop-executor-shift.ben`): the same int32 / uint32
operand guards as the VM, then exact copies of the `src/core/util.h` helpers. A
non-number, non-integral or out-of-range operand exits before any effect at the
shift's PC, so overload dispatch and errors stay with the VM. Such descriptors
carry `shift_boundary_contract` 2; the boxed main region keeps its legacy shift
handling and contract 1; the registry refuses any value other than 0, 1 and 2.
`test/suite-native-shifts.sh` differentially tests the input-class matrix above
against the interpreter and asserts that in-domain operands never exit at a
shift. The abstract `int/s64` and `int/u64` shift methods were a separate
interpreter issue; see the next section.

## 64-bit abstract integers (`int/s64`, `int/u64`)

**AI-authored. The user chose Java's `long` rules.** The `:<<` and `:>>`
methods of `int/s64` and `int/u64` used to compute `(T)(uint64_t)x << count`
(`OPMETHOD` in `src/core/inttypes.c`), which was undefined for a negative
`int/s64` left operand and for any count outside 0..63, and
implementation-defined for a negative `int/s64` right shift. They are now
`SHIFTMETHOD`s that call `bender_shl64`, `bender_shr64`, `bender_ushl64` and
`bender_ushr64` in `src/core/util.h`:

- only the low 6 bits of each count are used (-1 acts as 63, 64 as 0);
- left shifts wrap modulo 2^64; `int/s64` maps the uint64 result back exactly
  with `bender_shift_signed64`, not with an out-of-range cast;
- `int/s64` right shifts are arithmetic (explicit sign fill) and `int/u64`
  right shifts are logical;
- only `uintmax_t` values are shifted, always by 0..63.

These parts are unchanged. A count is converted like any other operand of the
receiver's type (`bender_unwrap_s64` or `bender_unwrap_u64`). A number count
must be an integer within plus or minus 2^53; for `int/u64` it must be within
0..2^53, so a negative number count on `int/u64` is an error. A string count
is parsed, and an `int/s64` or `int/u64` count supplies its bit pattern. The
receiver decides the result type. The methods stay variadic and mask every
count. There are no `:r<<`, `:r>>` or `:r>>>` methods, so a number left
operand with an abstract count still raises "could not find method".
`brushift`, `sru` and `sruim` used to dispatch to the same `:>>` method as
`brshift`, so an `int/s64` stayed arithmetic there; they now use `:>>>` (see
the next section). The LVN folder only folds small numeric constants, and the
VM and native executors hand abstract operands to these methods. Generated
callgraph u64 kernels (`tools/callgraph-tier-a.ben`) emit `x << (count & 63)`
and abort on a negative count; for the counts they admit, this agrees with
`int/u64`.

`test/suite-shift-semantics-64.ben` checks every opcode, core function and
method path against expectations generated with big integers, and `make
test-shift-ubsan` runs it under UBSan. `test/fixtures/native-shift-boundary.ben`
sends the same value and count classes through native shift exits.

## Logical right shift on `int/s64` (`:>>>`)

**AI-authored. The user chose Java's `>>>` on `long`.** `brushift`, `sru` and
`sruim` now shift an `int/s64` logically: `(brushift (int/s64 -8) 1)` is
`0x7FFFFFFFFFFFFFFC` (9223372036854775804), not -4. `brshift`, `sr` and
`srim` stay arithmetic.

- The two opcodes dispatch their own method name. `JOP_SHIFT_RIGHT_UNSIGNED`
  and its immediate form pass `>>>` to `_vm_bitop` and `_vm_bitop_immediate`
  in `src/core/vm.c`, together with their own non-number call functions
  (`bender_ushr_binop_call` and `bender_ushr_mcall` in `src/core/vm_ushr.h`,
  where every other user of the macros passes `bender_binop_call` or
  `bender_mcall`). A non-number operand calls `:>>>` on the lhs, then
  `:r>>>` on the count. Number operands are unchanged and still take the
  32-bit `bender_ushr32` path.
- The `int/s64` method `:>>>` is a `SHIFTMETHOD` over `bender_lshr64`
  (`src/core/util.h`). It shifts the uint64 bit pattern right with
  `bender_ushr64`, the count masked to 0..63, and converts back with
  `bender_shift_signed64`. A negative value therefore gives a nonnegative
  result for any count 1..63, and count 0 returns it unchanged. Arity,
  variadic fold, receiver-typed count conversion and result type are the
  same as for `:>>`. The `int/u64` method `:>>>` is its `:>>`, so `int/u64`
  results do not change. Both `:>>>` rows come last in the method tables,
  after `compare`, so other lookups scan no extra entry; method iteration
  gains `:>>>` as its last key.
- **Fallback decision.** User tables written before `:>>>` existed define only
  `:>>` and `:r>>`, so the two `vm_ushr.h` helpers fall back. When looking up
  `:>>>` (or `:r>>>`) on a value finds nothing, on the value or its
  prototypes, they use that same value's `:>>` (or `:r>>`). The order is lhs
  `:>>>`, lhs `:>>`, rhs `:r>>>`, rhs `:r>>`. The fallback lives only at these
  two dispatch sites. An earlier draft wrapped the shared
  `bender_method_lookup` instead, which put a measurable cost on every C-level
  method call. `bender_method_lookup`, `bender_binop_call` and `bender_mcall`
  are therefore unchanged, and a C caller of `bender_mcall(">>>", ...)` gets
  no fallback. The fallback is per receiver, not "try
  `:>>>` on both sides first", for two reasons. First, it keeps the left
  operand's priority, as for every other binary operator. Second, a program
  that never defines `:>>>` makes exactly the method calls it made before.
  A table that defines only `:>>` keeps working through `brushift`. A table
  that defines `:>>>` gets it, and `brshift` never looks at `:>>>`. An
  inherited `:>>>` comes before the table's own `:>>`. Any non-nil `:>>>` is
  the method, even one that is not callable: it is invoked and fails rather
  than falling back. Explicit method calls such as `(:>>> x n)` resolve the
  keyword directly and do not fall back. When no method is found, the error
  names `:>>>` and `:r>>>` (previously `:>>` and `:r>>`).
- Native executors lower `sru` and `sruim` only for number operands. Any other
  operand exits to the original PC before any effect
  (`tools/loop-executor-shift.ben`), and the interpreter then performs the
  dispatch above. `test/fixtures/native-shift-boundary.ben` sends `int/s64`
  and `int/u64` receivers, a table with only `:>>` (the fallback) and a table
  with `:>>>`/`:r>>>` through these exits. `test/suite-native-shifts.sh`
  compares the output with the interpreter byte for byte.
- Callgraph tier A still refuses `sru` and `sruim` on a u64-typed operand
  (`bit-join-reg` and `bit-join-im` in `tools/infer.ben`, and "u64 bitwise
  shape unsupported" in `tools/callgraph-tier-a.ben`), so such code stays on
  the boxed path, where these methods run. Lowering it would be possible,
  because for `int/u64` it equals `sr`. It would also have to reproduce the
  VM's signed reading of the `sruim` count byte and the `int/u64` error for
  negative number counts, so it is left for a separate change.

`test/suite-shift-semantics-64.ben` checks `sru`, `sruim`, `brushift`, the
compiled immediate and `:>>>` against a Python-derived logical column for
every `int/s64` row and count class. It also checks that `int/u64` matches
`:>>`, and covers folds, conversion errors, the fallback order, prototypes
and explicit calls.
