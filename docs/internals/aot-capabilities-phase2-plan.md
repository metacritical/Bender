# AOT capabilities phase 2: finish, rebenchmark, assess virtual-ops alignment

Continues docs/internals/aot-general-capabilities-plan.md. All work opt-in, fail-closed, resumable-frame/GC/interrupt/strict-FP preserving, independently reviewed, measured against matched control and inline SBCL. No default changes, no pushes.

## Track A (parallel): 2e — bounded-accumulation induction rule
A1. Design: second theorem rule in tools/native-region-loop.ben for loops whose carried slot is updated by `acc = acc + f(...)` with f provably bounded per iteration and iteration count bounded by the counter rule, so acc stays finite within [-N*B, N*B]. Mechanically checked preconditions; same refusal discipline as the orbit rule. Target real workload: test/fixtures/native-scalar-loop.ben branch-weighted reduction (already PC0-eligible, call-free).
A2. Implement + tests: branch-weighted certifies; a loop with unbounded f refuses; adversarial mutations; IEEE boundary cases for accumulation (overflow margin). Luna/Opus soundness review.
A3. Emitter: no change expected (certificate-driven). Differential matrix on branch-weighted resident vs generic, 5 configs, golden 492, full native.
A4. Terra: branch-weighted resident vs control paired measurement.

## Track B (parallel): 1g — effectful caller eligibility (Mandelbrot main)
B1. Read-only inventory (Sol): what exactly in bench/benchmarksgame/mandelbrot.ben main blocks PC0 eligibility — list every opcode/effect (vararg entry, buffer/new, buffer/push-byte, string ops, file/write, the captured-closure call). Rank by which would need a new proof vs. which can be handled by region-splitting: compile the inner pixel loop (x loop with mandel-iter call + bit packing) as an eligible region with the buffer/push-byte and outer y loop staying interpreted.
B2. Design (Sol, strong): minimal extension so the inner x-loop region is eligible — likely requires (a) known-call with captured callee (lift vm.c:650 under the reviewed closure-frame contract from aot-known-call-design.md §6), (b) buffer/push-byte as an admitted effect with its existing fast-put commit semantics (NX_BUFFER_PUT already exists in loop-executor). Explicit no-go list. Luna review against GC/effect ordering.
B3. Implement opt-in, differential tests (interrupt at every poll with the captured callee frame parked, GC during push, buffer realloc, capture mutation), golden 492, full native.
B4. Terra: full Mandelbrot PBM paired vs current best (proof-resident ~652 ms) and inline SBCL (213 ms); report ms recovered and fraction of gap closed.

## Track C: final rebenchmark (after A and B)
C1. Freeze best-of-all-opt-ins build + control; rerun the nine Benchmarks Game programs at repository sizes with the existing compare harness (bench/benchmarksgame/compare-tuples.py pattern), plus Mandelbrot vs inline SBCL and the three cross-language references (C/Rust/SBCL) from mandel-crosslang. Report per-program ratios, activation evidence per opt-in, and honest coverage (which programs get which capability).

## Track D (read-only, parallel): virtual-ops design assessment
D1. Luna: compare the discussion's register-VM/typed-opcode/resident-register design points against what the repo actually does today: bytecode format (bytecode-compat.ben, vm.c opcode layout, operand widths), typed arithmetic variants (addim/subim/mulim vs LuaJIT ADDVV/ADDVN), :hint → slot-type flow (tools/infer.ben, bytecode-types.ben, native-scalar-loop hints), and whether "resident registers" in the certified emitter are genuinely in FP registers across the backedge (linked asm evidence from mandel-residency-cohort/verification.md). Produce docs/internals/virtual-ops-alignment.md: followed / partially / not followed, with file:line, and what the 7-bit-register idea would cost. No code.