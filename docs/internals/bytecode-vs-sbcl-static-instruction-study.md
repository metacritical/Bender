# Bender bytecode versus SBCL: static instruction study

AI-authored investigation under user direction. This is a **partial static study**, not a count of executed instructions or a performance measurement. It records missing measurements rather than guessing them. The worktree was already substantially dirty; in particular several SBCL translations are untracked. The Bender executor C, the Bender linked images, and the freshly compiled SBCL functions below are separate artifacts, not a single identical build. Therefore cross-column ratios are not an apples-to-apples compiler expansion factor.

## Artifacts and counting rules

* Bender C is the frozen `docs/internals/benchmarks-game-tuple-evidence/generated/<benchmark>/default/native.c` and its `native-executors.txt`. These are byte-identical to the corresponding files under `docs/internals/lang-standing/artifacts/docs/internals/`. The numerical C columns count unique `L<number>:;` opcode-PC labels and textual `NX_TICK();` sites inside `nx_N`, excluding macro definitions. A tick is an emitted instrumentation site, **not** a count of C statements or machine instructions; one bytecode operation can emit a large guarded C region. Conditional compilation, repeated paths, and boundary operations explain differences between labels and ticks.
* Bender bytecode counts where available are from `docs/internals/lang-standing/artifacts/study-images/<benchmark>/best/build.log`, `def ... instrs`. Executor label counts agree with these for the functions with such logs. Each counted bytecode word is 32 bits; some logical instructions consume extra words (for example, LDU), so word counts are not necessarily semantic opcode counts. For fasta, label counts are proxies for indexed bytecode PCs, not independently verified bytecode disassembly; they are marked `~`.
* Linked Bender spans use the frozen `docs/internals/lang-standing/artifacts/study-images/<benchmark>/best/image`, `nm -nm`, from the executor symbol up to the **next text symbol**, excluding that next symbol. They are upper-bound text spans, not proven exact function sizes: alignment, compiler-generated code, literal data, jump tables, or unsymbolized thunks can be included. Dividing byte spans by four gives ARM64 instruction-*slot* capacity, not a verified count of actual instructions. The image is from the later `lang-standing` study; no proof was established that its executor C is identical to the earlier tuple-evidence C. Helpers and callees outside the span are excluded. No image was found for fasta; mandelbrot splits `nx_1` and `nx_1_pc0`, so a single next-symbol span is misleading and omitted.
* SBCL 2.6.10 arm64: load each current `bench/benchmarksgame/sbcl/<benchmark>.lisp` into a fresh `sbcl --noinform --non-interactive`, then `disassemble` each CL-USER function. This is a fresh in-memory compile, not the frozen SBCL FASL from the old timing study. `Size` is SBCL's reported byte extent, including embedded trap operands, alignment and other data. Instruction counts enumerate lines with an eight-hex-digit encoding and an instruction mnemonic, excluding `BYTE`, `WORD`, and `DWORD` pseudo-ops; trap instructions are included. Thus bytes need not equal four times instruction count. SBCL compiler inlining and source representation mean equivalent function boundaries may differ. Output is in `/tmp/bender-static-study/*.txt`, transient rather than a committed artifact.
* Frozen Bender benchmark sources for fannkuch, nbody, binary-trees, spectralnorm and mandelbrot hash-identically to current sources. This is not proof that current dirty compiler/runtime is identical to the compiler used for the frozen binaries. `bench/benchmarksgame/sbcl/{fannkuch,binary-trees,fasta}.lisp` are currently untracked. Source equivalence here means corresponding benchmark algorithm/functions, **not** identical object representation or identical dynamic work. Binary-trees and fasta have non-identical named function boundaries. See the existing `benchmarks-game-sbcl-nine-results.md` for output checks, not as evidence for the present machine-code build.

## Static function inventory

`BC` = 32-bit bytecode words; `C` = PC labels / textual tick sites; `B span` = linked text span bytes / four-byte slots (upper bound, not verified instruction count); `SB` = SBCL instruction lines / reported bytes. A dash means not measured, not zero. SBCL names are prefixed by the benchmark name except `GAME-MAIN`.

| Benchmark, Bender function → SBCL function | BC | C | B span bytes / slots | SB instructions / bytes |
|---|---:|---:|---:|---:|
| fannkuch count-flips → COUNT-FLIPS | 27 | 27 / 26 | 8,820 / 2,205 | 55 / 236 |
| fannkuch fannkuch-core → CORE | 60 | 60 / 59 | 11,956 / 2,989 | 160 / 680 |
| nbody advance → ADVANCE | 89 | 89 / 88 | 39,056 / 9,764 | 559 / 2,236 |
| nbody energy → ENERGY | 52 | 52 / 51 | 23,364 / 5,841 | 396 / 1,584 |
| binary-trees bottom-up-tree → BOTTOM-UP-TREE | 19 | no executor | — | 182 / 728 |
| binary-trees item-check → ITEM-CHECK | 13 | no executor | — | 114 / 456 |
| binary-trees main → GAME-MAIN | 68 | 68 / 67 | 17,620 / 4,405 | 13,535 / 54,152 |
| fasta cumulative → CUMULATIVE | ~13 | 13 / 11 | — | 23 / 92 |
| fasta select-char → SELECT | ~20 | 20 / 18 | — | 81 / 328 |
| fasta emit-repeat → WRITE-REPEAT | ~72 | 72 / 66 | — | 131 / 548 |
| fasta emit-random → WRITE-RANDOM | ~43 | 43 / 41 | — | 141 / 580 |
| spectralnorm Au → AU | 20 | 20 / 19 | 4,424 / 1,106 | 111 / 452 |
| spectralnorm Atu → ATU | 20 | 20 / 19 | 4,424 / 1,106 | 111 / 452 |
| mandelbrot mandel-iter → MANDEL-ITER | 23 | 23 / 22 | split symbol; — | 26 / 104 |

