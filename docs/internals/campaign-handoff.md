# Bender performance and runtime campaign — cross-session handoff

Historical record. Branch state, commands and proposed work below apply to the recorded revisions. See the [architecture](../architecture.md) and [build guide](../building.md) for current behavior.

**AI-authored handoff of agent work under user direction.** Existing project and third-party authorship is unchanged. This handoff is intended for the next agent in the same workspace. It reports evidence, not a release or an authorization to change scope. The user asked to start in a new session; this session did not start it automatically.

## Read first: status and requested next action

**Latest user direction: prioritize adding and enabling the desktop JIT.**
The [live command and its checks](../../tools/desktop-jit/README.md) cover
closed arithmetic leaves and bounded scalar reductions with normal AOT/VM builds unaffected. Keep benchmark
results, native execution and unsupported workloads explicit. The lazy tensor
and wider optimization work is parked.

The preceding direction was to run all eight microbenchmarks against Julia, check the
million-fiber wave, and merge benchmark-proven improvements frequently into
local `master`. The [suite panel](../../bench/micro/matrix-index/suite-results.md)
records the merged hex-reader improvement (`3b496974b`), the opt-in matrix
experiments, and their residual regression. Matrix statistics is the largest
remaining absolute gap. The [wave witnesses](../../bench/micro/trampoline-wave-screen/README.md)
found zero uncontested quantum requeues in either the fiber or proc chain.
Printing was measured as part of the suite; its optimization track remains parked.

For pi, the [closed-fixture renewal
prototype](../../bench/micro/pi-sum/quiet-renewal.md) eliminates 98.35% of physical host
returns while retaining every logical poll and VM re-entry. The remaining
VM re-entry cost is the next pi-specific question.

