# Bender `--native` vs Julia: gap analysis on the 11-program extended suite

**AI-authored measurement report (agent-generated, at the user's direction).** No Bender source or port was
modified. All scratch builds, scripts and raw outputs are under `/private/tmp/gapwork/` (AI-authored scratch
helpers: `build.sh`, `build2.sh`, `plain.sh`, `run.py`, `wp.py`, `prof.sh`, `sumprof.py`, `diag.sh`,
`exitdump.c`).

## Setup and method

- Source: master `dc9c3271a`, detached worktree `/private/tmp/bender-gap`, `make -j4`.
- Native images are built exactly as the suite harness builds them (`manifest.json`): `bender --aot X.ben --native
  --no-auto-pgo --no-jit -c`, then `cc -O2 -fno-fast-math -ffp-contract=off -DBENDER_AOT_NATIVE_INIT
  -DBENDER_NATIVE_TELEMETRY=0 ... libbender.a`. A second link without `-DBENDER_NATIVE_TELEMETRY=0`
  (`app-tel`) was used for `--work-profile`. A third link (`app-x`) adds a scratch destructor that prints the
  VM-exit opcode histogram (`bender_native_exit_stat`). A fourth (`app-probe`) adds `-DBENDER_NATIVE_LOOP_STRIP_PROBE`
  for loop-strip refusal counts. Emission diagnostics came from `BENDER_NATIVE_LOOP_STRIP_LOG=1 BENDER_EXEC_DEBUG=1
  BENDER_NATIVE_RECURSIVE_REPORT=1` (`/private/tmp/gapwork/<prog>/diag/aot.log`).
- Run env: `BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_ROOT_TURN_REUSE=1 BENDER_JIT=off BENDER_NUM_THREADS=1`,
  stdin `/dev/null`. Wall time is the whole process; peak RSS comes from `/usr/bin/time -l`. All outputs match
  the expected bench files (md5). json-serde uses md5-lines, and its output was consistent across runs.
- Timing: median of 3 (native). For the interpreter (`build/bender --no-jit prog.ben`), median of 3 for the short
  programs and a single run for nbody, lru, sha256 and spectral-norm. Load: `uptime` was 3.5 to 6.6 during the
  first native pass (another agent was building; one reading reached 13.5 during interpreter runs) and 1.8 to 4 for the
  re-runs. The noise is about ±5%. The binarytrees, merkletrees, coro and json native numbers below come from the
  low-load re-run.
- CPU profiles: macOS `sample` at a 1 ms interval over most of each run, top-of-stack attribution
  (`/private/tmp/gapwork/<prog>/sample-app.txt`).
- Julia and C times are the caller-provided 6 Dec panel; they were not re-measured here.

## Summary table

| Program | Native ms | Peak RSS MiB | Interp ms | Interp RSS | Julia ms | C ms | Native / Julia | Gap to Julia ms |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| sha256 | 18620 | 30.8 | 35318 (1 run) | 29.9 | 842 | 205 | 22.1x | 17780 |
| lru | 13240 | 7.5 | 12880 (1 run) | 7.7 | 1144 | 342 | 11.6x | 12100 |
| nbody | 10578 | 5.5 | 15736 (1 run) | 6.0 | 1062 | 336 | 10.0x | 9520 |
| spectral-norm | 4785 | 5.7 | 17189 (1 run) | 5.8 | 915 | 296 | 5.2x | 3870 |
| nsieve | 2672 | 74.0 | 2823 | 74.1 | 803 | 292 | 3.3x | 1870 |
| merkletrees | 1904 | 738 | 1640 | 738 | 738 | 334 | 2.6x | 1170 |
| fannkuch-redux | 1895 | 5.8 | 2717 | 5.8 | 831 | 180 | 2.3x | 1060 |
| opensimplex | 1923 | 6.9 | 7684 | 8.5 | 1043 | 233 | 1.8x | 880 |
| binarytrees | 1771 | 438 | 1541 | 438 | 577 | 244 | 3.1x | 1190 |
| json-serde | 846 | 96 | 889 | 94 | 1074 | 215 | 0.79x | (ahead by 230) |
| coro-prime-sieve | 197 | 31 | 177 | 31 | 32215 | 14.7 | 0.006x | (ahead) |

Startup: an empty native image takes **9 ms** and 5.5 MiB, `bender --no-jit empty.ben` takes 8 ms, and `/usr/bin/true` takes 4 ms.
Startup is not a factor in any gap. The total gap to Julia over the 9 losing programs is about **49 s**, and
sha256, lru and nbody account for 80% of it.

**Native code is slower than the plain interpreter on 4 of the 11 programs:** binarytrees +15%, merkletrees +16%,
coro +11%, and lru about equal. A same-source A/B check isolates the cause. A plain (non-native) AOT image of
binarytrees linked against `libbender-vm.a` runs in **1531 ms**. The identical image linked against the
executor-enabled `libbender.a` runs in **1752 ms**, and merkletrees shows the same pattern (1731 vs 1993 ms). So the executor-capable VM
itself taxes every interpreted call and return by about 14 to 16%, even when no native code runs (fix F below).

## Per-program analysis

Notation: "Tier-A" means typed C kernels. "Tier-B" means the frame executors (`nx_<id>` is the generic per-op
boxed executor and `nxls_*` is an unboxed loop strip). "Helper" means an `nx_hb_*` callee body that is inlined
into a Tier-B executor, still boxed.

A single structural fact shapes every numeric program. **No function that contains a loop can become a Tier-A
kernel** (`tools/callgraph-native-lib.ben:124`, "loop requires resumable VM quantum polls", in place since
`4529f4f8c`). So every hot loop runs in Tier-B. A Tier-B loop only becomes unboxed when a loop strip is admitted,
and strips are admitted only for innermost loops with no calls, no bit ops, no rewritten container slots and an
`array` receiver. Every other loop runs in the generic boxed executor `nx_<id>`, which pays per operation for NaN-box
checks, `bender_native_poll` (a TLS access per call and back-edge on macOS), out-of-line `bender_native_array_put_fast`,
and `bender_gc_barrier` even for number stores.

### sha256: 18.6 s vs Julia 0.84 s (22x)

1. Native 18620 ms, 30.8 MiB. Interpreter 35318 ms.
2. Coverage: `process-block` is a Tier-B executor. `wrap`, `lsr` and `rotr` are refused Tier-A (params untyped)
   and are inlined as boxed helpers at 24 call sites. All three loops in process-block are **refused as strips**:
   `2..21 op-slim` (shift-left-immediate is unsupported in strips), and `24..69` and `80..142` are refused for receiver-written,
   push2/call (helper calls), bxor/band/bnot. `sha256-hex` and `main` run in the VM (19.2M interpreted dispatches; the
   padding loop and string formatting). Telemetry: 4.51e9 native ops. There are 681,565 VM exits, all `ADD_IMMEDIATE` (one per block
   return path) and negligible.
3. Profile: `nx_4` (generic executor) 60.4%, helper bodies `nx_hb_2`/`nx_hb_3` (lsr/rotr) 29.0%,
   `bender_native_helper_budget` 2.9%, poll 2.5%, `bender_env_valid` 1.8%. Native executor code is 89%, VM 0.3%, GC 0.5%.
4. Root causes, with their share of the 17.8 s gap:
   - (~65%) **No integer/bit-op typing.** 32-bit words are doubles, and every `bxor/band/bor/bnot/blshift/brshift`
     is a boxed generic op. `wrap` is `mod` on doubles. Strips reject `slim`/bit ops. Fix category: unboxed
     int32/uint32/int64 ops and shifts, plus integer `mod`/`%`.
   - (~30%) **Helper calls are not inlined into an unboxed loop** (24 helper sites per block, each going through
     helper-budget and env-valid checks). Fix category: inline small pure callees into native loops.
   - (~5%) Generic-executor overhead (polls and array put/get helpers). Fix category: runtime-helper inlining.
5. Estimate: with int32 typing, inlined helpers and an admitted strip or loop region, **about 0.4 to 0.8 s** (C is 205 ms).
   Typing or inlining alone inside the generic executor would give perhaps 6 to 9 s.

### lru: 13.2 s vs Julia 1.14 s (11.6x)

1. Native 13240 ms, 7.5 MiB. The interpreter is 12880 ms, so **native gives nothing**.
2. Coverage: only `main` and `lcg-next` (as a helper) are native. `lru-put`, `lru-get`, `unlink`, `push-back` and `make-lru`
   are untranslatable (untyped params, table ops, truthiness branches on nil-able values, `mktab`, `callk`). The `main`
   loop strip is refused (receiver-written). Telemetry: 834M interpreted dispatches, 51M interpreted calls, 129M native
   ops, **10,000,002 VM exits (all JOP_CALL: main → lru-put/lru-get)**, 9.0M allocations, **814 major GCs**.
3. Profile: `fmod` 22.2%, `bender_dict_find` 20.1%, `run_vm` 15.1%, `bender_table_rehash` 10.9%, `bender_hash`
   6.5%, barrier 3.7%. Table/hash is 38%, `fmod` 22%, VM 16% and GC 9%. The call tree shows **`bender_table_put`
   → `bender_table_rehash` at 29% of all samples** (733 + 458 + 58 of 4253).
4. Root causes:
   - (~35%) **Table tombstone/rehash policy.** Deleting by putting nil leaves tombstones. With a steady count of 1000,
     `rehash(2*count+2)` gives capacity 2048, so the `2*(count+deleted+1) > capacity` trigger fires after about 24
     deletions. That means an O(2048) rehash every ~24 operations, plus long probe chains (dict_find 20%). Fix category:
     table/hash policy (headroom on rehash, tombstone reuse, cheaper numeric-key hash and probe).
   - (~25%) **`%` on doubles through `fmod`** (about 40M calls of 70 ns with large operands). The port splits the
     LCG into 16-bit halves because there is no int64. Fix category: integer typing (int64 mul and integer rem).
   - (~25%) **Interpreted record code** (VM 15%, plus call overhead, plus the 10M native→VM call exits). Fix
     categories: executor coverage for table get/put, keyword fields and nil truthiness; native call edges.
   - (~10%) GC: 814 majors and 9M allocations of 4-slot node arrays. Fix category: GC policy and allocation.
5. Estimate: fixing the table policy plus integer `%` gives **about 5 to 6 s**. Adding executor coverage for the record
   functions gives about 2 to 3 s.
6. Follow-up (2026-12-12, agent-implemented, branch `perf/native-call-resume`): half of `main`'s loop body was still
   interpreted. After `lru-put` returned, the VM tests the executor's region mask at the return PC
   (`vm_native_reenter`), and that bit was clear: `native-run-lengths-s1a` ended every fall-through run at a `call`,
   including the `lcg-next` helper call right after the return PC, so the run was 1 instruction (below `useful-min`).
   The VM then interpreted `lcg-next` in full (both `fmod`s), the `%` and the `lru-get` setup until the next entry PC.
   Inline/helper sites and continuation PCs no longer end a run (`tools/loop-executor-plan.ben`); `native-entry-admit`
   still decides whether the entry repays the transition. On master 31703a613 with the manifest build, `lru 1000 10000000`
   went from 7.0 s to 5.6 s (3 runs each), interpreted dispatches per 1M iterations from 83.4M to 61.4M, interpreted
   calls from 5.10M to 4.10M; native entries went from 1 to 2 per iteration. The rest of the gap is the
   untranslatable record functions and table policy above. Gate: `make test-native-call-resume`.

### nbody: 10.6 s vs Julia 1.06 s (10x)

1. Native 10578 ms, 5.5 MiB. Interpreter 15736 ms.
2. Coverage: `advance` is hinted but refused Tier-A ("loop requires resumable VM quantum polls"). In Tier-B, only the
   position-update strip `advance 69..87` is admitted. **The pair loop `7..64` is refused (receiver-written)** and
   the outer loop is refused (nested-cycle), so the hot pair loop runs in the generic boxed `nx_3`. `main → advance` is
   not continued natively (helper-skip "body not translatable"), which causes **8,000,007 VM exits (JOP_CALL), one per step**.
   Telemetry: 5.96e9 native ops (about 728 per step) and **600M `bender_gc_barrier` calls** (75 per step, all number stores).
3. Profile: `nx_3` 40.8%, `bender_native_poll` 19.1%, `bender_gc_barrier` 9.5%, `bender_native_array_put_fast`
   9.3%, `_tlv_get_addr` 8.8% (38 of the sampled stacks come from `bender_native_poll` and 15 from the barrier), strip 3.6%,
   `set_pc` 2.2%. Executor code is 46%, runtime helpers 33%, GC barrier 9.5% and TLS 8.8%.
4. Root causes:
   - (~55%) **The pair loop runs as a generic boxed executor**, because the strip refuses receiver-written and nested
     cycles and Tier-A refuses loops. Fix category: unboxed whole-loop-nest native regions (generalized strips or
     Tier-A with resumable polls).
   - (~35%) **Helper overhead per op:** an out-of-line poll with a TLS lookup per back-edge and call, a barrier call
     for immediates, and out-of-line array put. Fix category: runtime-helper inlining (immediate-store barrier elision,
     a cached poll counter, inline put/get).
   - (~10%) 8M native→VM→native call round trips. Fix category: native call edges.
5. Estimate: the helper fixes alone give **about 6 to 6.5 s**. An unboxed pair-loop region plus a native call edge gives **about 0.8 to
   1.3 s**. Scratch experiment: switching the port to `double-array` (f64 tvec) with `:f64-array` hints made it **3x
   slower (31.5 s)**, because typed vectors only pay off inside admitted strips. Outside them they take a slower boxed path.

### spectral-norm: 4.8 s vs Julia 0.92 s (5.2x)

1. Native 4785 ms, 5.7 MiB. Interpreter 17189 ms.
2. Coverage: `A` is a Tier-A kernel (the only wrapper registered). `Au` and `Atu` are Tier-B. **Their inner loops `6..15` are
   refused (op-push2/call, because of the call to `A`)** and the outer loops are refused (nested-cycle). Only `main 37..48` is stripped. VM exits are 45
   (negligible). Native ops are 3.14e9, about 10 boxed ops per matrix element, plus a wrapper call per element.
3. Profile: `nx_3` 23.4%, `nx_2` 22.7%, `bender_native_poll` 21.7%, `nx_s4_pure_cfun` 9.7% (pure-cfun eligibility check
   per call), `bender_native_buffer_push_string_ready` 7.2% (this check runs on every CFUNCTION call site before the
   real target), `_tlv_get_addr` 6.9%, `A_wrapper` 5.7%, `bender_env_valid` 2.6%.
4. Root causes:
   - (~60%) **The call to a small pure kernel inside the loop blocks strip admission.** Each element costs a generic
     call-site dispatch (pure-cfun check, buffer-push probe, wrapper boxing). Fix category: inline small pure callees
     into native loops, or let strips call Tier-A kernels unboxed.
   - (~30%) Poll and TLS per element (poll 21.7% plus TLS 6.9%). Fix category: runtime-helper inlining (cached poll counter).
   - (~10%) The nested outer loop is not covered (a row put per i is cheap). The Julia port uses explicit 2-wide SIMD (see the port notes).
5. Estimate: an inlined `A` plus a stripped inner loop with a cached poll gives **about 0.5 to 0.8 s**. The poll and call-site fixes alone give about 3 s.
   Scratch experiment: a `double-array` version was **2x slower (9.3 s)**, for the same reason as nbody.

### nsieve: 2.67 s vs Julia 0.80 s (3.3x)

1. Native 2672 ms, 74 MiB. Interpreter 2823 ms (native is only 5% faster).
2. Coverage: `nsieve` is Tier-B. The inner loop strip `15..20` is admitted at compile time, but the **strip probe shows
   it refused at runtime 220,443,348 times** (every entry), because its entry guard requires `BENDER_ARRAY` and `flags`
   is a buffer. So the inner and outer loops both run in the generic `nx_1`. There are 6 VM exits and 1.96e9 native ops.
3. Profile: `nx_1` 26.2%, strip entry and refuse 19.8%, `bender_native_poll` 17.3%, `bender_native_buffer_put_fast` 16.5%,
   `bender_native_container_call_fast` 9.5% (`(flags i)` buffer read), `_tlv_get_addr` 5.3%.
4. Root causes:
   - (~55%) **Strips do not support buffer or byte receivers.** The strip entry fails 220M times and the loop falls back to the
     generic executor. Fix category: buffer and typed-vector element get/put in strips.
   - (~30%) The **outer loop** (`(= 1 (flags i))`, 41M+20M+10M iterations) is never stripped (nested-cycle). Fix category:
     whole-loop-nest regions.
   - (~15%) Poll and TLS, out-of-line put. Fix category: runtime-helper inlining.
   - Scratch experiments: with `array/new-filled` flags (strip admitted), the time is 2409 ms (only -10%) and RSS is 553 MiB, and the profile is
     then **`bender_gc_barrier` 33.9% plus `array_put_fast` 14%**, because every number store calls the barrier. With
     `byte-array` (tvec) it is 7453 ms, 2.8x slower.
5. Estimate: a buffer or byte strip, an outer-loop region and an inlined barrier and poll give **about 0.4 to 0.6 s**.

### merkletrees: 1.9 s vs Julia 0.74 s (2.6x)

1. Native 1904 ms (2095 under load), **738 MiB**. Interpreter **1640 ms (faster than native)**.
2. Coverage: only `main` (145 native ops) and `get-hash` (as a helper) are native. Recursive executors are refused:
   `make-tree` op `ldn` (load nil), `cal-hash` op `jmpnn`, `get-hash` and `check` "branch on non-boolean slot". `cal-hash`
   and `check` are refused Tier-A (param `any`). Telemetry: 327M interpreted dispatches, 30M calls, 15.0M allocations,
   480 MB requested, 2 majors.
3. Profile: `run_vm` 57.8%, `bender_fiber_funcframe` 6.5%, `bender_gcalloc_fast` 4.6%, sweep 4.0%, mark 3.9%,
   malloc/xzm about 7%, `bender_putindex` 1.7%. VM is 60%, GC and allocation 23%.
4. Root causes:
   - (~40%) **Recursive executor coverage gaps**: nil constants, truthiness branches on any value, `jmpnn`, array
     literal allocation. Fix category: recursive or boxed executor coverage of these ops.
   - (~30%) **Allocation and GC**: each `@[...]` node is a GC object plus a separately malloc'd data buffer (malloc and free
     at about 7%), and peak RSS is 738 MiB for a working set of a few tens of MB. Fix category: inline small-array storage and old-gen GC policy.
   - (~20%) **Executor-enabled VM tax**: the same image with `libbender-vm.a` takes 1731 ms vs 1993 ms with `libbender.a`. Fix
     category: zero-cost executor attach checks in the VM call and return path.
