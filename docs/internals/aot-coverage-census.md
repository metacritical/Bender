# Phase 3 K1: AOT coverage census

**AI-authored census** for the nine `bench/benchmarksgame` programs, following the user-directed Phase 3 K1 scope. This is an untimed, small-reference-size coverage snapshot, not a performance report. No timing results are included.

## Method and limitations

- Collected profiles from native AOT executables using `BENDER_NATIVE_EXECUTORS=1`, `BENDER_NO_PROFILE=1`, and `--work-profile`; executable build: `./build/bender --aot bench/benchmarksgame/<name>.ben --native --no-auto-pgo -o /tmp/bender-k1-census/<name>`.
- Runtime arguments match the small cases in `docs/internals/benchmarks-game-tuple-evidence/manifest.json`: binary-trees 10, fannkuch 7, fasta 1000, k-nucleotide stdin `expected/input.1000.fa`, mandelbrot 200, nbody 1000, regex-redux stdin same FASTA, revcomp stdin same FASTA, spectralnorm 100. The nine profiles and stdout/stderr are in `/tmp/bender-k1-census/` for this session.
- Hot functions are ranked by the requested proxy `interpreted_dispatches + native_ops`. `native_ops` are executor operation counters; interpreted dispatches count bytecode dispatches. Their sum is a coverage-work proxy, **not time**, and cannot be apportioned to individual blockers without per-PC counts.
- The work-profile reports per-function native entries/ops/exits, not per-function interpreted dispatch counts. Therefore the function names below are hot native functions where available; fully interpreted programs use source-level loop functions as qualitative targets. `top_vm_exits` counts are exits from native executor functions, **not** a per-opcode refusal histogram.
- Census scope is the actual profile-free native AOT image (no PGO-guided leaf selection). PC0, region-proof, and main-region are examined as alternative emitter paths / eligibility checks. The region-proof module is conditional and has no production call site in the emitter path; it is not in this image's selection path. Main-region is opt-in via `BENDER_NATIVE_MAIN_REGION=1` and is likewise not the profile's active path unless enabled.
- No exact per-opcode dynamic share can be recovered from these aggregate reports. The table reports function-level work exposed to a blocker as an upper bound/proxy where evidence permits, and marks unmeasured shares explicitly rather than inventing precision.

## Work-profile census

| Program (small case) | `interpreted_dispatches` | `native_ops` | Sum proxy | Highest observed native-op functions (ops; exits) | Dominant uncovered/hot effect (source/bytecode inspection) |
|---|---:|---:|---:|---|---|
| binary-trees (10) | 2,588,848 | 0 | 2,588,848 | none | recursive allocation and recursive calls in `make-tree`/`check-tree`; no executor selected |
| fannkuch (7) | 20,254 | 1,101,967 | 1,122,221 | `count-flips` 739,198; 5,040 exits; `fannkuch-core` 362,769; 1 exit | repeated array permutation reads/writes plus call/control boundaries in `count-flips` |
| fasta (1000) | 286,046 | 432,369 | 718,415 | `select-char` 252,566; 8,000 exits; `emit-repeat` 90,910; 17,240 exits; `emit-random` 88,733; 1 exit | output/buffer cfun calls and collection/lookup work; selected native loops still exit frequently |
| k-nucleotide (1000 input) | 189 | 136 | 325 | `main` 62; `count-specific` 45; `count-kmers` 18; `extract-three` 11 | tiny reference workload; dynamic table/string/sequence processing in main algorithm |
| mandelbrot (200) | 809,171 | 17,721,946 | 18,531,117 | `mandel-iter` 17,721,946; 40,000 exits | division/output effects around per-pixel loop; main-region is a separate opt-in selector, not enabled for this profile |
| nbody (1000) | 4,071 | 744,592 | 748,663 | `advance` 726,346; 995 exits; `main` 17,053; 0 exits | vector/container access and division in `advance`; repeatedly bounded by VM exits |
| regex-redux (1000 input) | 425 | 197 | 622 | `count-patterns` 111; 1 exit; `main` 86; 4 exits | regex/PEG and string processing are runtime-library effects, not executor-safe scalar loops |
| revcomp (1000 input) | 20,903 | 274,663 | 295,566 | `emit-reverse-complement` 150,512; 3 exits; `main` 122,553; 1 exit | buffer/string output and input/line processing; cfun work remains outside scalar executor |
| spectralnorm (100) | 6,275 | 4,041,485 | 4,047,760 | `Atu` 2,020,072; 20 exits; `Au` 2,020,065; 20 exits | matrix/vector indexed reads and division in hot kernels; selected work remains mostly native already |

