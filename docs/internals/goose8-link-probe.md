# Goose #8 Form A: native record link probe

**AI-authored evidence (2026-12-15). Decision: keep Form A deferred.** After
Records step 9 C1–C5, the generated tree code has direct field reads and inline
record births. The available evidence does not establish a cycle gain from
narrowing the links. The [Goose #8 gate](goose-narrow-index-links-design.md#7-gate-and-kill-criteria)
requires at least **4% fewer cycles** (median of five on a quiet host) and
**2% fewer retired instructions** on the same generated record row. This gate
is unmeasured; there is no measured result on which to close Form A.

## Generated code

Source base: `baa58271b`. The two step-10 record sources are tracked under
`bench/micro/extended/{binarytrees,merkletrees}/bender/`. The probe reused the
native-executor build at `/private/tmp/bender-cluster2/build`, whose binary
reported `1.43.0-dev-9a02b1eee` while the checkout was at `fc16c99a6`. The tree
sources and record-specific emitter/runtime modules match across those revisions
and the source base. The smoke test used Apple Clang 21 on Darwin arm64
(Apple M2 Pro).

| Record row | Emitted code | Current layout on this build |
|---|---|---|
| `binarytrees-records` | `bottom-up-tree` and `item-check` are light executors. `nf_2` (`item-check`) has three guarded link loads at bytecode PCs 1, 3 and 5 (`:l`, `:l`, `:r`). | Two `:value` slots at payload offsets 0 and 8; 16-byte payload, 32-byte slab slot. |
| `merkletrees-records` | `make-tree`, `cal-hash` and `check` are light executors. The child loads are at PCs 9/10 in `nf_2` (`cal-hash`) and 7/10 in `nf_4` (`check`). | All four fields are `:value`. `:hash`/`:value` are at 0/8 and `:left`/`:right` at 16/24; 32-byte payload, 48-byte slab slot. |

The light-frame reads use an abstract tag check, keyword identity and a masked
record-header guard, then `memcpy(..., sizeof(Bender))`. The fallback and
`nf_poll` are still present; recursive calls still have native frame
entry/exit. Both constructors emit keyed admission, an inline young allocation
with boxed birth stores, and a runtime constructor fallback. These are emitted
paths; the depth-10 stdout checks do not measure their dynamic shares.

`src/core/gc_internal.h` starts the slab classes at 32 and 48 bytes. With the
current 16-byte header, changing only the two links would give logical node
sizes of 24 and 40 bytes, which would still round to 32 and 48 in the existing
classes. The compact comparison needs real 24/40-byte slot strides. Those
strides do not give 16-byte alignment for every target; the design's `>> 4`
codec cannot be used with them as written. An 8-byte-unit codec, as in the old
C probe, would need a bounded arena of at most 32 GiB with zero reserved for nil,
or a different encoding that covers the full arena. Check every eligible target
for representability before admitting the narrow layout.

## What the receipts establish

- [Records step 9 §8](records-step9-design.md#8-implementation-status-agent-implemented-2026-12-14)
  reports same-record, depth-16 instruction counts before and after C1–C5:
  16.39 G → 11.78 G for binarytrees and 28.54 G → 17.29 G for merkletrees.
  The available local `/private/tmp/r9w/rem-2.txt` agrees at that precision;
  `remeasure.sh` retained instructions and RSS from interleaved runs. Both arms
  used wide links. These figures show the effect of the native record changes
  as a group and cannot bound the cycle effect of link width.
- [Goose #8 §1.3](goose-narrow-index-links-design.md#13-the-ceiling-at-native-speed-a-c-layout-probe-m)
  reports about 6% fewer cycles for C24 versus R32 in a standalone C workload
  with a bump allocator and per-tree reset. Its instruction count went
  **up** (12.16 G → 12.24 G). That probe does not execute Bender's generated
  frames, record guards, allocator or collector. The earlier array-versus-record
  Bender run (§1.2) changes the container representation as well as its size.

The probe did not collect benchmark cycle counts. `time -l /usr/bin/true`
confirmed the host exposes the cycle and instruction counters.

## Reproduce the generated-code and stdout checks

Run from this repository with a prebuilt native-executor Bender, its matching
headers and `libbender.a`, the corresponding tools checkout, a C compiler and a
writable temporary directory. `built` below is the checkout containing those
artifacts. The command emits and links two small images and runs them once at
depth 10; it does not rebuild Bender or time the rows.

```sh
set -eu
ext="$PWD/bench/micro/extended"
built=/private/tmp/bender-cluster2
out=$(mktemp -d "${TMPDIR:-/tmp}/goose8.XXXXXX")
export BENDER_TOOLS="$built/tools" BENDER_NO_PROFILE=1 BENDER_JIT=off
export BENDER_LANES=0 BENDER_NUM_THREADS=1
cd "$built"
./build/bender -v
for row in binarytrees merkletrees; do
    img="$out/$row"
    ./build/bender --no-jit --aot "$ext/$row/bender/$row-records.ben" \
        --native --no-auto-pgo -c -o "$img" >"$img.log" 2>&1
    cat "$img-native/native-executors.txt"
    grep -nE 'bender_record_native_bind\(|bender_native_young_record\(|BENDER_RECORD_SST_HIT\(' \
        "$img-native/native.c"
    cc -std=c99 -O2 -fno-fast-math -ffp-contract=off \
        -DBENDER_AOT_NATIVE_INIT -DBENDER_NATIVE_TELEMETRY=0 \
        -Ibuild -Isrc/include -iquote src/core -Isrc/conf \
        "$img.c" "$img-native/native.c" build/libbender.a -lm -ldl -lpthread -o "$img"
    "$img" 10 >"$img.stdout"
    cmp "$img.stdout" "$ext/$row/expected/10_out"
done
```

Both comparisons passed byte-for-byte. No new runner or Make wiring is needed
for this inspection. The existing `make test-native-record` and
`make test-record-fast` are record correctness gates; `records-compare.sh`
compares source representations and reports instructions/RSS, so it cannot
substitute for the Form A test.

## Measure the gate when a narrow prototype is available

1. Start with `binarytrees-records` at depth 16. Use one source revision and
   identical compiler/runtime build settings. Give the wide and narrow arms
   the **same checked nil-or-Node field semantics**. Keep the wide arm's boxed
   links in 32-byte slots and the narrow arm's encoded links in 24-byte slots.
   Also run a padded narrow control in 32-byte slots with the wide arm's GC
   charge. Wide versus padded isolates the representation cost at constant
   slot stride and charge; padded versus compact includes the density and
   resulting GC changes. Use the same enabled class table in all three arms. For a second
   row, mirror the comparison with 48/40-byte slots on `merkletrees-records`;
   keep `:hash` and `:value` unchanged across arms.
2. Use the same AOT and execution flags as above, force arena on for the
   comparison, and keep record guards, frame entries, polls, roots and fallbacks
   equivalent. Make native and VM reads/stores, constructor fallback and GC
   tracing use the selected descriptor layout. Check expected stdout at depths
   10 and 16. In separate diagnostic runs, verify the actual slab strides,
   arena and layout selection, native path hits, and identical logical work;
   record allocation/collection counts to explain any pacing difference. Keep
   verification and instrumentation off in the counter runs.
3. On an otherwise quiet host with working counters, warm up each image, then
   interleave five runs per arm, varying the order and retaining each raw
   `time -l` `cycles elapsed` and `instructions retired` value (or equivalent
   process-scoped PMU counters). Verify the output on every run. Report each
   arm's medians, paired deltas and spread. Apply both thresholds to
   `1 - median(compact) / median(wide)` for the same row; if the result is
   sensitive to run order or noise, repeat before deciding. RSS and diagnostic
   GC counters help attribute the result but do not count toward the gate.
4. Qualify new size classes separately with wide links and compare against the
   stock class table (the design allows at most +1% instructions on any
   non-record row). Verify wide fallback with arena off and identical logical
   marshal bytes across layouts, as required by the design.
