# N1 native LENGTH integration

AI-authored integration record under the user's Goose optimization mission.

Reviewed source/test commit `4bbc4cb6` and evidence-only commit `9bb8ffb0` were integrated by fast-forward from master `da512ad4` after the implementer stopped. Evidence-only diff contained no tools/src/test changes. Untracked Phase A census infrastructure remains preserved in the worker tree and was not imported.

## What changed

Tier B now executes LENGTH for eight builtin types directly, using full16-bit source decoding, a source snapshot before destination write, and successful per-PC retirement after commit. Abstract/invalid receivers fall back untouched at the original instruction. No runtime ABI, opcode union, descriptor format, selection threshold or native closure eligibility was changed.

This is actual new native execution, not ordinary-VM allocation elimination. Existing default native enablement policy is unchanged. No speedup or allocation reduction is claimed.

## Verified before integration

See `native-length-n1-verification.md` and `bench/results/native-length-4bbc4cb6/`:

- Normal source-fresh build and192 make-test-equivalent invocations passed; stock lane checker579/579 passed.
- Existing native suite and continuation assertions passed in a unique-source external gate root;5 selected/emitted continuation edges,86 actual chains and conserved306total.
- Explicit N1 off/on/portable/fatal ASan+UBSan configuration matrix:86 executable invocations,19 builds separately. GC/debug/capture and pending-stack quantum obligations included.
- Build-mode and AOT tests passed, including expected disabled-registration exits.
- Unchanged400frame workload output parity;1618 successful native LENGTH retirements at exact unchanged original PCs, no overflow. Four frame-recurring sites; PC38sixsuccesses may be setup-only; PC95unexecuted. Descriptor selection370→371 means no exclusive global performance attribution.
- Failed environment/topology/wrapper attempts retained with causal evidence; no identity gate/threshold/test weakening.

## Parent checks on integrated master

On `9bb8ffb0`, serially, all exit0:

1. `make -j1 all` (up to date; runtime source is unchanged by N1).
2. Existing bounded report suite65/65.
3. Existing inliner branch compile/execution regression.
4. `python3 test/n1-runner.py run --out <fresh-root>`: regenerated isolated source-matching bootstrap/runtime and actual native descriptors; direct and differential tests passed, including callbacks/method/error parity, exactly-once heap effects, GC, live counts, breakpoint/step behavior and quantum1/2 with real pending heap values.

Source/test parity check `git diff 4bbc4cb6..HEAD -- tools src test` was empty; source/docs whitespace check passed. Master working tree clean before this note. Raw parent command/results/logs remain in `tmp/n1-integrated-master/`.

SHA256:

```text
cef4909514a07e35786194aa0a7a7d2fab7f15347ffd1c3bd9ff092f39e70e52 tools/loop-executor.ben
f5b2b3a009c78c0a32cb805e8e6c64098cc07b6f33d737841e4cae9ff33e7a58 build/bender
```

Full gates were not repeated by the parent; exact source parity plus fresh focused generation is the integration evidence. Known sanitizer stack-switch warnings, disabled ASan stack instrumentation/leak detection and nonhermetic compiler environment remain explicit. No remote push.

## Next

The overall goal remains active. Reproduce/fix the separately identified array growth validation hazard, then evaluate private opt-in small-array coallocation with real backing-allocation and memory evidence. Stronger escape/materialization, object elimination, compact captures, destination passing, safe deoptimization, BCE and top caching remain pending; this N1 increment does not substitute for them.