## Blocker ranking (qualitative, with measured support)

| Rank | Blocking opcode/effect family | Programs/functions affected | Work-profile evidence / gated share estimate |
|---:|---|---|---|
| 1 | **Indexed collection get/put (`get`, `put`, indexing-call idioms)** | binary-trees recursive tree nodes; fannkuch `count-flips`/`fannkuch-core`; nbody `advance`; spectralnorm `Au`/`Atu`; also fasta/revcomp | This is the broadest common capability blocker in source loops. Exact per-op dynamic share is not present in counters. Existing loop executor does support guarded array/tuple/buffer gets and guarded put fast paths when receiver/index/capacity constraints are met; hence this is not a blanket unsupported-op claim. `native_ops`/exit attribution shows the work around affected loops: fannkuch 1,101,967 native ops (5,041 exits total); nbody 726,346 `advance` ops (995 exits); spectralnorm 4,040,137 `Au`/`Atu` ops (40 exits). These counts indicate remaining boundary exposure, not the number of array opcodes refused. |
| 2 | **Calls to opaque cfuns / library effects** (buffer append/write, regex/PEG, allocation helpers) | binary-trees recursive allocators; fasta `emit-repeat`/`emit-random`; regex-redux `main`; revcomp `emit-reverse-complement`; mandelbrot `main` output | Generic loop call ladder only executes proven calls/fast paths; opaque or effectful cfun calls return to VM at original call PC. Quantified upper workload contexts: fasta `emit-repeat` exits 17,240 times and `emit-random` once; regex-redux has 33 total exits in 197 native ops; revcomp hot function has 3 exits in 150,512 native ops, with the remaining buffer/string work possibly interpreted outside this native function. No per-call target attribution in work profile. |
| 3 | **Division and modulo** (`div`, `divim`, `divf`, `mod`, `rem`) | nbody `advance`; spectralnorm `Au`/`Atu`; mandelbrot iteration/coordinate work | These are explicitly VM boundaries in generic loop executor (`tools/loop-executor.ben:134-148`) and are excluded from the sum-of-squares proof’s supported arithmetic theorem (`tools/native-region-proof.ben` and decoder). nbody shows 995 exits in `advance`; spectralnorm 40 across matrix kernels; mandelbrot has 40,000 exits in `mandel-iter`. These are exit totals, not proof that every exit is division. |
| 4 | **Allocation / string-building / mutation effects** (`mkarr`, `mkbuf`, `mktup`, `mkstr`, `mkstu`, `mktab`, `mkbtp`, `put`) | binary-trees `make-tree`; fasta output routines; regex-redux text/input preparation; revcomp output | Generic executor allows these words as descriptors but emits VM boundaries for allocations and mutation not proven to fit nonallocating fast paths. Binary-trees has 2,588,848 interpreted dispatches and zero native ops, consistent with recursive allocation/call-heavy shape; no exact opcode or per-function counter is available to calculate gated fraction. |
| 5 | **Unsupported CFG, effects, and proof shape** (calls/effects, multiple/uncontrolled backedges, non-theorem loops, bounds/alias failures) | binary-trees recursion/recursive control; all loops not matching the generic executor or the narrow post-update sum-of-squares region theorem; `mandel-iter`/main-region cases | PC0 rejects any opcode outside its bounded scalar allowlist and requires a backward `jmp`; region proof requires one simple backedge, exact counter shape and the post-update sum-of-squares theorem; main-region recognizes a structural single-loop/call opportunity. Their static refusal conditions are not dynamically counted per opcode. Binary-trees has no native executor in this run; its entire 2,588,848 dispatch proxy remains interpreted. |

