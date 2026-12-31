# AI-authored typed-vector per-access inline experiment

Perf-size outputs match all three checked-in performance oracles byte-for-byte. Telemetry matches the e7aa0e37f native-on baseline exactly:

| Program | Native entries | Boundary exits |
|---|---:|---:|
| nbody | 65,276,427 | 54,723,649 |
| spectralnorm | 18,242,516 | 41 |
| fannkuch | 18,857,227 | 3,628,801 |


## Load-caveated measurements

Apple M2 Pro/macOS arm64, native-on, no auto-PGO, perf inputs 5,000,000 / 5,500 / 10. Three alternating pairs used baseline e7aa0e37f tools and current tools, both linked to the rebuilt shared runtime; this isolates emitter changes, not a pristine-runtime historical comparison. Pair-start one-minute loads were 23.17, 24.73, 23.05. Pair 1 overlapped preliminary measurement/telemetry processes; subsequent pairs had no overlapping agent-owned benchmark run. This shared-host data is advisory, not a controlled speedup claim. Each pair's outputs matched, and final outputs matched checked-in perf oracles.

| Program | Historical e7 native-on | Paired baseline seconds | Current seconds | Baseline/current medians |
|---|---:|---|---|---|
| nbody | 14.871 | 19.30, 14.25, 13.88 | 20.04, 12.50, 12.30 | 14.25 / 12.50 |
| spectralnorm | 28.986 | 38.13, 30.37, 27.38 | 35.36, 27.21, 26.84 | 30.37 / 27.21 |
| fannkuch | 4.770 | 4.47, 4.20, 3.92 | 3.37, 3.98, 3.47 | 4.20 / 3.47 |

## Design

This patch optimizes the existing default-off `BENDER_NATIVE_TVEC=1` executor path. Values remain boxed. It is not the §5.3 region-local unboxing/strip-mined-poll design; native division remains unchanged.

The emitter embeds shared internal layout, index, load and store headers, avoiding an installed-C-header dependency. Integer magnitude/range and fractional checks and binary32 overflow conversion are shared with VM conversion code. NaN-bearing loads still use the exported safe wrapper. Unsupported accesses refuse before mutation and retain the original generic boundary path. Commit-probe builds retain their existing exported store helper.

Receiver caching is deliberately conservative: parameter slots with no definitions anywhere in an effect-free opcode whitelist are checked on every native entry, before arbitrary-PC dispatch. Calls, allocations, unknown operations and far moves reject caching for the entire function. Only the header pointer is cached; payload pointers are reacquired per access. Bounds remain checked per access. As clarified by the orchestrating agent, this scope intentionally retains the per-access kind switch: the entry check validates the kind range; kind-specialized loop bodies belong to the later §5.3 region step. Caching applies to loads; stores retain their per-access receiver checks.

Focused fixture `test/native-tvec-access.sh` passed after inline lowering and receiver caching, including its VM differential in both flag modes and dot-loop exit census. `test-callgraph-golden`: 492 cases byte-identical against HEAD. All nine original benchmark `native.c` files matched baseline tools with the flag off. No full-suite claim is made.

Both test-only inline mutation switches (fraction truncation and omitted upper bounds) produced native-on output differences versus the VM oracle, also with ASan-instrumented generated C. Sanitizer stack-switch issue-189 warnings were removed before comparing bodies; these checks detect semantic changes, not a claimed ASan memory diagnostic (small vector allocations have padding).

Final arm64 dot executor disassembly: f64 read successful path executes 34 instructions from cached-header null check at 0x10000550c through boxed-slot store at 0x100005868, including kind dispatch and the call instruction to `bender_wrap_number_safe` (excluding that callee's body). There is no `tv_load`, `tv_inline_get_receiver`, or `tv_try_load` call/symbol in the final image. The payload portion itself is two loads plus a branch to safe wrapping. This is still much more than a handful because exact boxed-index validation and per-access kind dispatch remain. Addresses refer to the focused fixture image and are not stable ABI.
