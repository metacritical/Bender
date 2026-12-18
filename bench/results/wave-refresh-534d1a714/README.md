# Million-hop trampoline wave: fresh cross-runtime comparison

AI-run against Bender `534d1a714`. 1,000,000 hops, 5 rotated sequential blocks, one fresh process per launch. Check-size runs are excluded. This is a local screen, not a quiet-host ranking.

Pre-launch one-minute load ranged **3.60–5.63**; memory-pressure free indicator was **25–45%**. First swap reading: `total = 12288.00M  used = 11877.31M  free = 410.69M  (encrypted)`. Last: `total = 13312.00M  used = 12488.44M  free = 823.56M  (encrypted)`.

| Runtime | Passed | Spawn ms | Handoff ms | In-process total ms | Process wall ms | Peak RSS MiB |
|---|---:|---:|---:|---:|---:|---:|
| bender-fibers-off | 5/5 | 2,051.000 | 630.000 | 2,687.000 | 2,940.937 | 1,739.828 |
| bender-fibers-auto | 5/5 | 1,961.000 | 752.000 | 2,514.000 | 2,751.438 | 1,755.750 |
| bender-procs-local | 5/5 | 2,067.000 | 488.000 | 2,783.000 | 3,074.650 | 1,747.391 |
| bender-procs-routed-11 | 5/5 | 5,450.000 | 1,437.000 | 7,075.000 | 7,158.040 | 1,714.031 |
| go | 5/5 | 1,556.000 | 876.000 | 2,346.000 | 2,404.975 | 2,454.047 |
| erlang | 5/5 | 1,509.000 | 1,482.000 | 2,995.000 | 3,169.220 | 1,715.422 |
| rust-tokio | 5/5 | 236.000 | 651.000 | 878.000 | 904.511 | 1,436.625 |
| python-asyncio | 5/5 | 4,689.000 | 19,461.000 | 24,291.000 | 24,613.684 | 1,966.719 |
| ruby-fiber | 5/5 | 6,476.000 | 3,361.000 | 9,837.000 | 10,137.038 | 1,204.969 |
| bender-fibers-plain-aot | 5/5 | 1,953.000 | 466.000 | 2,466.000 | 2,694.777 | 1,776.281 |
| bender-fibers-native-aot | 5/5 | 1,987.000 | 490.000 | 2,461.000 | 2,698.042 | 1,775.859 |

Each cell is a median of valid launches; phase medians need not sum.
An exact output is required; failed or guarded launches remain in the CSV.
Whole-process time includes startup and teardown. In-process time excludes both.
This serial dependency chain compares scheduling and channel/mailbox choices,
not parallel throughput or identical implementations.

- Go uses `GOMAXPROCS=1`; Erlang uses `+S 1:1`. Rust uses current-thread Tokio.
- Bender fibers are VM-local; actor rows use either one VM or 11 requested worker lanes.
- Python asyncio and lazy Ruby fibers can do initial work during handoff.


## Build and JIT audit

| Offline artifact | Build ms |
|---|---:|
| go | 613.837 |
| erlang | 232.538 |
| rust-tokio | 2,583.846 |
| bender-fibers-plain-aot | 257.636 |
| bender-fibers-native-aot | 331.835 |

The separate source-auto audit reported `0` compiled units and `0` JIT entries. Its timing is not scored.

See [reproduction and historical scope](../../cross-runtime/README.md).
