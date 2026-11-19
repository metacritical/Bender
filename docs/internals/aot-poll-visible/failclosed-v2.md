# Fail-closed correction and fresh cohort — v2

AI-authored correction after Luna's independent review. The old `/tmp/poll-visible-h9rpz5rt` cohort is **superseded and was never cleared for timing**. Terra confirmed no timed trials had started and released the host before corrected builds.

## Actual defect and correction

V1 generated `BenderNativePollView nxpv_;` then ignored accessor status. Invalid ABI version/size rejects without writes (necessary to avoid overwriting an unknown caller allocation), so an uninitialized pointer could be inspected. Corrected generated clones use:

```c
BenderNativePollView nxpv_ = {0};
if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,
                            sizeof nxpv_, &nxpv_))
    nxpv_.auto_suspend = NULL;
```

Both complete initialization and status handling are intentional. Even an alternate incompatible accessor that writes poison then returns failure cannot enable the view. Existing accessor never writes on wrong version/size/null. Header documents both contracts explicitly. No change to underlying polling algorithm, default helper or runtime VM layout.

## Forced generated fallback, not only unit rejection

`test/native-poll-executor.c` compiles the **actual emitted visible clone** with three forced accessor modes:

1. Call actual accessor with wrong version; rejects without writes.
2. Call actual accessor with wrong size; rejects without writes.
3. Write deliberately invalid nonnull pointers, return failure; caller must honor status and invoke old helper rather than dereference poison.

Wrapper asserts the *whole generated view* is zero-initialized before each accessor call. Full generated executor comparisons check return kind/PC, every semantic slot payload bit, quantum remaining and six telemetry deltas against control. `native-poll-visible.c` surrounds poisoned view storage with canaries and proves wrong version and sizes0/sizeof±1 touch **no bytes**.

Green `/tmp/poll-failclosed-tests.log`, evidence `/tmp/poll-failclosed-tests-UM7lCAii/poll-visible-RcTUdLPA`: five configurations (normal, nointerrupt runtime, nointerrupt client, unsupported client atomic backend, ASan/UBSan). Each passes167core plus canary/mutation/thread/reinit cases, ordinary generated path394comparisons, and **each** forced mode394comparisons. Nointerrupt runtime uses34finite-PC0comparisons per mode because arbitrary synthetic loops need not terminate when interruption is disabled. No synthetic nointerrupt timeout is counted as a runtime failure or pass.

Default golden492cases byte-identical `/tmp/poll-failclosed-golden.log`; corrected opt-in full native executor matrix `/tmp/poll-failclosed-native.log`. Original alternate stdatomic runtime compile blocker remains disclosed in README; no unsupported portability claim added.

## Fresh frozen cohort, pending independent clearance

Manifest `manifest.json` now states `revision: failclosed-v2`, `supersedes_scratch: /tmp/poll-visible-h9rpz5rt`, and `cleared_for_timing:false`. Scratch **`/tmp/poll-visible-failclosed-qyj_t6t8`** contains all fresh binary/image/native/probe artifacts. Matched runtime/image/flags per pair, output parity and activation reverified:

| Workload | Arm | SHA-256 | PC0/resume entries |
| --- | --- | --- | --- |
| PBM N1600 | control | `9e8c5de3fe48e04475168d8141a82f58b255211175e198fb4ea0fa1e90d4f6eb` | 2,560,000 / 306,388 |
| PBM N1600 | visible | `e11415d70d7a2a499f55db053fea7c00b6eda6458ae7f2fc2ed6b0d449f12c6b` | 2,560,000 / 306,388 |
| Existing reduction 1e6 x32 | control | `880e5d0c561bbdbe373079f023ffd19f715a20224220ffab052771e8190bb581` | 37 / 160,804 |
| Existing reduction 1e6 x32 | visible | `81e1d6860f727116a58cd1707a5e9b72ddeb0b7acf44fc290a46dd27c8269c35` | 37 / 160,804 |

## Changed linked paths

Fresh PBM visible `_nx_1_pc0`:

- `0x100001bec`: store two null pointers; `0x100001bf0`: store third null pointer.
- `0x100001c00`: accessor call; `0x100001c04`: branch on success; failure `0x100001c08` explicitly nulls enable pointer.
- Full semantic frame stores `0x100001dfc..0x100001e14` precede view-null branch `...e1c` and atomic autosuspend word load `...e24`.
- Quantum load `...e38`, remaining load/sub/store `...e44..e4c`, signed decision `...e50..e54`; same mutable polls, no repeated TLS/helper on supported hot branch.
- Null view branches to original helper at `0x100001ccc`, helper call `0x100001cd8`. No unsafe pointer dereference on rejection. Cold fallback remains, as required.

Fresh full listings and per-clone `nx_<id>_pc0.asm` are beside binaries. Mandatory stores, view acquisition, condition branch, null fallback and code-layout/register effects remain part of the intervention. No timing result or pure-TLS percentage is claimed here. Independent Luna/parent review must clear v2 before Terra times it.