5. Estimate: the VM-tax fix gives about 1.6 s. Recursive coverage plus single-allocation arrays gives **about 0.7 to 0.9 s**.

### fannkuch-redux: 1.9 s vs Julia 0.83 s (2.3x)

1. Native 1895 ms, 5.8 MiB. Interpreter 2717 ms.
2. Coverage: `count-flips` and `fannkuch-core` are Tier-B (Tier-A is refused for loops). Strips are admitted for
   count-flips `2..7` and `14..22`, and for fannkuch-core `1..5`, `12..17` and `39..45`. Refused: `27..36` receiver-written, plus nested cycles.
   **13,492,902 VM exits**: `JOP_CALL_1` 9,864,101 (the `not` cfunction at fannkuch-core pc 28, because executors exit to the VM for
   any cfunction other than buffer/push-string) and `JOP_CALL` 3,628,800 (fannkuch-core → count-flips, helper-skip "body not
   translatable"). The short strips enter and exit 36M times in total. There are **177M barrier calls** for number stores.
3. Profile: strip `nxls_nx_1_14` 18.8%, `bender_gc_barrier` 17.9%, `bender_native_array_put_fast` 14.3%, `nx_2` 8.8%,
   `_tlv_get_addr` 6.9%, `run_vm` 5.4%, `nx_1` 5.2%, poll 3.6%, trampoline 3.4%.
4. Root causes:
   - (~45%) **Barrier and out-of-line put per number store, plus TLS.** Fix category: runtime-helper inlining.
   - (~25%) **VM exits for cfunction calls and executor→executor calls.** Scratch experiment: replacing `(not gen)` with
     `(= gen false)` takes the time from 1895 to **1638 ms (-14%)**. Fix category: native call edges (direct cfunction calls, and inlined
     `not` and core predicates).
   - (~30%) Short strips with high per-entry setup (an fpcr check, type guards, a poll view) and nested loops left in the generic executor.
     Fix category: whole-loop-nest regions.
5. Estimate: the barrier and put fix plus native calls gives **about 0.9 to 1.1 s**. With loop-nest regions, about 0.4 to 0.5 s.

### opensimplex: 1.9 s vs Julia 1.04 s (1.8x)

1. Native 1923 ms, 6.9 MiB. Interpreter 7684 ms.
2. Coverage: `contrib` and `noise2` are hinted but **refused Tier-A**: "slot s5 mixes unanalyzable
   double/unknown/u64ok/long" and "slot s2 mixes unanalyzable double/unknown". Reads of the global arrays `perm` and `GRAD`
   are untyped, and `math/floor` yields doubles that flow into `:long`-hinted params. They run as boxed helper bodies inside
   `pass-total`'s executor, whose inner loop strip is refused (call to `noise2`). VM exits are 12,433 (ADD, MULTIPLY and MODULO on
   int/u64 boxes in seed-perm, negligible).
