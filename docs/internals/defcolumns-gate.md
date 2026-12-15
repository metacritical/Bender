# Packed columns: stop at the library gate

The AI-authored prototype and matched runner are preserved at `3aca790ca`
on `cluster2/integration`. The [design's section 11](defcolumns-design.md#11-measurement-plan-and-kill-criterion)
stops the library and its dependent index pools (#8 Form B) if any
required VM criterion fails. Use explicit typed vectors for structure of
arrays. The prelude hook, install paths and library are excluded from the
integration candidate.

## Evidence

AI-run on Darwin 25.6.0 arm64; one worker, lanes off, no JIT or profiling.
The runner verified all 36 check samples against byte oracles across the
VM and native AOT. The VM bench measurements below are medians of three
fresh processes per case. No elapsed-time claim is made.

| Criterion | Observed | Required |
|---|---:|---:|
| `push!` / direct typed append, retired instructions per row | 41.858× | ≤2.5× |
| Direct feature builder / records, retired instructions | 1.686× | ≤0.90× |
| Direct feature builder / records, peak RSS | 1.039× | ≤1.00× |

The single-column builder took **15,042.97** instructions per appended row
versus **359.38** for `tvec/set` plus a count increment. Each estimate
subtracts the empty-process median from the 200,000-row median and divides
by 200,000. Capacity was exact. The generic path still unpacks arguments,
checks the builder, validates each field through a protected scratch
write, then copies the staged values and updates the count. This includes
the cost of preserving row atomicity and precise errors without growth.
These measurements do not isolate each component.

For 32,000 variable-width string rows and 12 update passes, the direct
builder used 2,821,562,130 instructions and 33,095,680 bytes peak RSS;
records used 1,674,004,181 and 31,866,880. Raw typed vectors used
1,658,407,767 and 23,789,568. Converting records after construction used
3,888,114,870 and 92,258,304. The comparison includes encoding every row
and checking the entire payload. A faster numeric inner loop alone cannot
resolve the independent append failure.

The later allocator witness at `36fdc6e7c` passed 120/120 checks per
arena. Frozen packed storage held at 88 minor stamps and 13,045 live
blocks after a major at both 10 and 1,000,000 rows, with peak RSS below
40 MiB. This checks GC scaling of the result; construction still failed
the independent limits above. The full experiment is preserved on
`cluster2/integration` through `c8c0761c5`.

## Reproduce

Use a fresh checkout of `3aca790ca`, macOS with `/usr/bin/time -l`
instruction counters, Python 3.10+ and a host C compiler. The runner,
fixtures and oracles are tracked there under `bench/micro/columns/`.

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
make -s NATIVE_EXECUTORS=1 test-columns-panel </dev/null >build/check.json
make -s NATIVE_EXECUTORS=1 test-columns-panel ARGS='--size bench --mode vm --suite push --repeats 3' </dev/null >build/push.json
make -s NATIVE_EXECUTORS=1 test-columns-panel ARGS='--size bench --mode vm --suite feature --repeats 3' </dev/null >build/feature.json
```

Check `limits[].passed` in the bench receipts; command success only
certifies valid measurements. The measured executable's SHA-256 was
`5c31f8be5897628609cc15b3d72c96da1fa6b23caec1ab651d40c63af89557f0`.