**Interpretation:** ranks 1–5 are an engineering prioritization, not measured causal percentages. The dominant tractable work is guarded indexed collection operations and effectful call boundaries. A meaningful share-of-time ranking requires per-PC retirement and boundary-reason telemetry or a controlled capability experiment; aggregate work-profile counters alone cannot identify which opcode caused each exit or estimate wall time. In particular, do not infer that all of a named function's ops are blocked: these function totals include operations already executed natively.

## Emitter refusal / eligibility matrix

### PC0 scalar entry (`tools/native-pc0-entry.ben`)

`eligible?` rejects specialized bodies, bytecode over 128 instructions, more than 32 slots, or any non-allowlisted canonical opcode. Allowlist: scalar loads/moves, simple arithmetic/comparisons, branches, bitwise ops and signed shifts. Consequently calls and call-superinstructions, container get/put, iteration, allocation, division/modulo, string operations, and effects all reject PC0 entry. It requires at least one backward `jmp`. It is attempted only after the generic executor's exact implementation is emitted, so PC0 refusal does not itself mean no generic executor.

### Conditional region proof (`tools/native-region-proof.ben`)

The current `prove` analyzes bytecode identity and a narrow single-backedge loop with an exact unit counter plus a mechanically recognizable post-update sum-of-squares comparison. It refuses malformed identity/words, unsupported decoder operations/effects, argument/metadata/size limits, multiple/backedge shape failures, unsupported counter/CFG, aliasing, uninitialized carried values, unguarded comparison/bounds, and failure of invariant closure. Theorem-recognizer refusal names include `:unsupported-loop-invariant`, `:unsupported-counter-invariant`, `:norm-square-alias`, `:norm-component-written`, `:norm-square-written`, `:norm-sum-written`, `:post-update-required`, `:norm-edge-dominance`, `:norm-threshold`, `:invariant-slot-alias`, `:uninitialized-carried`, `:unguarded-loop-bound`, and `:invariant-not-closed`. The proof module has no production call site in this snapshot’s ordinary profile-free executor emission path; do not report its conditional refusal as an observed runtime exit.

### Generic loop executor (`tools/loop-executor.ben`)

Base eligibility admits a defined but bounded opcode language. Explicit boundaries include tail calls, writes, allocations (`mkarr`, `mkbuf`, `mktup`, `mkstr`, `mkstu`, `mktab`, `mkbtp`), and divide/modulo operations. `call`, pushes, scratch tuples, iteration, length, and supported call superinstructions have fast-path emitters, otherwise they exit at the original PC before effects. Array/tuple/buffer reads, `in`, and selected writes have guarded paths; failing preconditions fall back. Cfun/library calls only take native paths when proven/handled by a specific alias/helper; unknown or effectful callees go to VM. Unsigned shifts are excluded by the generic bitwise allowlist. Main-region selection is checked first and has a separate structural eligibility path.

### Known-call ladder (`tools/loop-executor-call.ben`, runtime `src/core/native_known_call.c`)

Only known/proven call sites with compatible live callee identity, descriptor, arity, registry uniqueness, and epoch checks can continue natively. Captured calls in the main-region route additionally need runtime opt-in, descriptor capture mask, call-site mask bit, region eligibility and the required proven argument count. Unknown C functions, mismatch, unsupported arity, stale/ambiguous identity, runtime opt-out, or failed native attachment refuse continuation and resume in VM. This is a call-site continuation optimization; it does not make arbitrary calls or cfun effects native.

### Main-region selector (`tools/native-main-region.ben`)

Opt-in only. Requires a suitable inner backward-loop interval containing a plain call and a structurally supported `PUSH2` plus adjacent pure callee load; rejects malformed arguments/defs and side entries. In-region divisions and effectful boundaries remain VM-owned. The selector permits the reviewed `slim` immediate-1 case only under an int32-domain guard, routes other shifts to VM boundary, and emits the immediate-OR path. It is a structural opportunity selector, not a proof that all work is resident or that division/cfun operations execute natively. It must not be conflated with the active default profile.

## Per-program hot-function detail

