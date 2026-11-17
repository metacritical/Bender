# Fixed offline backend comparison protocol

**AI-authored; user-directed. Frozen before timing.** Correctness gate: final7mode C/LLVM/ARM64 matrix at87b0909b plus uncommitted offline prototypes passed1339cases per mode, including ABI register/memory canaries, instrumentation-off and private caller-clobber poll stress. Frozen historical S5/weighted/SBCL studies are not rerun.

## Workloads and common boundary
Four actual source definitions from test/fixtures/native-scalar-loop.ben: branch-weighted, branch-extra, branch-copy, branch-root, in that order. Each n=100000,scale=.25,repetitions20; branch-copy cutoff2, branch-root stable rooted heap sentinel. Thus2M loop iterations per case/child. No adaptive enlargement or source/codegen tuning after results.

Measurement is explicitly **region plus shared boundary**, NOT full source-AOT or interpreter end-to-end. Setup outside inner timer: load exact source, capture real VM header frame via debugger breakpoint, restore original word, verify full descriptor/contract identity; preflight one selected-backend region call and one inline-reference call plus actual VM continuation output; same count per child, never a timed discarded trial. Timed each repetition includes boxed-header-state copy, actual finite/type guards,1816byte rawstate initialization/unbox, one whole-loop static-linked backend call, actual-dirty tag boxing/flush, semantic bit-hash over observable frame slots and checksum fold. All use identical common C glue/hash; no inactive-payload/pointer-address hashing. Print independently validated source resultbits plus region frontier hash/checksum.

## Backend controls
C and LLVM objects compile O3 with contraction off and no LTO, same Appleclang21 targetarm64-apple-macosx26.0.0 and explicit -mcpu=apple-m1 (driver canonicalizes both to effective apple-a14 with identical recorded features; this is a compiler alias, not a host-performance claim). LLVM pinned target/data layout and frame-pointerall; direct ARM64 canonical-memory baseline with valid Apple frame. No backend-specific tuning after seeing code or performance. All emit instrumented=false, counters unchanged0, same verified original bytecode/subset/guards/FP/polls/state ABI. Real bender_native_poll at every taken backedge, quantum0 but not disabled. NO ABIcanary wrapper or clobber shim in timed image; those are prior correctness-only tests. Compare static-linked three backends in SAME executable, backend chosen runtime; no production default rollout or separate Bender IR.

## Fixed observations
- First12explicit preflight-only oracle children (3backends×4cases), no clock calls or timed repetition loop. Freeze those exact sourcebits/frontierhash/checksums against independent analytic answers before any measured child.
- One excluded warmup child per backend/case;4cases sequential, no concurrent builds/benchmarks.
-8retained triplets per case. Rotate backend order deterministically: C/LLVM/ARM, LLVM/ARM/C, ARM/C/LLVM, repeat (lasttwo same schedule). Each child receives same case/n/scale/reps and performs the declared equal preflight.
-96retainedchildren +12warmups. Per-child process-group timeout120seconds. Retain stdout/stderr/status/command/input/hashes. Any failed output/status leaves case failed with no winner; no replacement trials or discarded outliers.
- CLOCK_MONOTONIC innerelapsed_ns; /usr/bin/time-l processinstructions/cycles/resources recorded with startup/sourceparse/VMpreflight/printing included. Do NOT normalize processPMU into pureloopbody counts or silently subtract startups/preflight.
- Exact source-result bits, region hash and accumulated checksum must match fixed pretrial oracle every child. Source stdout banner retained; runner parses final JSON line explicitly.
- Per-case medians of each backend's eight observed elapsed/counter quantities and paired log-geomean LLVM/C and ARM/C ratios (not ratio-of-medians); fixed paired bootstrap seed20261120,10000resamples,95% intervals, resampling the eight corresponding triplets as the paired units. No cross-case universal winner ranking/aggregate unless separately justified. Counters are bounded far belowUINT64MAX.

## Code-quality evidence
Inspect FINAL O3linked function bytes/address ranges/disassembly for all4cases×3backends, excluding shared glue/poll but explicitly listing them. Static symbolinstruction totals are not periteration paths. Compare identified continuing branches/finitechecks/dirtywrites/loadstore/pollspills where unambiguous; otherwise disclose variablepaths. Include commonboundary costs in time, compareinlineproductionC onlyseparately if latermeasured, not inferred. Directassembly baseline maylose to optimizingcompilers; null/negative result is valid.

## Acceptance
Independent read-only audit of raw records, exact artifacts and statistics; no speedupclaim until all gates pass. No backendchosen by omitting runtime obligations or changing source. No JIT/runtimeexecutablememory/toolchaininstalls/push.