The unusually large SBCL binary-trees `GAME-MAIN` is the actual disassembler-reported function extent for this loaded source and includes compiler-generated material; no inference about steady-state instruction traffic follows from its size. Inlining and recursive compilation can create large asymmetries. The standalone fannkuch `COUNT-FLIPS` is also inlined into SBCL `CORE`, so adding the two sizes double-counts logical implementation alternatives.

## A bounded hot-loop example

Fannkuch prefix reversal in Bender `count-flips`: PC labels **L14–L22 inclusive = 9 bytecode words**, including comparison and back edge; L15 exits to L23, L22 branches back to L14. Its container read/write operations lower to guarded, polymorphic C paths and potential native helpers, not single native instructions. The standalone SBCL `FANNKUCH-COUNT-FLIPS` reversal region is **20 ARM64 instructions / 80 instruction bytes**, from `L3` through `L4` inclusive (relative offsets `0x248..0x294`, inclusive in this run). It includes loop comparison and branch and two bounds-check branches but excludes out-of-line trap blocks. The initial `L4` test may be reached before the first body iteration; this is a static region, not a claim that all 20 execute every iteration. The SBCL core contains an inlined copy: the standalone range is a readable representative, not necessarily the exact inlined range. Other loop bodies were not bounded and counted in this study.

## Boundaries and interpretation

* Fannkuch executor PC16 includes stack-state guards, callable type dispatch, function/C-function/container paths, `bender_native_container_call_fast`, explicit `bender_native_poll` sites, and VM fallback at the original PC. Later array mutations use guarded native put paths. Boxed frame slots (`s[...]`), number tag checks/unwrapping and reboxing remain in the executor. The SBCL standalone loop uses indexed `LDR`/`STR`, fixnum arithmetic and branches to index/overflow traps; it does not call an external helper or allocate in that bounded reversal region. Register/stack behavior outside the region should not be inferred from this example.
* Nbody `advance` and `energy` are much larger executor regions, with calls and guards around container operations, numeric checks and polling. SBCL's typed numerical arrays and floating-point operations provide different lowering opportunities; machine-code size alone cannot quantify bounds-check, spill, allocation or call frequency. The SBCL function disassemblies include prologues, cold/error paths and calls where present.
* Binary-trees recursive construction and checking have no entries in the frozen executor list; interpreting that as zero cost would be wrong. Allocation and recursive helper boundaries are fundamental to the workload. `main` alone excludes helper code on both sides and is especially misleading as a direct ratio.
* Fasta emission includes buffer/output and random-selection boundaries, and the mapped helpers differ by signature and organization. No frozen linked image was established for those executor functions. Reported C labels are not evidence of a native linked instruction count.
* Polls, fallbacks, call sites, bounds checks, boxing, stack spills, and allocation are static possibilities, not counts of how often they occur. No complete per-function spill/poll/call/allocation inventory or machine-code hot-loop map was established. The existing `fannkuch-sbcl-artifact-analysis.md` provides a separate, explicitly dynamic profile; do not mix its event counts with this table.

## Reproduction and audit anchors

For an executor inspect `native-executors.txt`, then isolate `static BenderNativeStep nx_N` through the next file-scope `static` declaration; count regexes `^L[0-9]+:;` and `\\bNX_TICK\\(\\);`. Use the corresponding frozen build log for `instrs`. For a linked span use `nm -nm IMAGE`, choose `_nx_N` and its next `(__TEXT,__text)` symbol, subtract addresses, then independently disassemble and distinguish instructions from embedded data before calling it an instruction count. Use `otool -tvV IMAGE` to inspect linked code. In SBCL, `(load "...lisp")` followed by `(disassemble 'cl-user::FUNCTION)` reproduces the reported function-level view; a fresh process prevents definitions from other benchmarks colliding at `GAME-MAIN`.

SHA-256 anchors, in benchmark order fannkuch, nbody, binary-trees, fasta, spectralnorm, mandelbrot:

* Current SBCL source: `d7228bcf7e1ff82422d1591866694f51daf810076483a0602fd2cc608e9bfdc1`, `c02f01a9b0d84e3594af7755b8d4de7a15c3fca79f12fb7601ff32f724239886`, `48993ceaece1fef088da578771e7641c1368ba00abfbc71122414d2df868af5d`, `9a7ef6523c6203cf14ec5db61dc3391666a76f203489d0532b46740e72f40a5f`, `2d3eb2abcb1f17e48683242278be9492f3f3c85dbecdb174f256f5fe7de067e3`, `2f6bad42eaefb4aa47b2b497dbc8de72cef92f1dd10740f5d277c5373a29d0fb`.
* Frozen linked images (no fasta): `0ee78529247d25cbafeb413abfeacbea91312279113347c2014b2e571f821aa5`, `f518ddb1fb6f1b005e6f7b45fbf33426a56342ed3ed0337621f6384096d42174`, `958f97a39d4f77c72d4e1747202efbda35d85ee121735a75c62a2d495ba65631`, `1a40b870fa4176e9d441743d18ce785734d011147968727692dc8a645560e645`, `00a36cbd3ce21330b4e22c24256e5d9131741664691773535edbc7b2d9947cf6`.

Completing the originally requested full comparison requires matched frozen build provenance, bytecode dumps and loop ranges for the remaining functions, a fasta linked image, exact code/data partitioning of each ARM64 executor, and loop/call/spill annotations in the actual SBCL inlined contexts. Those were not established here.