For the original desktop JIT milestone sequence, see J3.1 in
the [reviewed execution plan](desktop-jit-execution-plan.md#first-patch-an-offline-adapter-not-a-loader):
one structured executor unit from the shared emitter, verified offline against
actual AOT output. Sol High review supports this first patch; live attachment
has separate ownership and correctness gates. The AOT and frozen CLBG
campaigns below retain their existing evidence and measurement rules.

- **63/63 canonical CLBG published-size exact-output checks passed**, plus two optional N-body rows. Nine workloads have frozen SBCL disassembly and Bender bytecode/linked native evidence. **No guarded published-size baseline or scratch candidate panel completed.** Exact output, static code, work counts and native registration are not speed parity.
- The last automatic goal reached **80/80**. `get_goal` returned phase `blocked`, reason `round-limit`, revision 18, activation `disarmed`, id `goal-6fb575b4-2e6d-4b99-8f0d-e9e87c340220`. It was **not completed**. The next session should use its own goal state and direct user authorization, not assume this session's goal or agent addresses transfer.
- **Use a genuinely quiet measurement window, not another series of noisy retries.** First actual deliverable: one complete five-arm Spectralnorm N=5500 pilot. If no quiet window is available, report it and do nonmeasurement work or separately qualify another host. Do not stop unrelated apps or services without permission. Do not use `--skip-quiet-check` for a qualification or pick lucky blocks after veto.
- Next after a complete baseline: independent per-arm gap interpretation; a **separate** baseline/candidate Spectralnorm measurement if justified; N-body 50M and Fannkuch 12 canonical pilots; then complete the other six workload panels. Do not take pilot/diagnostic wins as a reason to flip defaults. Real production call attribution remains unfinished.
- **Scoped publication:** the user subsequently authorized pushing the compiler
  changes and benchmarks. `origin/perf/desktop-jit-benchmarks` was created
  from `origin/master` (`a55ec4f55`) to publish that work without the unrelated
  history in `9998ca7af`; no force push or remote-master update. Keep future
  publications scoped. Preserve the five stashes and the historical task export.

### Paste into the new session

> Read `docs/internals/campaign-handoff.md` and `docs/internals/campaign-handoff-todo.json` in `/Users/pankajdoharey/Development/Projects/janet`. Verify live status and treat the current shared worktree as mixed ownership. Follow the latest user priority. The separate Spectralnorm five-arm pilot still requires a qualified quiet window. Do not publish unrelated history, rewrite history, flip defaults, change ABI, or reopen stopped typed execution or P1 without the required user decision. Report exactness, diagnostic timing, and qualified timing separately.

## Live gate checklist

AI-authored progress notes. The exported 105-node task tree remains the historical snapshot.

- [x] Revalidate the 63 retained canonical published-size outputs, the nine static inventories, and the frozen Spectralnorm inputs and SBCL launch chain.
- [ ] Complete and independently audit the frozen five-arm Spectralnorm N=5500 timing pilot. On Dec 1 the initial preflight vetoed at 104.3% background CPU. A later attempt passed all four samples but was vetoed during warm-up after two exact SBCL outputs: Blueant reached 123.6% and a Brave renderer reached 85.4%. Zero scored blocks; no ratios. Receipts: `spectralnorm-handoff.mWp6vWL5/preflight/session.json` and `spectralnorm-pilot.Upk4QEOU/run/session.json` in the local OpenCode scratch directory.
  - The next user-reserved attempt passed all four preflight samples and verified three warm-up outputs (`sbcl-best`, `sbcl`, and `native`). A Brave renderer reached 85.5% CPU during warm-up, over the strict 80% limit. Zero scored blocks; no ratios. Receipt: `spectralnorm-reserved.R1ztWDRR/run/session.json`, panel SHA-256 `7b620b48faaec2ee26b993bf67648692dede78ec69d634865ee5639d1b9f22ed`.
- [x] Recheck the scratch Spectralnorm candidate, generated C, and two-arm runner against the handoff hashes.
- [ ] Compare the baseline and scratch Spectralnorm candidate in a separate guarded panel, after interpreting a complete baseline.
- [ ] Run the guarded N-body 50M and Fannkuch N=12 pilots, then the other six published-size panels.
- [x] Verify Julia Spectralnorm output at N=100 and N=5500. Both were byte-exact against the frozen references; no timing taken. Receipt: `spectralnorm-handoff.mWp6vWL5/julia-exactness/receipt.json`.
- [x] Complete Julia correctness for all nine workloads. Julia 1.13.4 matched **18/18** frozen outputs (9 small, 9 published), including the large FASTA outputs and stdin cases. This is separate from the canonical 63 rows and the five-arm timing pilot. No timings taken. Local scratch receipt: `julia-clbg-exact.Z4Ab3Egw/receipt.json`, SHA-256 `960270dc3295a6ec3c80b7409be20dc4db62f8bcc95988c09ceb21dc55ead5f4`.
- [x] Under subsequent user direction, checkpoint the inherited work locally: scalar strips `4cf33e169`, typed-vector WIP `2f3e78b94`, campaign records and unchanged 105-node export `adaf7bb82`. The `.local-evidence/` archive remains local.
- [x] Run all eight vendored Julia microbenchmarks in Julia, SBCL, Node and Bender VM. For the first targeted workload, run a matched four-language pi-sum panel, profile the kernels, and verify exact results and Bender's interrupt behavior. See [pi-sum measurements and profiles](../../bench/micro/pi-sum/README.md).
- [x] Verify the rebuilt runtime after `8d165632a` (last native iteration before a due poll) and `ce3cfd6ca` (empty timer queue). Full executor-enabled `make test` and scalar replay passed. The six-block follow-up had 126 exact timed results; warm medians were 8.95 ms Bender native vs 4.33 ms Julia. The incremental timer effect in that panel was inconclusive.
- [ ] Reach Julia's warm `iteration_pi_sum` time with Bender's normal scheduling alongside the other microbenchmark work.
- [x] Compare a single suite-trained Clang-PGO interpreter against the standard interpreter and Julia across **all eight** vendored microbenchmarks. Twelve balanced blocks, identical VM return values and print bytes; gains and regressions are reported [per workload](../../bench/micro/vm-pgo/README.md). No default change.
- [x] Run Julia, VM, plain AOT, native AOT and native AOT with opt-in scalar strips on all eight. [Per-workload gaps, correctness checks, work profile and AOT priorities](../../bench/micro/aot/README.md). The Bender BLAS binding now resolves at image startup. Every Bender mode matched eight reference values and all print bytes. Pi sum remains first; the other seven have diagnostic baselines, not qualified parity.
- [x] Profile VM resume, native re-entry and interrupt return on pi sum (`a711039ad`). Reuse the immutable opcode scan on re-entry while rechecking live words, constants and closure bounds. The final matched panel was 9.214 ms Bender vs 9.612 ms previous and 4.520 ms Julia; a separately measured first version regressed matrix multiply, fixed by keeping TLS lookup out of ordinary native dispatch. [Suite regression panel, peer check and next pi-sum target](../../bench/micro/pi-sum/README.md#native-re-entry-reuse-only-the-immutable-opcode-check).
- [x] On the retained `81123a4f5` runtime, [separate scheduler handoff and stack-switch costs](../../bench/micro/pi-sum/README.md#where-the-handoff-time-goes). The scratch grouping of scheduler TLS fields reduced five address lookups to one. Its pi-sum gain was inconclusive and matrix multiply slowed in the suite panel; the grouping was not adopted.
- [x] Exercise explicit native AOT PGO on matched pi sum. Training and replay succeeded; [the trained and untrained emitters produced identical executor C](../../bench/micro/pi-sum/README.md#does-benders-native-aot-pgo-help-pi-sum) and essentially the same warm time. This is separate from the earlier eight-workload Clang-PGO interpreter study.
- [x] [Carry scalar locals and the poll view across adjacent AOT strips](../../bench/micro/pi-sum/README.md#carry-values-between-consecutive-scalar-strips). Normal 200-credit kernel: 8.819 ms vs 9.218 previous, Julia 4.586 ms. All 350 answers and the eight-workload exact-output panel passed. Pi sum still takes 1.93× Julia's warm time; keep it first.
- [x] [Prototype bounded scheduler-frame reuse](../../bench/micro/pi-sum/scheduler-driver.md) for uncontested quantum yields. Final scratch AOT: 7.854 ms vs 8.227 previous and 4.354 Julia, normal fairness and byte-identical state across 201,025 pi interrupts. Parsing (+4.3%) and printing (+2.1%) regressed in the rebuilt full-suite panel. Keep the standard runtime; the prototype is available for attribution, not enabled in production.
- [x] [Separate the rebuild penalty and test existing-section placement](../../bench/micro/pi-sum/scheduler-driver.md#keep-the-existing-mach-o-sections). Printing remained slower in the new-section binary even with reuse off. The no-new-section build preserved pi's gain (7.948 vs 8.230 ms, Julia 4.407 ms) and showed no resolved slowdown on the eight-workload panel. State and service checks passed. Retain for opt-in build integration; not the standard runtime.
- [x] [Integrate root turn reuse behind a build option and a runtime opt-in](../../bench/micro/pi-sum/scheduler-driver.md#integrated-opt-in). Actual linked archives improved full-suite pi in 8/8 pairs. Keep the standard scheduler as the initial JIT control so the two effects are measurable independently.

## Workspace and preservation

- `master` HEAD `ac3ab662e20bdad6293a124cb4cca91ae44a8563`; local `origin/master...HEAD` was `0 35` at handoff; no fetch asserted, nothing staged. Re-read `git status --short` and `git diff --cached --quiet` before edits. This handoff adds only documentation and the todo export.
- Tracked uncommitted normalization candidate: `tools/native-tvec-resident.ben`, `test/fixtures/native-tvec-region-quantum.ben`, `test/native-tvec-region-quantum.c`, `test/suite-native-tvec-resident.sh`, `test/suite-native-tvec-strips.sh`. The isolated qualification patch SHA-256 is `a16ea7daefbe6e875f2d51ed72b03dc1c361c37626559c54ee6ee66dc8f427d6`, `/private/tmp/tvec-inline-qualify.c0pzFz/breadth-integrated.patch`. Do not conflate results on that patch with the combined dirty worktree.
- Separate scalar-strip WIP: modified `Makefile`, `tools/loop-executor.ben`, `tools/native-tvec-loop.ben`, `docs/internals/native-loop-executors.md`; untracked `tools/native-scalar-strip.ben`, `test/fixtures/native-scalar-strip.ben`, `test/native-scalar-strip.c`, `test/suite-native-scalar-strip.sh`. Other modified docs: `sbcl-parity-baseline.md`, `tvec-native-region-c3.md`. Untracked evidence was not committed: `docs/internals/sbcl-parity-support-inventory.json`, the original handoff task brief (now in Git history), the seven `tools/bender-codegen` entry points below, `.local-evidence/`, and this handoff/todo snapshot. Don't clean them.
- Most raw evidence resides in `/private/tmp` on Darwin ARM64. **Not a portable archive.** `.local-evidence/sbcl-parity-static-r77.zip` (SHA `9d5f67c7dcc770dc4dd80e5cf57cb729dff5c0eeb60cd21504ec1f46b375beda`) preserves 27 pinned static files; `.local-evidence/spectralnorm-veto-census-r80.json` (SHA `dd29f5de8cdc1404cf2eeda5b7f70a4d1cb61b1328bf70f15509509f46cc6d26`) preserves 26 veto summaries. Neither contains a benchmark result or launchable artifacts. Keep the archive local and unstaged.
- Saved stashes at handoff: `c3-v2-check`, `g2-wip`, `s5-wip-backup`, `g2-wip-backup`, and `ttfx-mixed-regions` at `14b66fb3`. Don't pop or apply these as part of resuming.
- Follow `AGENTS.md`: English, AI-authored artifact labels, cheapest safe non-Fable agent route per repository/user policy, strong independent reviews for VM/GC/native semantics, source target ≤500 lines/ceiling 1,000, don't grow oversized files. Wire modules through Make, Meson, and amalgamation as applicable. Provider failures have included missing `OPENGATEWAY_API_KEY`, unsupported `gpt-5.4-mini`, timeout and risk rejection; do not bypass rejection or revive superseded agents. Use completion notices or one bounded wait rather than busy-polling.

## Goal, benchmark set, and actual results

The first milestone is **each** of Bender VM, plain AOT, and native AOT at least as fast as **both** SBCL as-shipped and best on comparable workloads at published CLBG performance sizes, with exact output. C/Rust are ultimate throughput anchors. The separate real-application `ttfx` roadmap asks for ≥1.10× Rust **and** Node speed on each comparable benchmark (equal work elapsed ratio ≤0.9091). `ttfx` is also the application's name, not proof that its end-to-end dumps measure only time to first frame. Neither goal is met.

| Workload | Small | Historic repo diagnostic `perf` | Published CLBG gate | Algorithm and useful distinctions |
|---|---:|---:|---:|---|
| FASTA | 1000 | 700k | 25M | Repeat ALU sequence, then two weighted pseudorandom alphabets using the same LCG; best SBCL bounds seed/next (`0..139967`), yielding `UMULH/MSUB` instead of shipped `FLOOR` fallback. SBCL buffers entire output; Bender uses repeat slabs and chunks. Round 65 replay: all 7 exact, 254,166,745 bytes; pre/post artifact/source checks establish replay provenance only. |
| Binary Trees | 10 | 16 | 21 | Recursive full trees allocated per node, leaf included; checks recursively sum nodes. Bender two-slot arrays vs SBCL cons cells. Shipped recursive inlining bloats builder/checker/main to 10800/8608/52932 bytes; best uses ftypes 240/220/1176. Bender linked executor `main` only, small census N=10. Coallocation proposal rejected. |
| Mandelbrot | 200 | 1600 | 16000 | Escape-time complex recurrence, pack bits into binary PBM P4. Keep operation order/strict FP; standalone SBCL `mandel-iter` FP words identical (11), no fused opcode in inspected listings. Main 1984/1160 bytes shipped/best. Target oracle local C/Rust consensus, not upstream N=200. Unmodified source fails width 9 (`buffer/new` noninteger size); scratch integer row-byte fix exact across 8 widths, not applied. |
| Reverse Complement | FASTA 1000 | FASTA 400k | FASTA 25M | Parse FASTA records, reverse/map IUPAC complements, wrap sequence output. Shipped SBCL character streams safety 3; best binary chunks/lookup safety 0; Bender whole bytes and distinct header/allocation handling. Three linked executors; N=1000 activation witness only. |
| K-nucleotide | FASTA 1000 | FASTA 400k | FASTA 25M | Read record THREE, slide k-mers, count frequencies/queries via hash table. SBCL shipped char `SUBSEQ`/`equal`; best byte `SUBSEQ` lowered to `UB8-BASH-COPY`/`equalp`; Bender string/built-in table. All still construct/copy keys. Four linked executors. Shipped OOM at 2048 MiB in `KN-EXTRACT-THREE`; both exact at matched 4096 MiB. Investigate best port's historical slowdown separately. |
| Regex-redux | FASTA 1000 | FASTA 400k | FASTA 5M | Strip headers/newlines, count nine patterns, apply serial replacements and print lengths. Bender PEG `find-all` overlaps starts; SBCL fixed matchers consume matches. Parity of all nine counts on frozen stream is not general matcher equivalence. Replacements serial/nonoverlap; C/Rust consensus independently matched Python byte-regex. Native `count-patterns`/`main`, not PEG engine. |
| N-body | 1000 | 5M | 50M | Five bodies, pairwise gravitational velocity updates and position advance, energy before/after; exact `sqrt` and no contraction. Same schedule, boxed general SBCL vs specialized f64 (advance 2236/496 bytes, `FSQRT`/`FDIV` best); five canonical native executors, no continuations. Two optional tvec bounds rows are separate. |
| Spectralnorm | 100 | 5500 | 5500 | Implicit matrix element `1/(((i+j)(i+j+1))/2+i+1)`, repeated `A`/transpose products and final norm. SBCL shipped boxes/uses denominator call; best inline/unboxed and `FDIV`, different safety. Bender separate pure `A` kernel plus 3 frame executors (`Au`, `Atu`, `main`). `1.274224153\n` exact. |
| Fannkuch-redux | 7 | 10 | 12 | Permutation rotation/enumeration, prefix flips until first element is canonical, alternating checksum and max. Best/shipped SBCL FASLs differ but 3 listings byte-identical; 660-byte core, inlined flip helper. Two native executors; exact census only N=7. PC20 continuation stays closed. |

These AI-authored benchmark/port implementations are not claims of equivalence to every external CLBG submission. Benchmark files and fairness matrix: [bench README](../../bench/benchmarksgame/README.md), [port inventory](../../bench/benchmarksgame/ports/README.md). Upstream output where available, frozen corpus or documented independent consensus otherwise. The `expected/perf/` name means **repo diagnostic sizes** unless the published-size manifest says otherwise. Only Spectralnorm shares the historical and published sizes; even there old timing is unqualified.

### Historical Bender / SBCL / C / Rust / Node results

Below are **diagnostic** results from the exact-output, loaded-host Nov 28 `b08173f0a` seven-arm refresh (`bender-plain`, `bender-native`, shipped/best SBCL, C, Rust, Node). Ratios smaller is faster and the best Bender mode is chosen per row; this does not satisfy an all-modes requirement. All 108 attempts including retries and warm-ups flagged; median ratios are descriptive, not proof of a speed change. The history also contains Nov 25 `d3ad955ad` and Nov 28 `7b2708b18`.

| Workload | Best Bender arm | / SBCL-best | / C | / Rust |
|---|---|---:|---:|---:|
| FASTA | plain | 10.78 | 14.40 | 14.41 |
| Binary Trees | plain | 16.41 | 8.06 | 7.05 |
| Mandelbrot | native | 4.70 | 6.29 | 5.66 |
| Reverse Complement | plain | 3.96 | 2.12 | 23.99 |
| K-nucleotide | plain | 1.01 | 10.37 | 9.11 |
| Regex-redux | native | 1.77 | 0.80 | 3.60 |
| N-body | native | 39.28 | 48.52 | 55.21 |
| Spectralnorm | native | 15.60 | 21.39 | 20.88 |
| Fannkuch-redux | native | 14.23 | 19.14 | 18.41 |

- [Cross-language history](cross-language-history.md) is the numeric index. [Nov 25 report](cross-language-results-2026-11-25.md) has full per-language results; busy host and mid-run Node/LuaJIT/Ruby upgrades, so some replacement rows are **unpaired medians**. [Nov 28 original refresh](cross-language-results-2026-11-28.md) shows diagnostic Mandelbrot native `/SBCL-best` 9.28→3.93, N-body 40.95→37.32, Spectralnorm 19.19→15.53; no causal promotion from this comparison. [Later Nov 28 refresh](cross-language-results-2026-11-28-b08173f0a.md) has the values above. Geomean `/SBCL-best` 7.65→6.58→7.19, `/C` 8.99→7.73→8.59; don't treat sessions as paired.
- The [SBCL baseline ledger](sbcl-parity-baseline.md#median-wall-times) contains all **54 historical wall medians**, the separate kernel medians, six per-workload paired wall ratios and bootstrap intervals. Examples: native `/SBCL-best` N-body 37.21 [36.73–39.28], Spectralnorm 15.53 [15.44–15.68], Binary Trees 39.74 [39.42–41.22]. Diagnostic regex-redux native `/shipped` 0.61 while `/best` 1.75. K-nucleotide shipped could beat best; plain `/best` 1.05 [0.98–1.08] is not proof of equivalence. Ratios to in-process kernels are descriptive, not valid wall-to-wall parity tests.
- [Language standing study](lang-standing/report.md) common five (Mandelbrot 1600, N-body 5M, Spectralnorm 2000, Fannkuch 10, Binary Trees 16), exact-output fresh-process five paired blocks, **interactive/nonquiet**. Runtime/Bender-best geometric ratios: Bun .092, Deno .094, LuaJIT .130, Node .163, Chez .194, Bender default 1.082, Ruby YJIT 1.159, Lua 1.339, Python 2.308, Ruby 2.736. Close results not rankable; SBCL had 3 rows, C/Rust 1 pinned row (Mandelbrot), excluded from aggregate. Historical Bender binaries missing/rebuild differs; [interpretation](lang-standing/explanation.md) is descriptive, not a frozen comparator. Don't splice this data into the Nov 25/28 or published-size cohorts.

### Julia: built, tested for output, not compared to Bender in a qualified run

AI-authored nine ports `bench/benchmarksgame/ports/julia/`, same workload algorithms, `julia-timed-main.jl` and comparison runner integration landed `27f6ac99d`. Homebrew Julia 1.13.4 on Darwin ARM64, `-t 1 --startup-file=no`, no custom sysimage. `julia` whole process includes startup and JIT; `julia-warm` first discarded call then reopened input and timed second invocation (first JIT excluded); its runner also records the surrounding **two-call process wall**, which is not the warm kernel column. Compare Julia cold to whole-process Bender/C/Rust/Node, and report warm in-process separately from process wall (only compare to a documented equivalent kernel boundary).

**Genuine retained smoke found during handoff:** `/private/tmp/julia-smoke-20261130/{manifest.json,results.json}`, manifest revision `d02796be0a3eea96bec2f8077a47c1dbecadd348`; one requested small-size pair and one warm-up, with retries. All **68 recorded launches** (34 per arm, warm-ups/retries included) returned 0 with matching stored oracle digest across all nine workloads. **31/34 pair attempts were flagged**; no Bender arm. For example, FASTA first indexed measured attempt: cold whole process 203.817 ms, warm second-call kernel 5.453 ms (same warm harness's complete process 1108.977 ms). These are timing fields in a flagged smoke, **not a Julia-vs-Bender result**. `results.json` SHA `be91f91dc31e085b2d5f0ea9647709d9a1298dcb7372f7e31069a2b6058f05fe`; manifest SHA `b3d9552f2605aed12f10a1eb97dfc0ea87921576c854c3cda9e173870cc5d9dc`. Earlier read-only inventory found docs but not this receipt; use this inspected receipt for status. Next: current published-size Julia exactness (start small and include stdin/large output), then one same-host guarded comparison with matched Bender arms and separate timer columns. Do not retroactively add Julia to the 63 canonical rows.

### Real `ttfx`, startup studies, and ancillary benches

- [Authoritative `ttfx` roadmap](ttfx-driven-compiler-work.md), [held P1 decision](ttfx-p1-target-decision.md), [Nov 28 application receipt](ttfx-results-2026-11-28-b08173f0a.md): five effects `wipe`, `highlight`, `expand`, `randomsequence`, `scattered`, seed 42, frozen logo, up to 400 frames. Bender source/image/native AOT+PGO and Rust, Lua 5.5, LuaJIT, Chez; **no Node**. 35 pre-timing parity rows and 245 timing rows audited; wall includes whole frame dump, startup and writes. Historical native/Rust geometric paired ratios respectively **7.895, 8.179, 12.095, 9.597, 11.484**, all slower, loaded host. `/private/tmp/janet-bench.H6zCPP4e/ttfx-results.json` SHA `7a0344944b07f5351e752d6da3680ebfff0655b1fe9b84e42248e64ae34b74a4`. Rust application CLI experiments include a 37-effect survey with 36 exact, `swarm` different; node GUI 31/37 effects and older stepping-only Node vs full-dump Rust are **not matched CLI comparisons**. GUI FPS is not startup. Freeze the same effect/input/seed/options and exact output for all three runtimes, predeclare comparable effects, and choose an explicit timing boundary before qualifying the 1.10× goal.
- [P1 startup attribution](ttfx-p1-startup-attribution.md): synthetic Bender source/plain/native vs SBCL script/FASL, 240 exact launches over four iteration sizes; descriptive fits, no Rust or Node and no causal startup decomposition. P1 split/original kernel ratio 1.8320 [1.7484, 1.9610], different programs; wrapper telemetry ablation 1.0113 [0.9861, 1.0289], inconclusive. Original exact-thunk rejects `JOP_ERROR` PC33; do not reopen P1 or split fixture.
- Other suites have their own purposes and controls: [cross-runtime README](../../bench/cross-runtime/README.md) (actor waves, numeric kernel, GC/memory, closure loads, process maps; don't put them in CLBG geomeans), [wave-scale](../../bench/cross-runtime/wave-scale-results.md), [closure-load](../../bench/cross-runtime/closure-load.md), [AOT matrix](../../bench/cross-runtime/aot-matrix-results.md), [PGO reports](../../bench/cross-runtime/pgo-results.md), and [micro upstream inventory](../../bench/micro/upstream/README.md). Use those for actual workload/results and provenance; they are not newly rerun in this handoff. [Optimization roadmap completion audit](optimization-roadmap-completion-audit.md) and [verification debt](roadmap-verification-debt.md) cover earlier gates/negative results instead of inferring completion from roadmap headings.

### Representative auxiliary results and improvements

| Experiment | Actual result | Limitation |
|---|---|---|
| Fannkuch-tvec N=10, resident vs exact-count strips | Six exact pairs: resident/strip wall **1.190×** [1.178–1.202]. | Load 14.3–17.0; not CLBG N=12 or default-on evidence. |
| N-body-tvec 5M with matched shared division, resident vs strips | Six exact pairs: resident/strip wall **1.299×** [1.288–1.309]. | Load 8.1–16.8; not canonical 50M. |
| N-body SBCL checkpoint 5M | 40 exact launches. Canonical native/shipped **1.246**, native/best **38.15**. Opt-in tvec native/shipped **0.749** [0.748–0.751], vs best **22.94** [21.77–24.17]. VM/plain tvec both slower than ordinary-array analogues. | A shipped-arm win for one opt-in configuration, not parity with best, all modes, or at 50M. See [native C3 results](tvec-native-region-c3.md). |
| N-body 200 vs 400 credits, no-timer peer handoff | Four runnable peers pooled median **4→6 µs**; paired median delta +2.42 µs [2.08, 2.75]. | Do not turn 400 on from throughput-only gains. |
| Closure capture load, boxed AOT vs native captures | Exact checksum all 12 runs; median work **2.35×** faster at 2M iterations and **2.43×** at 20M (450.683→185.720 ms). | Three pairs per size, large boxed small-size wall outlier. Evidence `bench/results/closure-load-c2917f65/`. |
| AOT/PGO numeric Mandelbrot fixture | Same exact checksum: no executor 47–50 ms across script/plain/native/PGO under noise. Explicit executor at N=2000: script 483 ms, native no executor 411 ms, native with executor 339 ms. | Old 2.7× slower release anecdote superseded by controlled matrix; synthetic. |
| Actor wave, historical `janet-*` arms vs Erlang and Go | Exact `N` on each complete run. At 20k: fibers 171 µs/unit, procs 11, Erlang 2.1, Go 1.2. Historical fiber SIGSEGV at 200k. At 1M Erlang/Go completed; both Janet arms hit wall caps. | Single fixed-order samples, swapped host, mismatched synchronization/spawn work. Serial chain, not parallel throughput or OOM. Reproduce before calling the crash current. |

## Timing gates, runbooks and evidence tools

All commands below are for the original machine, checkout, and frozen paths. Do not use a real timing command if the user only requested handoff or a preflight. Use a **new** output directory each run. Process wall vs process wall; SBCL `kernel_s` starts after FASL load and includes `game-main`, setup and output flush. Stdin tests must **unset** `BENCH_ARGUMENT`, not pass empty. SBCL identical matched heap/stack policies per workload; K-nucleotide 4096 MiB. Native registry is not execution or time attribution.

```sh
# Read-only prerequisites / provenance audits (no benchmark launches).
python3 tools/bender-codegen/verify-parity-evidence.py /private/tmp/clbg-exactness-index.RKbhH9/final-index.json --support docs/internals/sbcl-parity-support-inventory.json
python3 tools/bender-codegen/verify-parity-codegen.py
python3 tools/bender-codegen/verify-sbcl-launch-chain.py
# In a reserved quiet window, run the unchanged frozen Spectralnorm engine through the wrapper.
python3 tools/bender-codegen/run-frozen-spectralnorm.py /private/tmp/spectralnorm-next-audited --run-panel
# Audit a complete report; deliberately rejects vetoes.
python3 tools/bender-codegen/verify-spectralnorm-panel.py /private/tmp/spectralnorm-next-audited/panel/manifest.json
```

- Spectralnorm wrapper without `--run-panel` is preflight-only. Real qualification: load1 ≤4 and hottest non-benchmark process strictly <80%; 4 preflight snapshots 2 s apart, monitored pre/during/post. Ten Williams-order scored blocks plus excluded warm-up; six paired geometric wall ratios and exploratory df9 t intervals. No salvage/retry selection after veto. Guard doesn't prove aggregate contention or thermal stability. `session.json`: 0 eligible preflight or verified complete depending on mode; 2 veto; 1 incomplete/error. It hashes runner/auditors, and checks SBCL before/after (Homebrew **wrapper**, Bash, actual Mach-O, core, zstd dylib); it doesn't attest old runs or all dynamic OS dependencies. Final round 80 load 3.51 / 122.4% CPU veto. All 26 inspected baseline/candidate manifests vetoed preflight, zero blocks. No timing, no measured candidate speedup. `.local-evidence` census records those 26, earlier support inventory pins 7 vetoes in its own scope.
- Other ready scratch runners: `/private/tmp/nbody-clbg50m.91eIwv/canonical-panel.py` (50M, 360 s per arm, five registrations), `/private/tmp/fannkuch-clbg12.FlNkzo/panel.py` (12, 2400 s, two registrations). Default preflight-only, add explicit `--run-panel` with fresh output after readiness. Audit with `verify-canonical-pilot.py /path/to/manifest.json`; both synthetic complete controls passed, real vetoes rejected. N-body adapter can exit 0 despite veto, Fannkuch nonzero; only manifest plus audit qualifies. Standalone SBCL chain verifier before/after these panels. Do not mix N-body's old seven-arm timing script with the five canonical arms; the two optional bounds arms are a different experiment.
- Candidate is **scratch only** `/private/tmp/spectralnorm-clbg5500.I2xroz/r50-order/pair.py` (SHA `607200b67a899e24e0d67bf04dcdcbfeeac230d2bf7c6e96b5bd9dce1f61c496`); six AB/BA scored pairs and excluded BA warm-up, df5 paired interval. `verify-spectralnorm-candidate.py` checks retained report/output; synthetic positive and negative controls only, no promotion. Pin image `65ec62b409c205f55eceb20fb806beaeb6664ba35ef09449bd05c7555080f861`, generated C `314058a00d942ae4ca83a549472d872d266818c2c2ec73ede1975f71239a6a8c`. Inspect `pair.py --help` and verify pins/no other work before any authorized use.
- Current SBCL and images are Darwin arm64, FASLs tied to SBCL 2.6.11/architecture; Mach-O min macOS 26.0, SDK 27.2 for retained AOT. Full manifests include absolute paths. **On a new host**, build a new pinned baseline at reviewed source revision/dirty-state hash, record toolchain/hardware/OS flags, timing recipes and environments, exact-qualify every arm at target size, then run same design. Do not repoint old manifests, claim relocated bytes are a fresh baseline, or pool host timing pairs. See [rounds 75–80](sbcl-parity-baseline.md#round-75-quiet-host-handoff-and-sbcl-launch-chain-pins).

### Published-size receipts and static evidence pointers

`/private/tmp/clbg-exactness-index.RKbhH9/final-index.json` SHA `2e71e238b17f65c3c15391a6954b325c1aecc918bfeae59a3d9dc693a804337e`, with `audit.py`. Audited 196 exactness files and 45 support files. The seven canonical arms are VM/plain/native, shipped/best SBCL, C/Rust. Source and provenance caveats in [baseline ledger](sbcl-parity-baseline.md). Exactness not speed; independent static inventories, not dynamic activation or CPU instructions.

| Workload | Machine-local static root under `/private/tmp/` |
|---|---|
| Fannkuch | `fannkuch-clbg12.FlNkzo/r62-codegen` |
| N-body | `nbody-clbg50m.91eIwv/r63-codegen` |
| Binary Trees | `binarytrees-clbg21.QlH20A/r64-codegen` |
| FASTA | `nbody-clbg50m.91eIwv/fasta25m/r66-codegen` (`r65-attestation/run/manifest.json` in parent for exact replay) |
| Mandelbrot | `mandelbrot-clbg16000.w5Ob7j/r67-codegen` |
| Revcomp | `revcomp-clbg25m.aP20QV/r68-codegen` |
| K-nucleotide | `knucleotide-clbg25m.C1obxK/r69-codegen` |
| Regex-redux | `regexredux-clbg5m.RwGpnP/r70-codegen` |
| Spectralnorm | `spectralnorm-clbg5500.I2xroz` (`sbcl*.asm`, `disasm.txt`, `native-native/native.c`) |

Historical analysis docs: [SBCL codegen](sbcl-codegen-verification.md), [Bender/SBCL matrix](bender-vs-sbcl-codegen-matrix.md), [proposed next steps](sbcl-parity-next-steps.md), [baseline raw profiles](sbcl-parity-baseline-evidence/). Separate standalone listing bytes from compiler policy and actual hot-loop use. Runtime/executor legacy counters and sampling are partial attribution, not a validated production profile.

## Optimization and engineering track disposition

### Spectralnorm candidate and T1–T7

- N=5500 instrumented native census: **12,102,265,768 executor operations**, >99.999% `Au`/`Atu`, not CPU instructions/time. At PC10: about 1.21B buffer readiness probes, zero commits, 1,203,919,596 pure calls and 6,080,404 interrupts. Scratch R50 reorders the complete disjoint pure CFUNCTION eligibility/poll/commit ahead of buffer path only at these sites, not function aliases. Exact N=100/5500, portable no-NaN-box/switch plus low-credit, growth, alias and bad-argument/wrong-order controls. R52: both site's ~605M probes→0, 65 other counters unchanged. No throughput result and no runtime promotion. Don't weaken callback/credit/lookup/GC semantics as a shortcut.
- T1 calls and T2 dispatch/superinstructions open (first get exact attribution). T3 numeric representation and arrays: opt-in tvec evidence only, no broad typed execution reopen. T4 allocation/GC ongoing independently. T5 write barriers await certified GC/GC-mode gates, T6 I/O/strings and T7 startup/AOT open. Phase 6 regression script/guardrail/report still pending; this handoff is not the final parity report. Phase 7 cross-language history needs clean current runs, including Julia; no benchmark/README edits without owner coordination. Namespaces (`ns/refer/alias`, optional registry) await user decision.

### Callprof and exact opcode counts

Default-off scaffold commits `988f45e9e`, `fc618e732`, `8342dcb00` (test-only sealed 3b-0), `775eaacff` (3b-1 extraction, immediate parent `8342dcb00`, 66 lines moved). R54 `-O2 -g0` matched executable sections and symbols, differences only Git stamp/UUID/signature; `make test`, 492 golden and focused enabled suite passed; modular/TTFX/opcode repeat not independently run. R53 8 hook and 28 reason mutants passed. `BENDER_CALLPROF_TEST` is a sealed test witness, **not measurement**; `callprof_complete()` remains false, reason `implementation_not_validated`. Enable both macros for focused route tests, in actual runtime/archive.

**3b-2 live hooks NO-GO**. R55 synthetic 1,048,576 transaction traces + ASan/UBSan/mutants; R56 real ordinary fixed-arity frame install and unrelated v2 attachment failure/recovery in both arenas; R57 legacy shaped `callk/calli/call1` vs unfused word PC oracle (both dispatch variants, 18,573 tests). None proves live provenance. A native-disabled test-only fixture may establish rooted ownership, caller-array bounds before pointer subtraction, copied IDs only, bounded no-longjmp transaction, pre-operation refusal on callbacks, direct/scoped collectors or finalizers, compile/marshal/mutation/native/unsafe routes; commit only after successful helper and fresh sticky check before PGO/GC. Global relaxed v2 count is not a seal; tail can retire residual identity at zero attachments via `nv2_frame_total`. No `vm.c` growth versus immediate parent 4692 lines (no credit for earlier extraction). Exact per-opcode histogram, counts/time/depth, overhead, macro-off/modular/whole suite and per-workload attribution still open. [Design](callprof-design.md), [adversarial review](callprof-design-adversarial-review.md); raw R53–57 scratch under `/private/tmp/callprof-r53.SM5jWl`, `callprof-3b1-r54.MFOX7H/evidence`, `callprof-r55-model`, `callprof-r56-frame`, `callprof-r57-pc.4F4VUQ`.

### Track F: flat typed vectors / region and scalar WIP

[F design](flat-typed-vectors-design.md), [tvec region plan](tvec-native-region-plan.md), [C3 results](tvec-native-region-c3.md). F1–F6 completed in the durable task tree: GC-opaque payload, external bytes/finalization, checked API, marshal/thread/lane semantics, VM ops, GC stress/verify/ASan/100M GC-cost checks. F7 opt-in native lowering landed (`54397dd1e`, write-through `2c814c346`, exact strips `9d3fda9c4`, division/sqrt `98f3aa56f`/`e71d9eef0`, bounds `11d856ed0`). F8 static/pinned FFI pending. F9 tvec workload experiments not canonical. R**29** inline normalization isolated five-file patch qualified with **2,001,920 patterns**, signed zero mutation, sanitizer/portable fallback, 492 golden and executor gates; **uncommitted**, only default-off ARM64/NANBOX64, no NANBOX32 or general alias claims. Scalar-strip WIP separate and not qualified by tvec results. Rerun targeted and full tests on an isolated candidate before considering integration; default-on requires user decision and clean speed/peer-latency qualification, keeping **200** credits (400 hurt peer latency).

- Resident cap `min(4096,floor((remaining-1)/p))` is a reservation, not trip count; zero-latch may execute useful prefix. `BENDER_TIMESLICE=0` is cooperative. Shared division generation `BENDER_NATIVE_DIVIDE=1 BENDER_NATIVE_TVEC_REGION_DIV=1`; runtime/generated compile `-DBENDER_NATIVE_DIVIDE_SHARED=1` plus runtime gate. Bounds `BENDER_NATIVE_TVEC_REGION_BOUNDS=1` alias `BENDER_NATIVE_TVEC_HOIST=1`. Preserve exact `sqrt` and `-ffp-contract=off`, portable helper fallback, legal boxed state/PC at all observation points, and native resume validation (parked/debugger raw edits depend on it).

### Nursery / GC and poll-v2

- [Nursery C3b plan](nursery-c3b-plan.md): owner page routing, side tables, generations, tickets, drain evidence, extents and edge classifications landed behind opt-in; B5a authoritative lifecycle `766b56d4d`; B5b unlisted representation plus conservative materialization `e4045d0cd`. **No bulk reset, sweep-reduction or copying-nursery performance claim.** B5c: keep unlisted through global major marking, then materialize at sweep. B6: physical registry bidirectional binding/pins/eligibility dry run. B7: reset only on fully proved global major after mutation/sanitizer/oracle/1M count+memory qualification; no scoped/NARROW, arrays or finalizers, refuse weak/old/partial/unproven pages. General copying N4–N6 still pending; GC construction-lock cross-fiber gap open, no public lock semantics change. `cca1a68a0` defers collection during abstract hash/compare callbacks, not blanket closure of the construction-lock gap.
- [Poll v2 01–13](poll-v2-step2b3-plan.md), [02d unmarshal audit](poll-v2-02d-unmarshal-audit.md): dormant registration/activation/suspension/recovery, 02a frame identity `515d8cd5d`, 02b reset and 02c tail `63eb17f0b`, 02d restored-frame no-v2 identity `ac3ab662e`. Increment 03–13 remaining: checked open/view/poll/exit, real proof/reacquisition, call-enter, family exclusion, fork barrier, real dispatch, lazy/private routes and integrated mutation/latency gates. No full public v2 ABI/dispatch, semantic default or restored native authority. Old frames reject; attachment count is not concurrency sync. Preserve pending-fiber marshal correction and wire policy; see [marshal postcommit audit](fiber-pending-marshal-postcommit-audit.md).

### Phase A–E and build guardrails

Phase A recovery/integration marked complete; Phase E finished evidence/disposition for Fannkuch, Binary Trees and TTFX P1 and pending fiber marshal/stale division regression. **Phases B/C/D remain held**: listed historical `in_progress` does not authorize atfork/all-entry admission, strict-FP capability changes, Stage0/unique-root implementation, or bounded typed residency. User-authorized narrow F tvec work is not broad reopening. No patch to original-thunk P1 or Fannkuch PC20; no default flips or ABI changes without direct decision. Verify source and task state against [roadmap audit](optimization-roadmap-completion-audit.md), [typed roadmap](typed-unboxed-roadmap.md), [Phase B/C decision](phase-bc-decision-audit.md).

Default runtime build means omit `NATIVE_EXECUTORS` entirely (`NATIVE_EXECUTORS=0` still enables under Make `ifdef`). For enabled tests use isolated `env -u BENDER_TOOLS make NATIVE_EXECUTORS=1 test-executors`, private `TMPDIR`, `BENDER_AOT_TEST_ROOT`, `XDG_CACHE_HOME`; no other gates or contamination of shared artifacts. Unset `BENDER_GC_DIAG_LOG` for nursery ledger gates. Low-credit fixtures must set `bender_vm.quantum_inherit`, not just `bender_vm.quantum`. Darwin executable section comparison via Mach-O offset/size from `otool -l`, not unavailable `xcrun llvm-objcopy`. Before changing a runtime module, prove semantic and build-form parity including strict FP and GC/fiber lifecycle; check fresh paired CIs that exclude 1.0 on actual workloads before proposing optimization promotion.

## Durable todo: exhaustive original order and statuses

Exact exported tool event: [campaign-handoff-todo.json](campaign-handoff-todo.json), event seq `54785`, UTC `2026-12-01 00:45:26.803`, **105 nodes: 64 completed, 23 in progress, 18 pending**. No statuses were rewritten for this handoff. These are historical labels, not a claim that later tighter gates passed. In particular, “paired baseline” and “quiet cross-language report” don't qualify the published-size matrix, and “Phase 4: attribution” refers to historical legacy/diagnostic work, not complete production callprof. Apply the evidence/status overrides above. Preserve the exact tree if continuing in the same session; another session can use the JSON as source data. The complete readable tree follows.

- **completed** — Phase A: certify and integrate recovered optimization work
- **in_progress** — Phase B: provenance and R1-v2 admission
  - **completed** — Complete provenance, ownership, fork, and lifecycle audits
  - **completed** — Approve host ownership, invalidation, and descriptor-lifetime contracts
  - **completed** — Reject unsafe unrestricted lifecycle/atfork implementations
  - **completed** — Design and review restricted standalone atfork evidence harness
  - **in_progress** — Implement atfork evidence harness
  - **in_progress** — Implement provenance and all-entry admission
- **in_progress** — Phase C: typed execution prerequisites
  - **completed** — Retain zero strict-FP capability after Apple qualification
  - **completed** — Complete Stage0 fixture and root-oracle investigations
  - **completed** — Design region/reachability policies and record implementation NO-GOs
  - **in_progress** — Implement tracing substrate and unique-root oracle
  - **in_progress** — Implement Stage0 checkpoints
- **in_progress** — Phase D: bounded typed residency
- **completed** — Phase E: workload optimizations
  - **completed** — Complete Fannkuch evidence and stop specific continuation line
  - **completed** — Complete binary-trees feasibility and reject invalid coallocation candidate
  - **completed** — Complete TTFX P1 evidence and stop executor/split line
  - **completed** — Fix pending fiber marshal loss and stale native division test
- **completed** — Close roadmap with verification and release-debt assessment
  - **completed** — Record roadmap dispositions and partial-completion audit
  - **completed** — Run final integration and regression gates feasible on this host
  - **completed** — Decide final goal completion versus blocked disposition
- **completed** — Document the pending-fiber marshal upgrade in release notes
- **completed** — Check the release-note text against the wire compatibility evidence
- **in_progress** — SBCL-parity performance campaign
  - **completed** — Record campaign plan and confirm fairness stance, perf sizes, and goal with user
  - **completed** — Phase 0: fair reproducible baseline
    - **completed** — Run correctness gates and freeze perf-size expected outputs with hashes
    - **completed** — Fix harness fairness: in-process SBCL timing, explicit heap sizes, provenance capture
    - **completed** — Add best-SBCL arms and document algorithm mismatches per program
    - **completed** — Run paired baseline matrix and produce ranked gap table
  - **completed** — Phase 1: verify SBCL-generated code
    - **completed** — Build tools/sbcl-codegen driver: fresh-process compile, disassemble, notes, hashes
    - **completed** — Classify every hot function against the codegen checklist
    - **completed** — Write sbcl-codegen-verification.md
  - **completed** — Phase 2: capture and compare Bender bytecode
    - **completed** — Capture disasm, AOT bytecode, native descriptors, callgraph, opcode census per benchmark
    - **completed** — Build side-by-side hot-loop matrix vs SBCL instruction mix
    - **completed** — Write bender-vs-sbcl-codegen-matrix.md
  - **in_progress** — Phase 3: call and dispatch measurement substrate
    - **completed** — Design callprof module and hook placement; adversarial review
    - **in_progress** — Implement default-off callprof: call counts, inclusive/exclusive time, depth histogram
    - **pending** — Implement exact per-opcode histogram covering all dispatch paths
    - **pending** — Gates: macro-off parity, focused tests, overhead measurement, full suites
  - **completed** — Phase 4: attribution campaign
    - **completed** — Profile every benchmark under callprof, histograms, work profile, sample
    - **completed** — Write per-benchmark attribution docs and campaign ranking
    - **completed** — Report decision point if numeric parity requires typed execution
    - **completed** — Re-run attribution and the BENDER_TIMESLICE=0 causal toggle on a quiet machine
    - **completed** — Count quantum expiries, resumes, revalidations per program (scratch)
    - **completed** — Per-definition revalidation attribution and timing ablations
    - **completed** — Native boundary exits attributed per site and refusal reason (7b1693060)
  - **in_progress** — Phase 5: optimization tracks opened by attribution
    - **in_progress** — T1 call boundary
    - **in_progress** — T2 dispatch and superinstructions
    - **in_progress** — T3 numeric representation and arrays
    - **in_progress** — T4 allocation and GC
    - **pending** — T5 write barriers with GC-mode certification
    - **pending** — T6 I/O and string paths
    - **pending** — T7 startup and AOT image cost
    - **completed** — Verify Spectralnorm probe elimination at published size
  - **pending** — Phase 6: guard rails and campaign report
    - **pending** — Benchmark regression script against frozen baseline root
    - **pending** — Campaign report with parity status and long-term Rust/Node decision
  - **in_progress** — Phase 7: cross-language relative benchmarks (user direction)
    - **completed** — Inventory existing ports and installed toolchains with versions
    - **completed** — Add C, Rust and Node reference ports for all nine programs, byte-exact against expected/perf
    - **completed** — Cross-language runner: paired, output-checked, normalized to SBCL-best and C
    - **completed** — First cross-language report on a quiet machine
    - **in_progress** — History table refreshed after every promoted fix
    - **pending** — Fix slow best-SBCL k-nucleotide port (slower than shipped)
    - **completed** — Julia arm: ports, whole-process and warm columns (27f6ac99d)
  - **completed** — Push landed commits to origin (metacritical/Bender) — user-run; push is auto-rejected in this session
  - **completed** — Test hygiene: 20 no-op negative grep checks made effective (d71e7121f, 6acfece51)
  - **pending** — Language: Clojure-style namespaces (ns/refer/alias macros; optional real registry) — awaiting user go-ahead
  - **in_progress** — Track F: flat GC-opaque typed vectors, SBCL simple-array / static-vectors (user directive: implement)
    - **completed** — F1 Survey existing support and design (flat-typed-vectors-design.md)
    - **completed** — F2 User decisions: API names, u64 > 2^53 get semantics, unboxed native-locals scope (partial typed-execution reopen)
    - **completed** — F3 Runtime type module: GC-opaque payload, u8..u64/f32/f64, external-bytes accounting, finalization; GC stress/verify/ASan, 100M-element GC-cost check
    - **completed** — F4 Core library surface: constructors, get/set with checks, length, fill, copy, conversions, printing, equality/hash
    - **completed** — F5 Marshal, threads and lanes sharing semantics
    - **completed** — F6 VM fast-path opcodes/superinstructions for typed get/set
    - **in_progress** — F7 Native AOT lowering: direct loads/stores, hoisted bounds checks, unboxed element arithmetic; differential tests
    - **pending** — F8 Static/pinned variant for FFI
    - **in_progress** — F9 Typed-vector benchmark ports (nbody, spectralnorm, mandelbrot, fannkuch), guarded timing, cross-language refresh
    - **completed** — Land opt-in direct loads/stores, unboxed regions, strips, exact division/sqrt, and bounds hoisting (through 11d856ed0)
    - **in_progress** — Measure strip profitability; qualify default-on separately and coordinate README refresh
  - **in_progress** — Track N: copying young-generation nursery, SBCL gencgc-style (user directive: implement)
    - **completed** — N1 Feasibility design: precise roots, native pointer maps, forwarding, identity hashing, barriers, lanes/threads/strict, marshal, FFI pinning
    - **completed** — N2 Adversarial review and user approval (GC policy change)
    - **completed** — N3 Prerequisites: barrier-bypass fixes, precise root enumeration, native safe points/pointer maps, identity-hash migration
    - **pending** — N4 Nursery behind a default-off flag: forwarding, promotion, verification modes
    - **pending** — N5 GC stress/verify/ASan matrices and parity in both arena modes
    - **pending** — N6 Guarded timing, default-on decision with the user, cross-language refresh
    - **completed** — Land page-nursery B5a/B5b lifecycle and unlisted representation with collection-entry materialization (e4045d0cd)
    - **pending** — Continue page-nursery B5c, then B6 registry dry run and B7 reset after qualification
  - **completed** — README refreshed: benchmarks and current architecture (b850bea0a)
  - **in_progress** — Poll v2 frame identity and call-enter increments
    - **completed** — Land poll v2 02a frame identity, 02b reset and 02c tail-call staging (through 63eb17f0b)
    - **completed** — Implement and independently qualify poll v2 02d: preserve unmarshalling and refuse v2 admission for restored frames
    - **pending** — Continue poll v2 increments 03–13 after 02d
  - **pending** — Resolve accidental unrelated commit 9998ca7af before any push; preserve all local files
  - **pending** — Resolve the GC construction-lock gap across fiber switches without changing public lock semantics