3. Profile: helper `nx_hb_2` (contrib) 52.5%, `nx_hb_3` (noise2) 32.8%, `nx_4` 6.8%, `pure_math_cfun` 3.3%. Native
   executor code is 92%, all boxed.
4. Root causes:
   - (~70%) **No type inference for element reads of global mutable arrays, and for long/double mixing.** Fix
     category: type inference without hints (guarded element-type speculation, numeric widening).
   - (~30%) Helper calls block strip admission. Fix category: inline small pure callees into native loops.
5. Estimate: with typed `contrib`/`noise2` inlined into an unboxed loop, **about 0.3 to 0.5 s** (C is 233 ms).

### binarytrees: 1.8 s vs Julia 0.58 s (3.1x)

1. Native 1771 ms (1837 under load), **438 MiB**. Interpreter **1541 ms (faster than native)**.
2. Coverage: only `main` is native (145 ops). `bottom-up-tree` is refused as a recursive executor (op `ldn`) and as Tier-A
   (return not proven). `item-check` is refused (branch on a non-boolean slot; param unknown). Telemetry: 285M dispatches,
   30M interpreted calls, 15.0M allocations, 480 MB requested, 3 majors, 1 minor, 7 fiber minors.
3. Profile: `run_vm` 47%, `bender_fiber_funcframe` 8.7%, GC and allocation 28.8% (gcalloc_fast 4.9%, `_xzm_free` 4.7%, sweep
   3.3+2.5%, barrier 2.8%, mark 2.4%, malloc 2.2+1.9%), `cfun_array_new_filled` 1.5%.
