# Binary-trees coallocation: final scratch verdict

AI-authored assessment and experiment under user direction. **Verdict: REJECT this scratch candidate; no performance decision and no production change.** The existing prototype has a concrete inline8 regression and its tested generated source does not match its later edited source. It has not passed the required correctness gates. This rejects the candidate and its current evidence, not the possibility of a different, correctly engineered design.

## Exact blockers and provenance

- The previous scratch export `/private/tmp/binary-trees-coalloc.k4YTKCOf` is based on commit `daa500f7022ff5b8d6f538b7527015ac54470bbe`; the current repository HEAD inspected for this verdict is `286fcee64496ad0517fec7844f536c1079d17471`. These are not source-identical: for example `src/include/bender.h` changed, even though the observed changes there are comments. Previous binaries cannot establish a current-HEAD result.
- The prototype replaces the inline8 implementation with inline2 rather than preserving inline8: it deletes `bender_array_vm8` from `src/core/array.c`, and replaces the inline8 cases in the array lifecycle and sweep. The VM still references `bender_array_vm8`. On the existing generated scratch amalgamation, the command below **exited 1**, with `src/core/vm.c:3483:42: error: call to undeclared function 'bender_array_vm8'`. This is an actual inline8 build regression, not merely an untested configuration.

  ```sh
  cd /private/tmp/binary-trees-coalloc.k4YTKCOf
  cc -std=c99 -Isrc/include -Isrc/conf \
    -DBENDER_EXPERIMENTAL_ARRAY_INLINE8 \
    -Werror=implicit-function-declaration -fsyntax-only build/c/bender.c
  ```

  The compiler also emitted unrelated warnings. This check is on the old scratch amalgamation, not a rebuilt current-HEAD version.
- `src/core/util.h` in that scratch has `#error incompatible scratch inline ownership experiments`, but `build/c/bender.c` does not contain that guard: it was generated before the guard was added. Thus even the purported incompatibility protection was absent from the tested generated build. Guarding simultaneous options would not by itself repair the inline8-only regression.
- The four saved delta SHA-256 values are `array.diff` `2d74de44db7814dd0660cd80d634c7e119fb691a8b41c18a9e2073e5769782c3`, `gc_internal.diff` `9c93244c09e6460deabe75fb2b40454e8e3e67e79e3ac50042d95def5e2d3609`, `gc_sweep.diff` `0b6f825636c5f4dbe5babc9955221fa493d9c1ba084f0d83abf0f8bafd17d29a`, and `util.diff` `b704af261a276b52b45201437cddeb70a8a271c823044b08e94153699db6bf64`. Existing generated `build/c/bender.c` SHA-256 is `0db4f73dda3890f270164236372b95b5dd3f099e596c7c159df511348694b84f`. These hashes identify artifacts, not a proof of source equivalence.

## Feasibility and gate disposition

A fresh current-HEAD experiment with preserved inline8, a pre-generation guard, and an explicit successful-inline2-birth counter is conceivable, but it is **not established by this prototype**. Replacing the broken implementation and building a failure-sensitive harness for GC ownership and allocation failures is a substantial new allocator/GC experiment, not a source-matching rebuild or a minor repair. The defects above and absent gates are sufficient to reject the present candidate rather than extend it as if it were ready to measure. No assertion is made that a sound replacement is impossible.

The following required evidence is **not obtained**: nonzero dynamically counted inline2 births; source-matched clean current-HEAD treatment and control builds; preservation of inline8 and correct pre-amalgamation incompatibility handling; validated growth/spill/trim lifecycle; forced major, minor and fiber GC; serialization/marshal coverage; OOM injection with state/ownership assertions; failure-sensitive ownership-bit, sweep and spill mutants; and ASan plus UBSan. Prior byte-identical depth-10 benchmark and lifecycle smoke output, documented in `binary-trees-coallocation-experiment-results.md`, do not establish any of these properties. No new benchmark outputs or paired timings are claimed, and the prior timings must not be used as a performance verdict.

A future independent attempt must start from a clean pinned current HEAD, implement both option paths without regressions and place the guard before generating the amalgamation, establish source/build identity, demonstrate nonvacuous path counts and exact output oracles, then pass the full GC/OOM/mutation/sanitizer gates before any paired timings. Until then there is no promotion case. No production source was modified and no production commit was made for this verdict.
