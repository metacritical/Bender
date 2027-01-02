# Historical optimization tracker

This is a recovery record for the revisions named below. Its branch states,
ticket counts and proposed work describe that campaign. For current behavior
see the [architecture](docs/architecture.md), [compiler](docs/compiler.md)
and [benchmark results](docs/benchmarks.md). Check Git ancestry before
resuming a ticket.

AI-maintained. The priorities and the order of work are the project owner's. Items are ticked as they land, and each ticked item records its master commit.

Every performance item is measured against the quiet panel at `c1c493ca2` (2026-12-13). Results are reported in raw milliseconds against Julia's fastest run, not ratios carried over from older panels. When the machine is loaded, merge decisions use instructions retired.

Legend: `[x]` done on local `master` · `[~]` partial, branch only or stopped · `[ ]` open. **Branch only** means implemented but unmerged. **Waiting** means a prerequisite or decision is outstanding. **Stopped** means a measured gate failed; see the conditions for reopening.

## Status tree — 2026-12-16

AI-authored audit through the local C6 integration `6547d9879`, plus branch work identified below. Parent tickets stay partial until their remaining work lands.

**13 of 56 top-level tickets landed; 26 partial or held, 17 open or waiting.**
These counts exclude nested checkboxes. [Recover the work](docs/recovery/README.md)
from a fresh checkout or the local bundle. Each remaining ticket below has a
starting revision, dependencies, next action and verification criteria:

