# Default-off inline8 experiment integration

> **Status (AI-authored note, 2026-12-11):** kept as a supported, default-off
> layout option at the user's direction (for bare-metal/kernel targets,
> 8/16-bit ports and future type-inferred homogeneous layouts). It coexists
> with the default inline small-array layout
> ([inline-small-arrays.md](inline-small-arrays.md)), which uses a different
> array flag bit (0x20000). `make test-array-inline8-promotion` builds its
> classic control with `-DBENDER_ARRAY_INLINE_MAX=0`.

AI-authored integration under the user's Goose optimization mission. Source/test commit `bb11f378` and evidence-only commit `84861671` were fast-forward integrated from master `ea6ac3f2` after the implementer stopped. Source/test/experiment-doc parity with the fully verified revision was confirmed. No default enablement or remote push.

## Import decision

Preserve the implementation as an explicitly default-off experimental payload-storage optimization. It demonstrated actual backing-allocation-request reduction, but not a robust speed or net-memory improvement. It is not general escape analysis, object elimination or completion of the broader goal.

Default builds neither reserve nor interpret its ownership bit. Experimental builds require an explicit compile-time macro, supported64-bit/alignment checks and a separate per-VM new-birth opt-in. Their C-extension data ownership/custom-flag contract is not transparently compatible with unreviewed extensions. Public constructors, weak/new arrays, scratch fallback and unmarshal remain classic.

## Repeat the isolated lifecycle checks

Run `make test-array-inline8` on a supported 64-bit POSIX host with a full
amalgamation and pthreads. The AI-authored target builds two C fixtures only:
compiled out, and compiled in with births off and on. It runs all three settings
with both arena modes and heap/GC verification. Full spill, trim and injected
OOM coverage runs in the birth-on fixture; the birth-off case checks suppression
of new inline births and still exercises the ownership-bit teardown path.
The target does not enable the experimental flag for the shipping runtime.

This gate does not replace full VM/AOT, worker-lane, or GC pacing qualification.
In particular, it does not waive the known no-major-during-churn failure of the
separate general inline-array candidate.

## Established results and tradeoffs

See `array-inline8-verification.md` and `bench/results/array-inline8-bb11f378/`:

- Decrypt400:17,050 separate payload malloc requests avoided; array GC births unchanged; zero objects eliminated.
- External requested payload bytes moved into GC allocation:1,091,200. Sampled slab pages increased270 and sampled slot storage increased about1.09MB. Samples are not exact physical totals.
- Scattered33:52 requests avoided; current library corpus:zero. Do not generalize decrypt's benefit universally.
- Native-off actual collector-entry category observations matched across off/on, including one major-body entry; categories can overlap and are not stressed/unique collection totals. Earlier disabled-counter zeros remain unknown.
- Four balanced uninstrumented high-water controls were inconclusive; no timing/speedup or net-memory-win claim.
- Default normal193 and stocklanes582 passed; feature-enabled semantic/native/scratch/N1 checks and reviewed hash-matched fatal focused gates passed. Experimental ABI/ownership and sanitizer limitations are explicit.

## Parent checks on integrated master

On `84861671`, serially:

- `make -j1 all`:exit0, rebuilt default compiled-out runtime.
- Array language suite69/69 and inline8 language suite:exit0.
- Fresh current-source isolated C0 generation and provenance verification.
- Actual-source C lifecycle regression compiled/executed with feature compiled out:exit0, including legacy custom-bit ownership behavior.
- Same fresh source compiled/executed with feature compiled in and new births enabled:exit0, init/reinit/worker/parked observation, lifecycle/spill/OOM/trim/GC/exclusions/cycles assertions.
- Actual host layout Array32/Bender8/Inline896/tailoffset32/alignment8, class0→2; not a portable size assumption.
- Source/test parity and whitespace checks passed; working tree clean before this note. Raw logs/results in `tmp/inline8-integrated-master/`.

Default build SHA256 `9c1bb29bcaa58185d3fab30a8a1ba64e07de2a75a68f85cdc4fba4864c09d36e`.

Full worker gates were not repeated by the parent; exact source parity and rebuilt focused compiled-out/on checks are the integration evidence. No collector observer or measurement instrumentation entered production artifacts.

## Next

Proceed to the bounded pure native-leaf preflight/boxed-fallback increment, first verifying actual final bytecode and preservation/entry-route assumptions. General materialization/object elimination, compact captures, fresh destination passing, stronger BCE and top caching remain required, separate tasks. The overall autonomous goal remains active.
