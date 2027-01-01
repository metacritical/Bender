# Stage 1 recommendation update · 30 December 2026

AI-authored by OpenAI GPT-6.3 Astra in response to the user's request
for an updated recommendation. This supplements the [accepted SSA
design](wpo-progressive-typed-ssa.md) and [performance assessment,
sections 7–10](wpo-performance-report.md). Both remain unchanged.

**Keep Stage 1 as the default. Prioritize removing work from hot loops
and their callers.** The strongest repeatable improvement came from
proving that a loop overwrites an entire array. The latest arithmetic
experiment reached millions of operations, yet left the main loops
about the same size and took about the same time. Keep Stage 2, the
new signed-array policies and the loop experiments opt-in.

## Follow-up on 31 December 2026

The [direct ARM64 comparison](../benchmark-legacy.md#arm64-code-generation)
measures functions whose physical bodies actually ran. Keep generated
C with an optimizing compiler as the production choice. Use the direct
path to test changes to proof propagation, guard placement and register
assignment. The [libtcc experiment](../building.md#experimental-libtcc-builds)
answers a separate packaging question. The application measurements
below retain their original revisions and controls.

## What improved

These are whole-process medians in milliseconds on macOS ARM64.
Each row compares two builds from one experiment. The rows use different
revisions and switches; their gains cannot be combined.

| Application | Control → candidate | Reduction | Evidence and remaining gap |
|---|---:|---:|---|
| [Fannkuch 10](../benchmark-archive.md#complete-array-initialization) | 640.561 → 436.977 | 31.8% | At `61a70f58d`, the signed helper alone took 557.315 ms. Proving complete initialization saved a further 120.338 ms and won all eight blocks against each control. C took 177.354 ms. Target: 250 ms. |
| [N-body 5 million](../benchmark-archive.md#decoding-integer-bounds) | 709.662 → 686.547 | 3.3% | At `6649c8d50`, integer bounds decoding won 11/12 pairs. Target: 400 ms. |
| [K-nucleotide, FASTA 400,000](../benchmark-archive.md#guarded-updates-on-existing-string-keys) | 1,846.146 → 1,248.634 | 32.37% | At `ca84c0633`, guarded hits won all eight pairs against ordinary WPO and lookup reuse (1,800.876 ms). C took 215.256 ms. Target: 600 ms. |
| [Takr](../benchmark-archive.md#stage-1-mutual-recursion) | 1,482.12 → 559.95 | 62.2% | At `c376c0929`, raw mutual calls still took 9.19 times C time. SBCL took 212.59 ms and Chez 225.68 ms. |

The Fannkuch result repeated: the first run fell from 634.254 to
436.337 ms. At size 7 the repeat took 10.124 ms versus 9.960 ms for
signed storage alone and won just 3/8 blocks. A general selection policy
needs evidence across sizes and unrelated programs.

For a broader comparison, the [28-workload serial panel](../benchmark-archive.md#serial-panel-at-6a754c702)
found a **2.34%** geometric-mean reduction with ordinary WPO versus
Native. Nineteen medians fell, eight rose and one tied. WPO still took
**2.36 times C time**. Load warnings affected both sides. The original
35-workload target needs its own rerun. The earlier load-imbalanced
28.89% estimate remains unsuitable for a compiler speedup claim.

## Why the next work changes

At `2a0beccff` the 14-entry census verified 57 of 88 bodies and 4,203
SSA rows, up from 56 and 4,043 at `05d795ddf`. Capturing opaque VM
constants added a `revcomp` body. The optional local plan still selected
43 arithmetic operations; the census found no complete application
machine frame emitted. The [capability review](wpo-stage1-coverage.md)
remains **6 implemented, 15 partial and 4 open**.

The [call census](wpo-stage1-coverage.md#call-selection-in-the-14-application-entries)
at `0cabc6236` brought coverage to 63 of 88 bodies. All 53 known
lexical calls still had targets with unknown effects and used the boxed
interface. The other 469 calls used generic dispatch. This makes a
strong case for distinguishing what the compiler can prove about a
normal result from what the callee may do before returning.

[Separate probes](../benchmark-archive.md#guarded-arithmetic-inside-raw-loop-strips-at-2a0beccff)
at the timed input sizes counted 87 million guarded
operations in N-body `advance` and 51.2 million across spectral norm
`Au` and `Atu`. Ordinary WPO already used raw arithmetic. The two main
linked `advance` helpers remained 911 and 1,089 instructions, and the
outer `Au` helper remained 725. These are static symbol sizes.
N-body 300,000 went from 54.120 to 54.762 ms (1/6 wins); spectral norm
800 went from 37.554 to 37.392 ms (3/6). Fannkuch 9 executed zero
selected strip operations. There is no reliable win here. Forcing inline
deoptimization still allowed some strip arithmetic to run.

The [next experiment](../benchmark-archive.md#moving-index-checks-to-loop-entry),
`f9dd217f1`, moved proven index checks to loop
entry. The full-overwrite helper alone took **432.198 ms** on Fannkuch
10, versus **435.453 ms** with the new bounds policy (1/8 wins).
Both committed 3,628,791 calls in separate probes. The linked ARM64
helper grew from 181 to 182 instructions; the caller stayed at 3,583.
Keep the bounds policy disabled. Removing checks from generated C
did not reduce linked code size or improve elapsed time at size 10.

[Skipping a redundant FP snapshot](../benchmark-archive.md#skipping-the-fp-snapshot-for-exact-integer-writes)
reduced Fannkuch 10 from 435.529 to **426.473 ms** at `bcc0557f0`
and from 431.413 to **426.682 ms** at `5bce92023`. It won 15/16 pairs
against full write. The caller lost two direct calls. This is a small,
repeatable gain on one workload; the repeat still took 2.43 times C
time. Keep it opt-in.

The [nonallocating entry check](../benchmark-archive.md#entry-checks-for-nonallocating-signed-writers)
reduced Fannkuch 10 from 420.198 to **389.469 ms** at `fda3dbe4e`
and from 424.564 to **387.064 ms** at `a29dcf921` (16/16 wins).
The repeat still takes 2.22 times C time and exceeds the 250 ms
target by 137.064 ms. The smaller input won only 6/16 pairs.

The [argument forwarding experiment](../benchmark-archive.md#forwarding-signed-writer-arguments)
at `30c672d8a` increased the Fannkuch 10 median from 408.040 to
409.787 ms. All signed commits used forwarding in the separate probe.
The independent fill-and-sum control slowed by 6.83%; the in-place
control improved by 2.71%. Keep both switches opt-in. Prioritize
retaining validated state across iterations over adding another
per-call path.

The AI-generated archive `Benchmark-results/bender-i32-forward-30c672d8a.zip`
beside `Development/Projects` has SHA-256
`c12ed83484f33557e1cdb1faf6f761d114262e286dbd7e4a46c5c101e3cffc99`.
Both CSVs reproduced byte for byte after extraction. The archive also
records a failed strip test: the expected PC set omitted an executed
induction increment. The forwarding comparison and linked VM checks
passed independently. With Python 3.10+ run the following from the
repository root, using the extracted directory as `$CAPTURE`:

```sh
python3 -B bench/wpo_array_write.py --i32-forward --verify "$CAPTURE/measure" --csv forward.csv
python3 -B bench/wpo_writer_controls.py --verify "$CAPTURE/controls" --csv controls.csv
```

The AI-generated archive `Benchmark-results/bender-table-hit-ca84c0633.zip`
beside `Development/Projects` contains the table panel, compiler traces
and linked ARM64 excerpts. Its SHA-256 is
`49917bc915a262dfe8cf89c4850747331abbde59d52438893a21af5ba0d37d31`.
The verifier regenerated the published CSV byte for byte from the ZIP.
At `fad5b6233`, guarded updates repeated the large-input win, taking
1,250.070 ms versus 1,831.272 ms with WPO. Keep the switch opt-in until
unrelated programs establish broader coverage and cost.

Keep the current inline helper ahead of [captured machine frames](../benchmark-archive.md#captured-machine-frames).
Across two panels, portable capture lost 20/20 comparisons at size 1,600
against the matched boxed control. The physical ARM64 frame lost 20/20
against portable capture. Investigate spill traffic, Boolean materialization
and arithmetic checks separately. Each frame variant executed once per
pixel with the inline helper disabled.

Additional AI-generated ZIPs in the same `Benchmark-results/` directory
regenerated the three linked CSVs with the offline verifiers:

| Archive | SHA-256 |
|---|---|
| `bender-table-hit-fad5b6233.zip` | `e93d338feec14954e638284bf072c41428e9318f28db6a7561b1fa2c11f608fc` |
| `bender-machine-captures-75b671174.zip` | `bf73430487aff89dc5cabd1601cc7102e9ec1b28ba47b163b163343100f2d812` |
| `bender-machine-captures-fad5b6233.zip` | `8c34778d3fa11fac685f32dba8f2df3041cbc4d99e60564fca1067c98549fe31` |

## A uniform policy and a separate register experiment

The [nine-input panel](../benchmark-archive.md#one-policy-across-nine-game-inputs)
at `8062a53f6` brings the geometric mean from 2.500× C to 2.289× C.
It remains above the initial Game goal of 1.50×. The large-input times
of 391.669 ms for Fannkuch, 737.772 ms for N-body and 1,253.676 ms for
K-nucleotide all miss their individual targets. The spectral norm
regression repeated with [only the decoder changed](../benchmark-archive.md#spectral-norm-with-only-the-decoder-changed)
at `65cefcb0e` (+9.12%, 0/12 wins). Keep all eight switches opt-in.

The [register experiment](../benchmark-archive.md#arm64-argument-registers)
reduced the physical leaf's SP-relative memory instructions from 21 to
four. Further arithmetic changes reduced the static guard count from
11 to two. The best physical variant still took 577.033 ms against
252.321 ms with the ordinary helper. Measure the cost of the adapter
and caller separately before increasing machine frame coverage.

AI-generated evidence retained under `Benchmark-results/` beside the
`Projects/` directory. Extract the Game archive before offline replay.
The register verifier accepts a ZIP directly.

| Archive | SHA-256 |
|---|---|
| `bender-game-8062a53f6.zip` | `19b6327883a0ccd840d9f5baa85e2858c76b17374caff972cdc45727809015fa` |
| `bender-registers-8062a53f6.zip` | `1a2ed9512312e75162c25265854f076265c9c0e853b4d59ef573e50150f25226` |
| `bender-spectral-65cefcb0e.zip` (extract before verification) | `d8f6e544434429f842bf4f5c9476652732a590f93fcb05ed3eda13e773a625b4` |

## Engineering priorities and decision rules

1. **Reduce repeated work across calls.** Carry the selected widths
   through loop phis, private arguments and results. Count actual
   checks, copied cells, conversions and publications per iteration.
   Compare one independently proved change at a time against the
   exact signed writer. Retain nearest rounding, overflow checks where needed,
   observable FP flags, VM poll accounting and pre-publication refusal.
2. **Keep array state live for a verified region.** Measure repeated
   entry checks and copying in N-body before extending dense storage.
   At `07cc90499` the dense helper still took 1,730.23 ms versus
   770.30 ms for ordinary WPO. Require an independent caller loop and
   `advance` to show less work, exact recovery and lower elapsed time.
   Stop at an observable effect unless a precise continuation is available.
3. **Measure allocation and dispatch in the original programs.** The
   [K-nucleotide probe](../benchmark-archive.md#k-nucleotide-allocation-and-table-work)
   saved 13,717,516 table lookups. Both builds still requested 442 MB
   across almost 14 million slices. At `66f103330` collection reclaimed
   95.85% of slices before teardown. No update replaced the original
   key, but the caller can still observe the new string in a frame or
   at a collection. The guarded update now handles those hits.
   Next measure how much time remains in slicing, hashing and polling
   while preserving allocation, checkpoints and both barriers.
   Keep the canonical K-nucleotide key type
   and built-in table. Report any alternative layout separately.
4. **Apply the same proofs to all backends.** Keep type, representation
   and call selection separate. Share recovery descriptions and root
   maps across portable C and the direct emitters. Require native
   execution evidence on each architecture. Count combined JIT and
   profile runs only when both mechanisms ran in the same process.

Use the [execution plan](wpo-stage1-execution-plan.md) for the complete
acceptance tests. Before changing defaults, repeat paired measurements
on unchanged workloads, inspect the linked continuing path, test forced
replay and rerun the broader panel with load warnings visible.