| Resume | Tickets |
|---|---|
| [GC and processes](docs/recovery/gc.md) | [G1](docs/recovery/gc.md#g1), [5.6](docs/recovery/gc.md#56), [5.7](docs/recovery/gc.md#57), [spawn](docs/recovery/gc.md#spawn), [G2](docs/recovery/gc.md#g2), [#7](docs/recovery/gc.md#7), [#13](docs/recovery/gc.md#13) |
| [Representations and exits](docs/recovery/goose.md) | [#2](docs/recovery/goose.md#2), [#3](docs/recovery/goose.md#3), [#8](docs/recovery/goose.md#8), [#9 / P4](docs/recovery/goose.md#9), [#10](docs/recovery/goose.md#10), [#11](docs/recovery/goose.md#11), [#12](docs/recovery/goose.md#12) |
| [Analysis and idioms](docs/recovery/analysis.md) | [S1](docs/recovery/analysis.md#s1), [S2](docs/recovery/analysis.md#s2), [S3](docs/recovery/analysis.md#s3), [S4](docs/recovery/analysis.md#s4), [S5](docs/recovery/analysis.md#s5), [S6](docs/recovery/analysis.md#s6), [S7](docs/recovery/analysis.md#s7), [S8](docs/recovery/analysis.md#s8), [S9](docs/recovery/analysis.md#s9), [I2](docs/recovery/analysis.md#i2), [I3](docs/recovery/analysis.md#i3) |
| [Profiling and execution](docs/recovery/profiles.md) | [P10](docs/recovery/profiles.md#p10), [P3 / direct JIT](docs/recovery/profiles.md#p3), [P4](docs/recovery/profiles.md#p4), [P5](docs/recovery/profiles.md#p5), [P6](docs/recovery/profiles.md#p6), [P7](docs/recovery/profiles.md#p7), [P8 measurements](docs/recovery/profiles.md#p8), [P9](docs/recovery/profiles.md#p9) |
| [Native compiler](docs/recovery/native.md) | [B1](docs/recovery/native.md#b1), [B2](docs/recovery/native.md#b2), [B4](docs/recovery/native.md#b4), [B6](docs/recovery/native.md#b6), [B7](docs/recovery/native.md#b7), [B8](docs/recovery/native.md#b8) |
| [Measurement and earlier work](docs/recovery/followups.md) | [D1](docs/recovery/followups.md#d1), [D2](docs/recovery/followups.md#d2), [D3](docs/recovery/followups.md#d3), [E1](docs/recovery/followups.md#e1), [E2](docs/recovery/followups.md#e2), [E3](docs/recovery/followups.md#e3), [E4](docs/recovery/followups.md#e4) |

| Area | Done on master | Partial or branch only | Not started or waiting |
|---|---|---|---|
| 1. Goose | #1, #4–6, G3–G5; G1 Steps 1–2 and 5.0–5.5 | G1 (3a and **5.6** branch only), spawn, #2, #3, #7–13 | G1 Steps 3b, 4, 5.7; G2 |
| 2. Static analysis | S1 diagnostics and entry-cost hint; S2 type and shape reports; S3 copy census; S4 tuple bounds and u32 shifts; S5 escape reports | S1–S5 | S6–S9 |
| 2. Profiles and idioms | P1, P2, P6 probe, P7 snapshots, P8 replay, P9 audit; P10 A/B and C1–4; I1 | P3, P4, P6, P7, P9, P10, I2 | P5, I3 |
| 3. Native | B1 Step 1; selected B7 fast paths | B1, B7 | B2, B4, B6, B8 |
| 4. Measurement | D0, benchmark cleanup, milestone panels | D2 recurring | D1, D3 |
| 5. Earlier items | — | — | E1–E4 |

**Next: G1 Step 5.6.** Qualify the nursery trigger against the merged 5.5 baseline. Step 5.7 waits for a full cycle with 5.6 enabled by default.
The [paired GC and process runner](docs/internals/gc-qualification.md) is on master through `7a56b8382`.

### Reproduce the checks

At `dcb3e29de` all 290 logged paths matched tracked files on `master`:
242 `test/suite*.ben` suites and 48 `examples/*.ben` programs. `make test`
discovers them from the checkout and runs additional C fixtures and gates.
Only generated logs and builds are local. Failures print the command's
output; inspect `build/test-logs/test/` or `build/test-logs/examples/`
before rerunning, since the next run replaces each corresponding log.

```sh
make NATIVE_EXECUTORS=1 test </dev/null
# Step 5.5 verifier configuration; keep going after independent failures:
BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1 BENDER_HEAP_VERIFY=1 make -k NATIVE_EXECUTORS=1 test </dev/null
# Rerun one suite after building:
./build/bender test/suite-gc-gen-barrier.ben </dev/null
```

Grouping (owner, 2026-12-14):
- **1. Goose table** stands on its own and is finished first.
- **2. Analysis and profile-driven compilation** is one cluster: static analysis, PGO, AOT, JIT and profile-driven code generation all feed each other.
- **3. Native code generator** can largely proceed on its own; it consumes cluster 2's facts when they exist.

## 1. Goose table (first)

Independent now:
- [x] #1 Compact / inline small arrays (`6fe06423a`)
- [x] #4 Type-driven compact layouts, closed after measuring (`8eb7cc0c8`)
- [x] #5 Arena page return (`31703a613`)
- [x] #6 Fiber stack windows / shrink (`9678ab1ae`)
- [~] #7 Scoped arenas: design merged (`6ab5f94aa`, docs/internals/goose-scoped-arenas-design.md). Compiler-marked loop scopes, bulk reset of young pages at scope exit, compile-time allowlist + barrier check + exit check; automatic. Expected binarytrees −3 to −5% instructions, −10 to −20% time. Implementation waits for G1 Step 5 (same marking cost) and a rerun of the probe; kill if binarytrees gains <3% instructions and <8% quiet time.
- [~] #8 Narrow index links: design merged (`6ab5f94aa`, docs/internals/goose-narrow-index-links-design.md). Measured: per-node cost is ~30× C today, so link width is not yet on the critical path.
  - [~] Form A, automatic 32-bit record links: [post-C1–5 audit](docs/internals/goose8-link-probe.md) (`7cb026323`). Both generated controls still use wide links. Compare padded and compact narrow forms after resolving 24/40-byte stride alignment; gate ≥4% cycles and ≥2% instructions.
  - [~] Form B, index pools: stopped with #3. Checked `:u32` links, zero reserved for nil, preserved at `744a1ab21`. Excluded from binary-trees rows.
- [x] G4 Allocator: premise was stale (slow path ≈1.4% of binarytrees at `3204a7773`, not 12%). Landed bounded bump-before-holes for young births (`9588c13bc`): binarytrees −1.3%, merkletrees −1.1% instructions, RSS at parity (unbounded form rejected: json-serde RSS +43%). Real allocation cost now: out-of-line `bender_gcalloc_inline_charge` ≈9% and `_tlv_get_addr` for `bender_vm` ≈4% in native code → #13 / G1 Step 2.
- [x] G5 lru spent ≈13% in the cross-owner write barrier: its long-lived tables sit on owner-0 pages from the hybrid phase (correct shared branch); the cost was two out-of-line generic page lookups. The barrier now reads slab state once and resolves arena pages inline (lru −6.3% instructions; merged `f9388f4e0`).
- [~] G1 Nursery pages + bump allocation (design rev 2 reviewed and merged `473fb2dc0`)
  - [x] Step 1a + Step 1: unlisted young pages, bulk reset, promotion in place (merged `c5ced4c0c`). Instructions vs master: binarytrees native −9.7%, lru native −4%, merkletrees native −3.2%, every other row flat.
  - [x] Follow-up: verify-only assert that no listed bump lands on a young page (`5dbcab772`; `-DBENDER_GC_ALLOC_VERIFY`, zero cost otherwise).
  - [x] Follow-up: fallback (non-arena) young pages past the reserve cap are freed (`5097742f3`).
  - [x] Step 2 + #13 (`93fdd9c70`): per-class young top word, young births are a bump + header with no counters/TLS (page-exact accounting via `bender_young_sync`, GC schedule unchanged); native code bumps 1..8-element arrays inline through `NfCtx.ytop`. binarytrees native −14.3%, merkletrees −12.0% instructions; trees RSS +1.4/+1.8%. Review items from the G4 review fixed (`5614cc487`, `ddc17eae9`, `b70173473`, `ef8a9c15c`).
  - [~] Step 3a — **Branch only:** young tables/funcenvs, `perf/gc-g1-step3a` (`a2e621240`). Neutral A/B; blocked on fresh-claim owner attribution for tables (`suite-process-heaps.ben:44`).
    - [x] Former blocker: `suite-native-fiber` test 17 fixed (`4e8a3b7f0`); majors no longer mark stale cross-fiber `xfb` entries as roots.
  - [ ] Step 3b — buffers and abstracts, with G2.
  - [ ] Step 4 — **Waiting:** proc/strict fibers after Step 5.
  - [~] Step 5 — generational GC (`docs/internals/gc-generational-step5-design.md`).
    - [x] 5.0–5.3 — header bits `194ea8a30`, barriers and raw-store audit `5a79fc986`, remembered log and native ABI guard `7a17b147b`, V1/V2 verifiers and mutants `e5eb5d24f`.
    - [x] 5.4 — generational minors and major tenure `33b12062f`, cheaper majors `663a128a1`, K5 log-cap fix `a00fb5228`, review fixes through `ccd2b30c6`. Total instructions −1.25%; short micro startup costs analysed in C.12.
    - [x] 5.5 — second-survival tenure `ccec31a9c`, cursor and late-child regressions `68be52fa1`, merged through `dcb3e29de`. Verifier runs covered 290 suites/examples and all 18 barrier mutants; 44 ASan runs, GCC, kill-switch, golden and VM-inline checks passed. Integration checkout: 111/111 GC checks. Matched results in C.14.
    - [~] 5.6 — **Branch only:** `834482ced` supersedes `74e566d9c`. Weak migration, callback growth, saturated arithmetic and separate pacing/tenure controls. All 48 kernel and seven process output pairs passed vs `baa58271b`; summed instructions −3.03% across kernels. K2 passed: native binarytrees 117.08→66.69 MiB, merkletrees 142.83→85.77 MiB. Higher minor frequency accompanied +3.01–6.45% instructions on native trees. [Five paired repeats](docs/recovery/gc.md#56) did not reproduce native Fibonacci +5.00% or 400K RSS-flat +74.49%; a 200K pair still hit +72.99% peak RSS. Investigate K5. Evidence and commands: `goose/g156-resume:docs/internals/gc-qualification.md` (`399fae1aa`). Promotion fixtures `5eb227fd8` and ASan young-page fallbacks `8e7bb75ca` passed. First-use race reproduced with TSan and fixed separately at `02a4bcfad`; requalify the combined tip.
    - [ ] 5.7 — **Waiting:** remove inert page gates and dirty writes after one default cycle of 5.6.
    - [ ] Follow-up: tenure eligible proc handles and abstracts without `gcmark`.
  - [x] Inline young record births (`432554e94`, also #2).
  - [ ] Follow-ups: Step 0 marker TLS hoist; inline native tuple births; register caching across births (#13).
- [~] #13 Top-pointer caching: per-class `young_top` + inline native bump landed with G1 Step 2 (`93fdd9c70`); caching `top` in a register across several births not done.
- [~] Process spawn — **Branch only:** `862580032` repairs remote supervisor delivery, listener lifetime, panic cleanup and dead local PID retirement. Combined `cb3c4c8da` passed both full suites and 542 goldens. [K5 remains blocked](docs/recovery/gc.md#spawn) on producer majors: routed 29→32, density 31→32. Quiet target ≤0.7 μs/local spawn, routed no slower.
  - [~] `b6c6b5a20` limits new work to remaining 128-task headroom. All 38 process pairs passed; median churn peaks near 28 MiB, instructions down 25–26% vs deployment. Explain +3.46–4.34% churn RSS vs GC-only. Linux AArch64 checks passed on `e26bcd15e`.
  - [~] `e1a3ca94a` cuts producer proxy pressure 192→160 bytes. Check majors against both controls. Same-thread VM switches now restore keywords and weak tasks (`04956685d`) and strong mailbox roots (`4aac4cd3c`); `3008ecbbe` checks unlink after wakeup. Repeat Linux and optimized gates together.
  - [~] `5c9117237` stages the linked scoped nursery checks. [Routed buffer experiment](docs/recovery/gc.md#spawn) `04772e4dd` cut growth calls to 6 for the 16K wave and 16 for density. Measure optimized million-process costs and producer majors before enabling.
  - [~] `aaba1e58f` verifies three repacks on four gated requests. `bccad4275` isolates the local serial registry; `aad71550d` isolates pending batches and cuts two spawn envelopes to one. Qualify the combined runtime.
  - [~] `afaad8e10` retires unsent PIDs; `42f732f8e` releases eager capture claims. `0bc61ce14` fixes narrow GC, nested routing and closed channels. `fac970888` adds nested rollback and strict-sender checks. Hold `e2630ca40` for select lock ordering and refused-send cleanup.
  - [~] `17d2710fa`, `ff4dfd4b9`: PID exhaustion leaked a proc root. [Fault injection and queue retention](docs/recovery/gc.md#spawn) passed four stack/spawn combinations normally and verified. Included in the K5 candidate.
- [ ] G2 Minor-time reclamation + finalizer timing
- [x] G3 `run_vm` inlining guard (`1c1441ccb`, `94629e2ab`): `make test-run-vm-inline` runs in `make test` on Clang and detects helper calls that previously cost 4–5% instructions.
- [~] #2 C-layout records (`defrecord`), Step 9 landed; record Merkle trees and LRU cost follow-up
  - [x] step 10: record versions of binarytrees, merkletrees, lru and nbody, alongside the current versions (merged `1d38d34a1`; `bench/micro/extended/records-compare.sh`). Records cut memory 20–35% on the allocation-heavy rows. Instructions vs current, native: binarytrees 0.967, merkletrees 1.364, lru 1.038, nbody 13.0 (the native tier refuses record params/returns and loops, so record nbody runs as bytecode).
  - [x] Function-level native record probes (`c0bb4935a`) fixed field accesses falling back to the VM.
    - The shared native helpers (`bender_native_container_call_fast`, `bender_native_table_get_fast`, `bender_native_table_put_fast`) take the record probes, so every emitter benefits; the light tier builds records at tail calls `(Name a b ...)` (`bender_record_native_ctor_admit/new`). Native instructions at bench size: binarytrees-records 38.9G→16.4G, merkletrees-records 70.2G→29.0G, lru-records 149.9G→102.1G. Gate: `test/suite-native-record-frame.sh` (in `make test-native-record`).
    - [x] C3 non-tail constructors through module bindings (`432554e94`): `lru-put` now stays in the light tier.
  - [x] Step 9: native typed field access through C6 (`6547d9879`), using existing loop strips without B2.
    - [x] Step 9 C1–C5 + C7 landed (`e11608eef`, `432554e94`, Clojure-style refactor `f11e88e4f`, docs `66a2511fa`; design §8): static site tables for constant-keyword field reads/stores in light frames and loop executors, non-tail/tail constructors through module bindings (`lru-put` now light), inline young record births (GC-owned shape). Native A/B (interleaved minima): binarytrees-records 16.39G→11.78G, merkletrees-records 28.54G→17.29G, lru-records 99.60G→76.71G, nbody-records 355.6G→169.6G; array ports and all other rows unchanged, RSS unchanged. C5's micro kill criterion fired (217 vs ≤120 instructions/iteration; residual is the boxed loop executor) — kept: VM-exact, tested, net positive. `(:field r)` keyword-callee sites not covered.
    - [x] C6: `c2d212515` merged `8d4400263`, including guarded numeric fields, saved-PC and return-GC checks and the reviewed ABI 4/5 correction. `f5c34ff48` and `6547d9879` restored the VM fast path. [AI-run panel](docs/recovery/goose.md#2): native N-body records 171.48G→30.64G retired instructions (−82.13%, target ≤33G), peak RSS −0.56%. Both full suites, 542 goldens and 48 pairs passed.
    - [~] Reduce native record Merkle trees (+11.38%) and LRU (+12.26% median) instructions without moving GC checkpoints. The LRU RSS increases did not persist in five alternating-order pairs.
    - [~] [Format pressure and polls](docs/recovery/goose.md#2) `826586f02`, GC 5.6 combination `f11ab39ff`: x86-64 first-poll FP status fixed; 98,989 and 98,148 fused calls per 100K, exact print bytes. `4e330f456` passed both full suites, 542 goldens and 48 paired outputs. Native print instructions +9.42%; qualify the signed decimal follow-up `e6fe12b99` and repeat seven RSS outliers.
    - Design (AI-authored, reviewed): `docs/internals/records-step9-design.md`. Probes: field access, not construction, is the gap; nbody needs record receivers in the existing loop strips, not B2 (AoS array variant 27.70 G).
- [~] #3 Packed columns (`defcolumns`)
  - [x] Design merged (`8d47858c6`, `docs/internals/defcolumns-design.md`).
    - Historical comparison only: `experiment/goose-memory-phase5` at `15ffa1af4` measured explicit user code.
  - [~] [Stopped at the §11 gate](docs/internals/defcolumns-gate.md). Use explicit typed vectors. `cluster2/integration` preserves the AI-authored builder, freeze, slices, marshal, pools and million-row stress through `36fdc6e7c`. VM append cost 41.86× raw typed vectors (limit 2.5×); direct feature builder cost 1.686× records instructions and 1.039× peak RSS (limits 0.90× and 1.00×).

Need a slice of another cluster (do the minimal local version inside the Goose work, generalise later):
- [~] #11 Local escape analysis: S5 inventories array and table sites and tracks frame-local last uses at `6880c6919`. Next: eligible-site counts. Object elimination remains open.
- [~] #9 Destination passing + safe deopt: shared exit contract with P4. [Tier-A repairs](docs/recovery/goose.md#9) through `20067073a` address replay, pushed operands, field widths, constructor identity and unused literals. 168 focused checks passed. Review the 40 diagnostic changes and finish full gates and independent signoff.
  - [~] [Callable authority](docs/recovery/goose.md#9) staged at `820cc570e`: exact declarations, VM bytecode samples independent of C eligibility, numeric operand and tail guards, no raw abstract-to-float widening or mixed float32 wrappers. Standalone 89/89, rounding 47/47, callgraph 265/265. Review raw edges and [247 expanded golden differences](docs/recovery/analysis.md#s1); finish executor and cost gates on the final tip.
- [~] #12 Compact closure captures: [local audit](docs/internals/goose12-local-captures.md) (`df5b0e3da`, `8fc2d4aed`) found 151/151 environment descriptors used across 22 sources; debugger observability blocks blind removal. No local rewrite justified. Whole-program work is S6.
- [~] #10 Bounds-check elimination: whole-nest loops done; general BCE uses 2.S4 ranges

## 2. Analysis and profile-driven compilation (one cluster: static analysis + PGO + AOT + JIT)

- [~] Indexed-reduction source JIT at `5801c6b68`: the
  [independent review](docs/recovery/source-jit-indexed-review.md) identified
  missing boundary evidence and a runtime divide-mode mismatch. The corrected
  opt-in candidate through `c7c15beec` passed independent re-review and the
  full, GC-verified, focused, installed AOT and callgraph-golden gates.
  General indexed/call lowering and mixed-image/real asynchronous interruption
  tests remain follow-ups.

Static facts (handoff for a separate agent: `docs/internals/static-analysis-handoff.md`):
- [~] S1. Whole-program control-flow analysis (`docs/internals/static-analysis-design.md`).
  - [x] 0-CFA diagnostics (`164bf58cf`) and singleton entry-cost hint (`6a206849a`). The hint does not prove a direct call is safe.
  - [~] S1/S2: [constructor order and same-file macro evidence](docs/recovery/analysis.md#s1), standalone bytecode oracles and linked entry costs staged at `820cc570e`. `d45824f92` restored all 13 linalg masks byte-for-byte without generic call hints. CFA 555/555, linalg 430/430. Complete joint gates and measure generic stable-callee costs.
- [~] S2. Interprocedural type and shape inference.
  - [x] Tier-A verdict census (`65e96f96a`), slot type sets (`0a8f1b8dc`), captures and container elements (`63935c190`), constructor and cell flow through `aa0d41a04`.
  - [x] Typed-vector runtime class, nil returns, unknown tail calls and ABI signature census (`d99b7ef84`). Diagnostic only.
  - [x] S2 diagnostics through `7998c1d08`: fresh reads, callable containers, opaque callbacks, rest frames, signal payloads, separate entry classes and push-time literals. Passed 280 type checks. General CFG joins and guarded consumers remain open.
- [~] S3. [Polyvariant specialisation](docs/recovery/analysis.md#s3): inspect caller contexts and alternate inputs. Generation waits for P4.
  - [x] [Offline census and I1 runner](docs/internals/sa-copy-panel.md) `1d9329979`, installed census `56e5d9411`. All eleven outputs matched; none of 70 eligible definitions met the dominant-with-alternative rule.
- [~] S4. [Tuple induction](docs/internals/sa-index-evidence.md) through `8f17bd5ea` accepts a hoisted limit. Index 195/195 and [u32 shifts](docs/internals/sa-u32-evidence.md) 192/192 passed normally and in both verifier arenas. Next: broader loop shapes, general BCE and live guards.
- [~] S5. [Escape diagnostic](docs/internals/sa-escape-evidence.md) through `6cbdab284` passed 268/268 plus 112/112 forward-join checks normally and in both verifier arenas. Next: multiple exits, callee joins and exceptional paths before placement decisions.
- [ ] S6. Closure analysis: lambda lifting, closure flattening, dead-capture removal.
- [ ] S7. Effect and purity analysis (reordering, CSE and LICM across calls).
- [ ] S8. Alias and mutation analysis (never-mutated arrays and tables as immutable or unboxed layouts).
- [ ] S9. Interprocedural constant propagation and dead-code elimination.

Profile facts (handoff for a separate agent: `docs/internals/pgo-handoff.md`):
- [x] P1. Ordinary runs record reusable profiles; the third build of unchanged sources uses PGO automatically (merged `8ce584543`).
- [x] P2. Cache keyed by a content hash of every source, plus the compiler/tools version and target triple (merged `8ce584543`).
- [~] P10. Cheap profiling, target +10–15% instructions. Phases A/B landed (`8d3c91de8`, `b1dd8d2e6`) and Phase C covers light-frame, continuation, and known-call boundaries through `50e0cd8fa`. At runtime `83d2ec789`, matched AOT collection overhead was +72.50% on binarytrees, +48.74% on LRU, and 2.490× geometric mean over 11 extended workloads. Profile admission of helper-bearing strips is the largest measured gap (opensimplex and SHA-256); require exact nested-call evidence and original-PC exit handling before lifting it. Fix the exact-prefix weight and periodic-site sampling bias, and compare downstream decisions. See `docs/internals/pgo-cheap-profiling.md` for the full paired results and path counters.
  - [~] Optimized check-size SHA-256 saved 3.69% of profiled instructions at `f9c6111c4` and 10.98% at `b7634247d`, still 71.98× profiling off at the latter. All 32 timed profiles per revision matched, including OpenSimplex no-entry controls.
  - [~] `8b7922711` activates the pixel path. Optimized profiled instructions changed −22.31% SHA-256 but +27.25% OpenSimplex. Compare the later validation and sampling revisions before promotion.
  - [x] Exact known-call regression across parking and GC (`2ac69bba3`, `a8f80c595`), helper-strip cost isolation (`2af872170`) and guarded admission at unobserved receiver PCs (`5bba67732`).
  - [~] `cluster2/p10-sampling`: exact 4,096-event prefix then one weighted event per 16. Bench-size VM +53.20% and AOT 2.508× predate the `2c9e057e1` fast path (+38.50% check-size VM). Shadow oracle `baa64b11a` covered all 16 sample positions. Per-VM cache/clock `2949ca647` and session/weak-stop fix `f2c720ef0` passed two-heap, GC callback and profile checks. Qualify live helper recording, full-size downstream decisions and cost.
  - [~] P10: private `1ddd73b23` recorded 238,271/238,272 schedule prefixes, 317,695/317,696 compression iterations and 1,048,575/1,048,576 OpenSimplex pixels with identical profiles and C. Path-local validation cut profiled instructions 1.19% and 25.33% in single `-O0` OpenSimplex and SHA pairs. `b9c2265a2` adds fixed-buffer checks. [Remaining work](docs/recovery/profiles.md#p10): compare optimized `4c4cfb655`, `d99b52a85` event spans and `67d3a05c2` sampling against profiling off. Keep production refusal.
- [~] P3. The JIT reads (design note in docs/internals/pgo-auto.md) and updates the same profile data.
  - [~] [Third-call ARM64 and C6 loop integration](docs/recovery/jit-third-call.md): `38c94ed44` integrates third-call leaves and the arithmetic backedge pilot as separate opt-ins. The pilot saves 15.19% instructions on its fixture but enters no native loops on LRU, idiomatic N-body, SHA-256 or OpenSimplex. Expand verified region coverage before changing default admission.
  - [~] `perf/hot-loop-coverage`: [AI-authored ARM64 loop coverage](docs/recovery/jit-loop-coverage.md) now includes stock pi-sum, both Mandelbrot sources, nsieve's strided marking loop, and explicit matrix array initialization. Keep the opt-in. Of 22 checked benchmark inputs, the other 19 have no direct-loop entries. The next shared gap is guarded indexed access and calls in the matrix, spectral-norm, N-body, and fannkuch loops.
  - [~] Direct backends (owner request). ARM64, Rosetta x86-64 and QEMU ELF32 IA-32 passed 512 frame comparisons each at `e4bff5513`. [Independent staging `ff6c3c5de`](docs/recovery/profiles.md#p3) passed direct policy and both full suites. ARM64 TSan passed. Nsieve VM peak +0.24% over five repeats; check reverse-order LRU and target-generated Linux images at `fe11b611f` after the host shell failure. Loops remain opt-in: nine operations regressed, 17 cut instructions 14.30%.

Idiomatic code must be as fast as imperative code (owner, 2026-12-14):
- [x] I1. All 11 idiomatic extended ports, audited runner and [gap report](docs/internals/idiomatic-gap.md) (`67dbe8e8e`, `9fc61c526`, `8c146b1d3`). All 88 check/bench VM/native runs passed across both styles.
- [~] I2. Close the gap in the compiler: `doseq`/`dotimes`/`reduce` over `range` become counted native loops; `map`/`filter`/`->>` chains fuse into one loop (moved up from E2); closures passed to `reduce`/`map` are inlined (S1, S6); `if-let`/destructuring cost nothing.
  - [~] [AI-run PGO census](docs/recovery/jit-third-call.md#what-built-in-pgo-identified): 50K idiomatic N-body steps exposed hot `pull-pair`, inner closures and `reduce`; replay installed two guarded executors but left the traversal uncovered.
  - [x] Boot `reduce` VM oracle and return-route audit (`402e768df`). Iterator-only entry remains boxed; no speedup claimed.
  - [~] Standalone Tier-B arithmetic leaf `0fc3ea9a9` held: +10.10% instructions and +1.36% RSS. Measure a larger region before retrying.
- [ ] I3. Rewrite the existing benchmark ports, tests and examples Clojure-style once I2 closes the gap (part of E3).

Using the facts (AOT and JIT alike):
- [~] P4. Share Goose #9's distinction between boxed call rollback and committed original-PC resume. Guarded array/record consumers and destination passing await a reviewed exit contract.
- [ ] P5. Profile- and analysis-driven code generation: unboxing, inlining, specialisation choices.
  - [~] [AI-run SBCL/Clang spectral-norm audit](bench/results/spectral-codegen-590193fc0/README.md): Bender's existing `:optimize 2` inliner cut 46.58% of VM instructions; a benchmark-only half-multiply variant cut process time to 558.838 ms from 886.901 ms. Use the AOT strip's verified call and indexed-access contract to carry unboxed values in JIT regions; avoid a global inlining or division rewrite based on this workload alone.
  - [~] [AI-run two-warm-up PGO pilot](bench/results/spectral-warmup-pgo/README.md): two profiled launches seeded the unhinted spectral-norm parameters; both cold and trained AOT emitted and executed the inline helper and unboxed reductions, with −0.018% retired instructions after training. Source JIT still recorded zero entries. Start source-JIT reuse with these two loops; require exact bytecode and guarded exits before expanding.
  - [~] [AI-authored ARM64 source indexed reduction pilot](docs/recovery/source-jit-indexed.md): opt-in, exact guarded `Au`/`Atu` shape; 14.38M native iterations at `N=600`, 782.119 → 38.716 ms in a local process screen. Needs independent review before integrating; persisted PGO consumption and generalization remain separate.
- [~] P6. C-level PGO from verified training runs.
  - [x] [Offline Clang probe](docs/internals/clang-pgo-probe.md) (`aa8e97a4b`, `f8e5af8f7`): nsieve verified profile consumption and unsupported-tool fallback.
  - [ ] Performance and production integration.
- [~] P7. Analysis and profile results feed both AOT and JIT through one interface.
  - [x] Diagnostic [compiler snapshots](docs/recovery/profiles.md#p7) (`fef07e3fe` through `7998c1d08`): separate S2 may-sets and observed signatures, matched against live disassembly. Production consumers remain open.
- [x] P8. Verified training and cold/trained comparison harnesses (`c85b5a348`, `615bcdae1`, `7573a25b8`).
  - [x] Eight-row panel (`c85b5a348`, `decddb885`): verify two replayable observations, cache publication and installation on build three before comparison with hard no-JIT cold.
  - [x] Extended replay (`93191b10d`, `f36d52df0`, `7573a25b8`): all 11 isolated check-size workflows installed on build three, all 22 cold/trained outputs passed. See [rerun commands](bench/micro/panel/README.md#extended-pgo). Full-size performance comparisons remain a measurement task.
- [~] P9. Compare against Stalin and SBCL.
  - [x] SBCL included in the milestone panels (`7fdc7aa3c`); two multithreaded extended entries skipped.
  - [x] [Check-size comparator audit](docs/internals/p9-comparators.md) (`2aeb9d406`, `b3caf0283`, merged `e1cb559a5`): nine stock serial rows and two separately labelled serial variants passed. No runnable Stalin found.
  - [ ] Timed serial comparisons and Stalin ports once a working compiler is available.

## 3. Native code generator

- [~] B1. Native code for ALL functions. Design rev 2 reviewed and merged (`e78277038`); the probe measured −41.5% instructions on binarytrees.
  - [x] Step 1 light-frame native calls (`f9388f4e0`) and GC gate after tail record / `array/new-filled` construction (`d3878098a`).
  - [ ] Follow up on `native_traced` accounting, `frame_contract` ABI guard and `NF_DEPTH_MAX` C-stack headroom on Windows.
  - Tagged-value calling convention for any/unknown/array/table/nil-mixed parameters and returns.
  - Inline fast paths: array index, record field, bump allocation, tag checks. Runtime calls for the rest.
- [ ] B2. Native main loops with preemption polls that resume in the VM ("loop requires resumable VM quantum polls").
- [ ] B4. Inlinable runtime: array/table/allocation fast paths visible to clang, via headers or LTO. Measure first.
- [ ] B6. Unboxed values: u32 and bit ops (sha256), raw string byte reads, record fields in registers.
- [~] B7. Pattern detection and loop lowering.
  - [x] Typed float vectorizable kernels (`2af9f6fc4`), guarded RNG/buffer calls (`e9027034e`), affine updates on arm64 macOS (`4cb2fbe1f`) and original-PC print fusion (`0eec5e85c`, `ce14d2802`).
  - [ ] General copy/fill/reduce recognition and lowering to `memcpy` or vectorised C.
- [ ] B8. Remaining refusals: "branch condition is number not bool" and "slot mixes nil/long/array".

## 4. Measurement and infrastructure

- [x] D0. `--no-auto-pgo` native binaries profiled every run unless `BENDER_NO_PROFILE=1` was set (binarytrees 42.3 G vs 24.8 G instructions). Pre-existing; panels set the variable. Fixed (merged `24ae61f10`).

- [ ] D1. Add the real Benchmarks Game set (fasta, binary-trees, mandelbrot, revcomp, k-nucleotide, regex-redux) to the Julia panel.
- [~] D2. Recurring: re-profile slow programs after each step (sampling plus `native-skip` reasons).
  - [x] [AI-run comparison at `4863bde4a`](bench/results/languages-4863bde4a/README.md): five-sample milliseconds for eight micros, 11 extended, nine Game programs, VM/native variants and process waves. Busy host; all Game rounds load-flagged. Priorities: matrix multiply, LRU and k-nucleotide. Repeat on a quiet host before performance qualification.
  - [x] Eight-row and 11-workload milestone panels (`7fdc7aa3c`), matched matrix kernel probe (`4132e8e95`) and compiler flag comparison (`942687ca7`).
  - [x] Separate million-fiber execution audit (`0767a6af8`) and 5.5 process rechecks (`dcb3e29de`).
- [x] Benchmark build cleanup: `make clean-benchmark-builds BENCHMARK_OUT=DIR` (`255f35a3e`).
- [ ] D3. Parallelise `test-executors` (about 110 minutes today).

## 5. Remaining earlier items (last)

- [ ] E1. Library follow-ups: sort on tuples; quoted `'[[0 0]]` keys not matching `[x y]` in tables; `println` alias and `;;` comments (question for the owner); `suite-aot-size` EAGAIN flake.
- [ ] E2. Progressive lazy seqs (chunks 1, 2, 4 … about 64; overshoot at most 2×); `->>` pipeline fusion; `defapi` / `script-env` / `sandbox-env`.
- [ ] E3. Clojure-style rewrite of all self-hosted code (tools, `boot.ben`, linalg), file by file, with byte-identical goldens and at most 3% slower compiles.
- [ ] E4. Bug tickets: AOT `use` x/ prefix; upvalue frame PC off-by-one; proc protect + ev/give; gc-stats under verify arena 0.
- [~] E5. [Portable `bender.clj.core`](docs/clj-core.md): AI-authored extended core with reused Bender bindings, collection APIs, and opt-in binding/comprehension syntax. A Clojure reader, persistent collections, and full `clojure.core` compatibility remain open; keep UI, ML, and devices out of this library.

## Owner decisions

2026-12-13:
- AOT build time and binary size are not a constraint. Parallelise builds and trim later, for example the three JIT variants.
- Keep correctness under redefinition. `def` constants get an identity check at attach time; `var`/`:redef` bindings keep a per-call guard.
- Native functions stay ordinary functions (`(type f)` is `:function`). The `%boxed` wrapper route is retired.
- GC: nursery pages + bump allocation (G1) first.
- Merge a step if the overall result is net positive, even if one row is slightly slower.

2026-12-14:
- Regrouped into three clusters (above). The Goose table is finished first.

## Order of work

Remaining dependency order (2026-12-15):
1. Goose: G1 5.6 and spawn → 5.7 after its default cycle → Step 4 → #7 → G2 with Step 3b → #2 record cost follow-up → conditional #8 Form A → #11 → #10 → #9. #3 and #8 Form B stopped; revisit #12 only with new S6 evidence.
2. Finish S1/S2 validation and P10 recording before expanding consumers. P4 needs #9. Use P8 for full-size extended comparisons.
3. Continue S3, P3–P7, S4–S9 and P9; I1 → I2 → I3. Native B2, B8, B6, B4 and B7 can proceed alongside as facts become available.
4. Measure throughout. Keep Benchmarks Game and equivalent million-process comparisons separate from micro and extended panels. E items last.
