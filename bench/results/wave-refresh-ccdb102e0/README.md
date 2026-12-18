# Million-hop trampoline wave: fresh cross-runtime comparison

AI-run against Bender `ccdb102e0`. 1,000,000 hops, 5 rotated sequential blocks, one fresh process per launch. Check-size runs are excluded. This is a local screen, not a quiet-host ranking.

Pre-launch one-minute load ranged **3.49–5.45**; memory-pressure free indicator was **28–42%**. First swap reading: `total = 13312.00M  used = 12552.81M  free = 759.19M  (encrypted)`. Last: `total = 13312.00M  used = 12420.44M  free = 891.56M  (encrypted)`.

| Runtime | Passed | Spawn ms | Handoff ms | In-process total ms | Process wall ms | Peak RSS MiB |
|---|---:|---:|---:|---:|---:|---:|
| bender-fibers-off | 5/5 | 1,617.000 | 726.000 | 2,344.000 | 2,614.872 | 1,715.172 |
| bender-fibers-auto | 5/5 | 1,556.000 | 928.000 | 2,369.000 | 2,584.991 | 1,703.641 |
| bender-procs-local | 5/5 | 2,029.000 | 645.000 | 2,834.000 | 3,137.233 | 1,731.547 |
| bender-procs-routed-11 | 5/5 | 5,302.000 | 1,129.000 | 6,629.000 | 6,691.801 | 1,933.859 |
| go | 5/5 | 1,463.000 | 879.000 | 2,343.000 | 2,402.224 | 2,561.812 |
| erlang | 5/5 | 1,477.000 | 1,466.000 | 2,952.000 | 3,116.162 | 1,926.109 |
| rust-tokio | 5/5 | 214.000 | 475.000 | 690.000 | 713.514 | 1,437.531 |
| python-asyncio | 5/5 | 4,311.000 | 19,258.000 | 23,506.000 | 23,808.816 | 2,241.516 |
| ruby-fiber | 5/5 | 6,459.000 | 3,127.000 | 9,935.000 | 10,250.753 | 1,203.656 |
| bender-fibers-plain-aot | 5/5 | 1,331.000 | 495.000 | 1,820.000 | 2,234.197 | 1,785.891 |
| bender-fibers-native-aot | 5/5 | 1,348.000 | 709.000 | 2,113.000 | 2,374.144 | 1,739.469 |

Each cell is a median of valid launches; phase medians need not sum.
An exact output is required; failed or guarded launches remain in the CSV.
Whole-process time includes startup and teardown. In-process time excludes both.
This serial dependency chain compares scheduling and channel/mailbox choices,
not parallel throughput or identical implementations.

- Go uses `GOMAXPROCS=1`; Erlang uses `+S 1:1`.
- Rust uses current-thread Tokio; Python asyncio and lazy Ruby fibers can do initial work during handoff.
- Bender fibers are VM-local; actor rows use either one VM or 11 requested worker lanes.


## Build and JIT audit

| Offline artifact | Build ms |
|---|---:|
| go | 556.855 |
| erlang | 281.228 |
| rust-tokio | 2,281.027 |
| bender-fibers-plain-aot | 277.638 |
| bender-fibers-native-aot | 440.898 |

The separate source-auto audit reported `0` compiled units and `0` JIT entries. Its timing is not scored.

See [reproduction and historical scope](../../cross-runtime/README.md).
