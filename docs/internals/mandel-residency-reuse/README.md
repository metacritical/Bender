# Shared residency proof reuse: bounded no-go

AI-authored feasibility follow-up under user direction. The parent's reported first-study result—11.2% paired full-PBM elapsed reduction, 12.3% isolated reduction and 16.2% of its chosen gap closed—is motivation, **not measurement performed or independently recalculated here**. Similar full/isolated improvements support carry-through for those matched workloads; they do not establish a remaining-cost decomposition.

## Decision

**No new lowering or timed cohort.** The current exact proof cannot accept the preexisting ordinary candidates without either a genuinely general verifier/emitter or a second separately tuned recurrence kernel. We retain refusal rather than force reuse. Frozen first-study source/binary artifacts and all production defaults are unchanged by this follow-up. New artifacts are an emission-only audit script and its metadata/documentation.

Reproduce from repository root:

```sh
python3 docs/internals/audit_mandel_residency_reuse.py
```

The script emits ordinary native libraries in a new scratch directory with existing PC0 and resident options enabled, inventories exact encoded descriptors, and asserts **zero shared-region sites**. It does not run workload binaries, collect timings, or modify production code or the frozen first cohort. Current evidence: `audit.json`, scratch `/tmp/mandel-reuse-3f7rb5u6`.

## Existing num-kernel: same family, different contract

`bench/cross-runtime/num-kernel.ben` is a committed preexisting orbit checksum workload, not a new fixture. Its ordinary `mandel-iter` is eligible for PC0 splitting, but the 23-word descriptor differs beginning at **PC3**:

- Initializes **zr then zi**, reversing the first study's loop-carried slot roles.
- Has a fixed immediate iteration limit **255**, not live captured binding LDU at PC3.
- Performs the escape test **before** each update and uses `<4`, rather than post-update `>4` with an explicit break.
- Computes next zr into a temporary before computing next zi, then commits the temporary; the observable per-PC scratch/slot state and arithmetic/commit schedule differ.
- Its edge/poll PC arrangement and branch/return histories consequently cannot use the first lowerer's scratch materialization or telemetry schedule unchanged.

There is genuine reusable *mathematics*: bounded cr/ci plus a continuing bounded magnitude can establish finite orbit arithmetic. But that theorem is not the whole compiler proof. Reusing the current C body after a slot rename would change update/escape behavior, intermediate slots, ticks, retirement and exceptional PCs. Adding another hard-coded body/witness would be the explicitly excluded second tuned kernel, not generalization.

The existing driver also uses an unscaled `/40` grid: `cr=x/40-2`, `ci=y/40-1.5`. Under the existing shared [-2,2] parameter domain, qualifying counts are:

| N | Coordinates inside existing proof domain | Fraction of calls |
| ---: | ---: | ---: |
| 40 | 1,600 / 1,600 | 100% |
| 200 | 22,701 / 40,000 | 56.7525% |
| 400 | 22,701 / 160,000 | 14.188125% |
| 1600 | 22,701 / 2,560,000 | 0.8867578125% |

These are exact entry-coordinate counts, **not dynamic iteration coverage or a predicted speedup**. Changing the driver scale/N merely to increase eligibility would change the evidence question. A wider finite input domain might be provable for this algorithm, but that is an additional proof and lowering contract, not permission to reuse the existing one silently.

## Unrelated existing ordinary candidates

Emission audit found the following normal native executors, but none has the shared witness:

- **spectralnorm:** Au/Atu/main (20/20/59 words). Collection reads/writes, function calls and division cross effect/observation seams outside the narrow PC0 allowlist. Original matrix accumulation is not the orbit recurrence; no shared finite-range or materialization proof.
- **nbody:** make-vec/offset-momentum/advance/energy/main (16/34/89/52/71 words). Mutable arrays, calls, square root and division; possible exception/GC/barrier/call semantics cannot be inferred from orbit bounds. None receives the narrow PC0 split.
- **executor-eligibility:** plain/capturing/arr (8/10/13 words). Plain is already a separate specialized sum shape; capturing receives ordinary PC0 splitting but has reduction/capture semantics rather than orbit recurrence; arr has allocation/collection effects. Reusing the existing reduction verifier is a separate existing optimization, not corroboration of the new orbit proof.

This is a bounded candidate inspection, **not a claim that no suitable workload exists anywhere in the repository**. No candidate triggered region hooks; source/native/builder/proof hashes and all exact descriptor words are in `audit.json`.

## Sound next implementation boundary

Before adding another shape, extract a CFG/dataflow verifier and original-PC emission mechanism that proves per-edge finite numeric facts, defines slot liveness/materialization obligations, retains original arithmetic order/rounding, and generates the specialized operations from decoded bytecode rather than selecting a second C algorithm. Capture reads and every mutation/observation seam must invalidate appropriate facts. Guard-only and residency arms must consume the same independently checked contract. Refusal stays ordinary PC0/generic code. The current exact witness is a useful oracle for that verifier, not a substitute for it.

## Residual follow-up, without assigning shares

The remaining gap is still large, but neither current source inspection nor one intervention identifies its causal percentages. Keep future work staged:

1. **Non-timed work census:** at identical N, collect original-PC retire counts, native entries/arbitrary resumes, poll counts/interrupts, call transitions and allocations. Separate mandatory poll frequency from how many native invocations/GC checks/outer interpreter operations occur; normalize against output and existing exact counters.
2. **Observation-safe poll/capture code visibility:** inspect whether translation-unit visibility/inlining of the *same* poll condition permits fewer ABI spills or redundant stores while retaining each auto_suspend load, quantum decrement, original interrupt PC and complete published state at the observation boundary. A no-poll or cached-capture variant remains only a semantics-relaxing diagnostic, not a production contrast. Test mutation/interrupt/poll snapshots and all slots before interpreting time.
3. **Outer driver/call boundary contrast:** retain identical coordinate arithmetic/call order/checksum, output construction and semantic call-frame/GC contracts. General typed region lowering for the outer loop needs its own effects/domain proof. Measure output-packing subtraction only through paired drivers (PBM vs checksum) and report changed work, not 'the interpreter is X%'.
4. **One change at a time and matched code:** baseline/same-proof guard/resident controls, exact runtime/image/compiler settings, independent linked activation and balanced fresh-process measurements. Attribute any observed delta to that conditional intervention, including code layout, coverage, guards and ABI traffic—not a pure hardware category by assumption.

No new timing was coordinated because there is no new eligible implementation or cohort to measure. The previous Terra session was no longer live during this follow-up; the parent was notified before and after the audit. All emission work has stopped.