4. Root causes:
   - (~40%) **Recursive executor coverage** (nil constants, truthiness branches, allocation ops).
   - (~35%) **GC and allocation**: two allocations per node (GC header plus malloc'd data), and old-gen collected too rarely
     (438 MiB peak vs about 22 MB live; see `docs/internals/tree-gc-memory-phase.md`).
   - (~15%) **Executor-enabled VM tax** (1531 ms with `libbender-vm.a` vs 1752 ms with `libbender.a`).
5. Estimate: the VM tax fix gives about 1.53 s. Recursive coverage plus single-allocation arrays and the GC policy gives **about 0.6 to 0.8 s**
   and RSS below 100 MiB.

### json-serde: 0.85 s vs Julia 1.07 s (Bender ahead)

1. Native 846 ms (935 under load), 96 MiB. Interpreter 889 ms.
2. Coverage: 7 Tier-B executors (skip-ws, parse-string, parse-number, parse-array, parse-object, push-string, main).
   `parse`, `serialize`, `serialize-into` and `format-number` are refused (param `any`). The strips are admitted but refused at runtime
   on string receivers: skip-ws 4,820,488 times and parse-string 1,020,102 times. There are **2.8M VM exits**: CALL 1.68M, GET 900K
   (push-string), MAKE_TUPLE 170K, MAKE_TABLE 40K. Interpreted dispatches are 44.5M and native ops 116M.
3. Profile: `run_vm` 18.7%, dtoa (`__quorem_D2A`, `__multadd_D2A`, `__dtoa`, `vfprintf`) about 19%,
   `bender_scan_number_base` 10.9%, GC (sweep, mark, clear) about 13%, executors 12%.
4. Root causes: number formatting and parsing (~35%; the port's 15/16/17-digit round-trip trial), VM-interpreted dispatch
   (~30%), GC (~15%), and strips that cannot take string or buffer receivers.
5. Already ahead of Julia. A native shortest-round-trip formatter plus string-receiver strips would give about 0.5 s.

### coro-prime-sieve: 0.20 s vs Julia 32.2 s (Bender far ahead; C 14.7 ms)

No native code: the closures inside `fiber/new` are refused (zero arity or untyped params). 11.6M interpreted
dispatches, and the profile is dominated by `bender_fiber_ctx_swap`. Native (197 ms) is 11% slower than the interpreter (177 ms), which is the
executor-enabled VM tax. Not a parity target.

## Cross-program ranking of general fixes

Savings are estimated wall-ms reductions against the current native times. Overlapping fixes are not additive. "Programs" counts
the programs where the fix is in the top 2 causes.

| Rank | General fix (category) | Programs (main) | Est. total saving | Notes |
|---|---|---|---:|---|
| 1 | **Unboxed native regions for whole loop nests.** Generalize strips across nested cycles, rewritten receiver slots and multi-exit loops, or let Tier-A loops resume via deopt and materialization at polls. This lifts the "loop requires resumable VM quantum polls" veto in effect. | nbody, spectral, nsieve, fannkuch, sha256, opensimplex (6) | **~25 to 30 s** (together with 2 and 3) | The structural root of the numeric gap: every hot numeric loop except a few innermost ones runs in the generic boxed executor. |
| 2 | **Integer typing**: unboxed int32/uint32/int64 ops, bit ops and shifts (`slim`, `bor`, `bxor`, `band`, `bnot`, shifts) in strips and kernels; integer `%`/`mod` without `fmod`; exact int64 multiply. | sha256, lru, opensimplex (3) | ~12 to 15 s (sha256 dominates; lru `fmod` about 2.9 s) | sha256 cannot approach Julia without it. |
| 3 | **Inline small pure callees into native loops** (or unboxed calls to Tier-A kernels from strips). | spectral, sha256, opensimplex, fannkuch, lru (5) | included in 1; about 3 to 5 s on its own | Calls are the commonest strip refusal (`op-push2`/`call`). |
| 4 | **Runtime-helper inlining in generated code**: skip the barrier call for immediate stores, inline the array get/put fast path, poll via a cached counter (no `_tlv_get_addr` per back-edge or call), drop the per-call `buffer_push_string_ready` and `pure_cfun` probes. | nbody, fannkuch, spectral, nsieve (4) | **~6 to 7 s** | Cheapest big win. Barrier, put, poll and TLS are 28 to 47% of samples in these programs. |
| 5 | **Table/hash policy**: rehash headroom and tombstone reuse, a faster numeric-key hash and probe. | lru (1) | **~4 to 5 s** | Rehash is 29% of lru samples; small and local fix. |
| 6 | **Native call edges**: executor→executor calls without a VM round trip; direct calls to arbitrary cfunctions (`not`, etc.) from executors. | nbody (8M), fannkuch (13.5M), lru (10M), json (1.7M) (3 to 4) | ~1.5 to 2.5 s | Measured: removing the `not` exits alone saves 14% on fannkuch. |
| 7 | **Recursive and boxed executor coverage**: `ldn`, truthiness branches on any value, `jmpnn`, array and table allocation ops, table and keyword get/put. | binarytrees, merkletrees, lru, json (4) | ~1.5 to 2.5 s | Tree programs are 47 to 60% `run_vm`. |
| 8 | **GC and allocation**: one allocation for small arrays (no separate malloc'd data), old-generation policy, and an alloc fast path. | binarytrees, merkletrees, lru (3) | ~0.7 to 1.2 s, plus RSS 438/738 MiB → <100 MiB | See tree-gc-memory-phase.md. |
| 9 | **Executor-enabled VM tax** on interpreted call and return (+14 to 16%). | binarytrees, merkletrees, coro (lru, json) | ~0.5 to 0.6 s | Makes native slower than the interpreter today. It should be cheap to remove (a per-def flag test). |
| 10 | **Type inference without hints**: element types of global arrays, long/double widening, guarded speculation. | opensimplex, lru (2) | ~1 s (enables 1 and 3 there) | |
| 11 | Shortest round-trip number formatter and faster `scan-number`. | json-serde | ~0.3 s | Already ahead of Julia. |
| 12 | Startup | none | 0 | 9 ms. |

**Recommended order.**

1. Fix 9, the VM tax, so that native is never slower than the interpreter. It is small.
2. Fix 4, runtime-helper inlining. It is cheap and gives about 6 s across 4 programs.
3. Fix 5, the table policy. It is cheap and gives about 4 s on lru.
4. Fix 6, native call edges, including inline `not` and core predicates.
5. Then the main project: 1, 2 and 3 together, an unboxed loop-nest region compiler with int32/int64 typing and
   small-callee inlining, followed by 10. This closes most of the sha256, nbody, spectral, nsieve, fannkuch and
   opensimplex gaps.
6. Last, 7 and 8 for the allocation-heavy tree programs, together with the Phase 5 GC work.

Steps 1 to 4 alone should cut the suite total from about 58.4 s to about 45 s. Step 5 is what reaches Julia-class times.
Excluding coro, the projected suite total is about 8 to 10 s, against Julia's 9.0 s for the same 10 programs.

## Port notes (report only; no ports changed)

- **nsieve**: The Bender port, like the C one, clears from `2i` and scans the full range. The Julia port (vendored PLB) clears from
  `p*p`, stops at `isqrt`, and uses a `BitVector` plus `count`, so it does substantively less work.
- **spectral-norm**: The Julia port uses explicit 2-wide SIMD (`llvmcall` packed `fdiv`) and computes `v/A` rather than
  `v*(1/A)`. The Bender port computes `1.0/(...)` and then multiplies (one extra op per element).
- **sha256**: The Bender port emulates uint32 with signed int32 and doubles: `wrap` is a `mod` by 2^32, a logical shift is
  an arithmetic shift plus a mask-table lookup, and `rotr`/`lsr` are separate calls. This is forced by the missing uint32 ops, but it
  multiplies the op count relative to Julia's `UInt32`.
- **lru**: The LCG is split into 16-bit halves with three `%` (`fmod`) because there is no int64 arithmetic. Records are
  keyword tables and 4-slot arrays instead of structs. Eviction deletes via `put nil`, which is the tombstone-heavy path.
- **json-serde**: `format-number` tries `%.15g`, `%.16g` and `%.17g` with a `scan-number` round trip each, so up to 3
  formats and 3 parses per non-integer. Parsers allocate a fresh `[value next-index]` tuple per value. The program prints both full
  serializations rather than md5 digests (more output bytes than the other ports).
- **opensimplex**: `noise2` passes `math/floor` doubles into `contrib`'s `:long`-hinted params. This hint/value
  mismatch contributes to the Tier-A refusal.
- **coro-prime-sieve**: Bender fibers without channels or a scheduler vs Julia Tasks and Channels. Not equivalent work (as
  the README notes for other languages); the huge Bender lead is structural.
- binarytrees, merkletrees, nbody and fannkuch-redux mirror the reference algorithms and look reasonable.

## Raw artifacts

- `/private/tmp/gapwork/<prog>/`: `app`, `app-tel`, `app-x`, `app-probe`, `aot.log`, `diag/aot.log`, `work.json`,
  `sample-app.txt`, `plain/` (plain AOT images for binarytrees, merkletrees and lru).
- `/private/tmp/gapwork/exp/`: scratch port variants (nsieve array and byte-array, fannkuch without `not`, nbody and spectral
  with f64 tvecs) and their builds.