- **binary-trees:** No executor selected; all 2,588,848 dispatches remain interpreted. `make-tree` recursively allocates pair/tuple-like nodes and calls itself; `check-tree` recursively traverses. Allocation and recursive calls defeat PC0 and the scalar region theorem. Generic executor descriptors may represent allocation/calls only as boundaries; recursive allocation means no profitable long native run is evidenced here.
- **fannkuch:** `count-flips` (739,198 native ops; 5,040 exits) and `fannkuch-core` (362,769; 1 exit). Array index reads/writes dominate algorithm structure; the generic executor already has guarded container reads/writes, so remaining exits require opcode-level logging to attribute. Calls/loop transitions are potential boundaries. Do not claim arrays are universally unsupported.
- **fasta:** `select-char` (252,566 ops; 8,000 exits), `emit-repeat` (90,910; 17,240 exits), `emit-random` (88,733; 1 exit). `emit-repeat` repeatedly writes output through buffer/library calls, making effectful cfun call/append path the best-supported blocker candidate. `select-char` is mostly native but its 8,000 exits suggest per-character call or branch boundaries. `emit-random` has a long native region with essentially no exits.
- **k-nucleotide:** Low small-input proxy: 189 interpreted dispatches, 136 native ops. Hot native entries are `main` (62), `count-specific` (45), `count-kmers` (18), `extract-three` (11). Maps/tables, string/sequence generation and library calls are semantic effects, but sample too small to prioritize by count.
- **mandelbrot:** `mandel-iter` executes 17,721,946 native ops and exits 40,000 times; ordinary loop executor is selected. Its repeated division / boundary operation is the likely exit source, but current profile does not encode exit PC. The separate main-region selector can target a boxed main/callee loop, but is opt-in and not active in this run. It preserves VM-owned divisions, append and call effects.
- **nbody:** `advance` accounts for 726,346 native ops and 995 exits; `main` 17,053 ops and no exits. Vector/component reads and writes, nested pair loops and division are relevant candidate blockers. Collection fast paths already apply in some shapes; per-PC reasons needed to determine whether division or access dominates the 995 exits.
- **regex-redux:** Only 622 total work proxy. `count-patterns` has 111 native ops; main 86; 33 exits total. PEG/regex matching, string transforms and input/output are C/library effects not covered by scalar loop proofs. Too little work to rank by sampled counts.
- **revcomp:** `emit-reverse-complement` has 150,512 native ops and 3 exits; `main` 122,553 and 1 exit. This is already largely native at the loop-executor level. Byte/string manipulation and buffer append effects are potential boundaries, but only four exits are observed across these hot functions.
- **spectralnorm:** `Au` 2,020,065 ops and `Atu` 2,020,072 ops; each has 20 exits. Main has 1,348 ops and no exits. Matrix/vector indexing is already partly handled natively; division and operation boundaries likely account for residual exits. Its high native op count means raw work proxy is not a statement of remaining blocked time.

## Top five blockers (K2 candidates; not a plan approval)

1. Guarded indexed collection get/put with stronger reusable evidence and per-site diagnostics, prioritizing array/vector kernels in nbody and spectralnorm plus fannkuch.
2. General native calls for safe C helper calls with VM-equivalent poll/error/GC/frame publication contracts; likely relevant to fasta, revcomp, regex-redux, and binary-trees allocation/call paths.
3. Native division with finite/number guard and strict IEEE fallback, targeting Mandelbrot, nbody and spectralnorm.
4. Allocation-aware boundaries or bulk buffer/string operations with GC and effect semantics preserved, especially fasta/revcomp/binary-trees.
5. A per-PC refusal/retirement census before generalizing theorem/CFG acceptance; current aggregate reports cannot rank blocker shares or provide honest per-program percentages.

## Evidence, commands, and quiet-host handoff

- Work profiles: `/tmp/bender-k1-census/{binary-trees,fannkuch,fasta,k-nucleotide,mandelbrot,nbody,regex-redux,revcomp,spectralnorm}.json`.
- Build logs and raw stdout/stderr: corresponding `.build.log`, `.stdout`, `.stderr` files in the same scratch directory.
- Each AOT binary was built with `BENDER_NATIVE_EXECUTORS=1` and `--native --no-auto-pgo`; each profile invocation used `BENDER_NO_PROFILE=1`, `BENDER_NATIVE_EXECUTORS=1`, and `--work-profile <path>`.
- Runs completed. No benchmark, timing, or further build/run is required for this census. The host can now be left quiet for timing work.
