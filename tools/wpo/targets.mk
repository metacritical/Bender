# AI-authored WPO tools preserve relative imports under tools/wpo.
.PHONY: qualify-stage1-clean
qualify-stage1-clean:
	$(PYTHON) -B test/wpo-stage1-clean.py $(ARGS)

.PHONY: bench-wpo-state
bench-wpo-state: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_state.py $(ARGS)

.PHONY: bench-wpo-nest
bench-wpo-nest: $(NATIVE_TEST_RUNTIME)
	NBODY_WPO_NEST=1 $(PYTHON) -B bench/benchmarksgame/check-nbody-alias.py --native
	$(PYTHON) -B bench/wpo_nest.py $(ARGS)

WPO_TOOLS=tools/wpo/driver.ben tools/wpo/report.ben tools/wpo/cfg.ben tools/wpo/ssa.ben tools/wpo/identity.ben
WPO_TOOLS+=tools/wpo/build-profile.ben tools/wpo/spec-candidates.ben tools/wpo/retain-i32.ben
WPO_TOOLS+=tools/wpo/retain-batches.ben tools/wpo/packed-banks.ben
WPO_TOOLS+=tools/wpo/packed-runs.ben tools/wpo/rotation-traces.ben tools/wpo/packed-lookahead.ben
WPO_TOOLS+=tools/wpo/build-help.ben tools/wpo/help-wpo.ben tools/wpo/help-native.ben
WPO_TOOLS+=tools/wpo/notes.ben
WPO_TOOLS+=tools/wpo/profile-notes.ben

.PHONY: test-wpo-spec bench-wpo-spec
test-wpo-spec: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/wpo-spec.py

.PHONY: test-wpo-spec-names bench-wpo-spec-names test-wpo-spec-report
test-wpo-spec-report:
	$(PYTHON) -B test/meson-aot-manifest.py
	$(PYTHON) -B test/wpo-spec-report.py
	$(PYTHON) -B bench/test_wpo_storage_array_transfer.py
	$(PYTHON) -B bench/test_wpo_range_guards.py
	$(PYTHON) -B bench/test_wpo_prefix_guards.py
	$(PYTHON) -B bench/test_wpo_guard_report.py

test-parallel-group: test-wpo-spec-report

test-wpo-spec-names: test-wpo-spec-report $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) --no-jit test/suite-wpo-spec-names.ben
	$(PYTHON) -B test/wpo-spec-names.py $(ARGS)

bench-wpo-spec-names: test-wpo-spec-report $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) --no-jit test/suite-wpo-spec-names.ben
	$(PYTHON) -B test/wpo-spec-names.py --measure $(ARGS)

bench-wpo-spec: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/wpo-spec.py --measure $(ARGS)

.PHONY: bench-wpo-spec-results
bench-wpo-spec-results: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/wpo-spec.py --results $(ARGS)

.PHONY: test-wpo-vector-variants
test-wpo-vector-variants: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	$(PYTHON) -B test/wpo-spec.py --variants $(ARGS)

.PHONY: bench-wpo-spec-layout
bench-wpo-spec-layout: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/test_wpo_spec_layout.py
	$(PYTHON) -B bench/wpo_spec_layout.py $(ARGS)

.PHONY: test-wpo-s32-flow
test-wpo-s32-flow: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/wpo-s32-flow.py $(ARGS)

.PHONY: test-wpo-f64-flow
test-wpo-f64-flow: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/wpo-s32-flow.py --f64 $(ARGS)

.PHONY: test-wpo-vector-index
test-wpo-vector-index: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	$(BENDER_TARGET) --no-jit test/suite-wpo-vector-index.ben
	CC='$(HOSTCC)' $(PYTHON) -B test/wpo-vector-index.py $(ARGS)

.PHONY: test-wpo-vector-reuse test-wpo-induction
test-wpo-vector-reuse test-wpo-induction: test-%: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	$(BENDER_TARGET) --no-jit test/suite-$*.ben
	CC='$(HOSTCC)' $(PYTHON) -B test/$*.py $(ARGS)

.PHONY: test-wpo-nested-induction
test-wpo-nested-induction: $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) --no-jit test/suite-wpo-induction.ben
	CC='$(HOSTCC)' $(PYTHON) -B test/wpo-nested-induction.py $(ARGS)

.PHONY: test-wpo-array-induction
test-wpo-array-induction: test-wpo-spec-report $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	$(BENDER_TARGET) --no-jit test/suite-wpo-array-induction.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-array-induction.py $(if $(NATIVE_COMMIT_PROBE),--commit-probe)

.PHONY: test-wpo-array-transfer
test-wpo-array-transfer: test-wpo-spec-report $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-array-transfer.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-array-transfer.py

.PHONY: test-wpo-array-reuse
test-wpo-array-reuse: test-wpo-spec-report $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-array-reuse.ben
	CC='$(HOSTCC)' $(PYTHON) -B test/wpo-array-reuse.py

.PHONY: bench-wpo-storage
.PHONY: bench-wpo-jit-modes test-wpo-jit-report test-wpo-jit-copy
test-wpo-jit-copy: $(NATIVE_TEST_RUNTIME) $(BENDER_VM_STATIC_LIBRARY)
	@test "$(DIRECT_JIT_LOOPS)" = 1 && test "$(NATIVE_EXECUTORS)" = 1 && test -z '$(RUN)' || { echo "requires DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 on macOS ARM64" >&2; exit 1; }
	$(PYTHON) -B test/wpo-jit-copy.py --vm "$(BENDER_TARGET)"

test-wpo-jit-report:
	$(PYTHON) -B bench/test_wpo_jit_report.py
	$(PYTHON) -B bench/test_wpo_linked_copy_pairs.py

test-parallel-group: test-wpo-jit-report
bench-wpo-jit-modes: test-wpo-jit-report $(NATIVE_TEST_RUNTIME) $(BENDER_VM_STATIC_LIBRARY)
	@test "$(DIRECT_JIT_LOOPS)" = 1 || { echo "requires DIRECT_JIT_LOOPS=1 on macOS ARM64" >&2; exit 1; }
	$(PYTHON) -B bench/wpo_jit_modes.py $(ARGS)

bench-wpo-storage: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_storage.py $(ARGS)

.PHONY: test-wpo-byte-path test-wpo-countdown-pairs test-wpo-fold-differences test-wpo-fold-rows test-wpo-packed-runs test-wpo-combined test-wpo-array-pairs test-wpo-recursive-i32 test-wpo-byte-strides test-wpo-helper-u32
test-wpo-byte-path test-wpo-countdown-pairs test-wpo-fold-differences test-wpo-fold-rows test-wpo-packed-runs test-wpo-combined test-wpo-array-pairs test-wpo-recursive-i32 test-wpo-byte-strides test-wpo-helper-u32: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires host ARM64 NATIVE_EXECUTORS=1' >&2; exit 1; }
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/$(patsubst test-%,%,$@).py

.PHONY: bench-wpo-table-hit test-wpo-table-hit test-wpo-table-direct test-wpo-table-report
bench-wpo-table-hit: $(NATIVE_TEST_RUNTIME)
	CC='$(HOSTCC)' $(PYTHON) -B bench/wpo_table_hit.py $(ARGS)

test-wpo-table-hit: $(NATIVE_TEST_RUNTIME)
	CC='$(HOSTCC)' $(PYTHON) -B bench/wpo_table_hit.py --regression-only $(ARGS)

test-wpo-table-direct: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires host NATIVE_EXECUTORS=1 without native commit hooks' >&2; exit 1; }
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-table-direct.py

test-wpo-table-report:
	$(PYTHON) -B test/wpo-table-report.py

test-parallel-group: test-wpo-table-report

.PHONY: bench-wpo-range-guards test-wpo-range-decode
test-wpo-range-decode: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/test_wpo_range_guards.py
	$(PYTHON) -B bench/test_wpo_prefix_guards.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-native-spec-integral.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-array-induction.py --decode $(if $(NATIVE_COMMIT_PROBE),--commit-probe)

bench-wpo-range-guards: $(NATIVE_TEST_RUNTIME)
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B bench/wpo_range_guards.py $(ARGS)

.PHONY: test-wpo-notes
test-wpo-notes: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/wpo-notes.py

.PHONY: test-wpo-table-reuse
test-wpo-table-reuse: $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) --no-jit test/suite-wpo-table-reuse.ben
	$(PYTHON) -B test/wpo-table-reuse.py

.PHONY: test-build-help test-build-profiles
test-build-help: $(BENDER_TARGET)
	$(PYTHON) -B test/build-help.py

ifeq ($(strip $(RUN)),)
test-parallel-group: test-build-help
endif

test-build-profiles: test-build-help $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/build-profiles.py

.PHONY: test-aot-closed
test-aot-closed: $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) --no-jit test/suite-aot-closed.ben
	$(PYTHON) -B test/aot-closed.py

.PHONY: test-aot-delay-frameworks
test-aot-delay-frameworks: $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) --no-jit test/suite-wpo-compile-objects.ben
	$(PYTHON) -B test/aot-delay-frameworks.py

.PHONY: test-build-libraries
test-build-libraries: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/build-libraries.py
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/library-cli.XXXXXXXX"); \
	trap 'rm -rf "$$root"' EXIT; \
	$(BENDER_TARGET) build test/fixtures/wpo-units/common.ben --export twice --static --prefix first -o "$$root/first.a"; \
	$(BENDER_TARGET) build test/fixtures/wpo-units/manifest.ben --object --prefix second -o "$$root/second.o"; \
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Itools/wpo $(LDFLAGS) test/c/test-wpo-static.c tools/wpo/unit-runtime.c "$$root/first.a" "$$root/second.o" $(BENDER_STATIC_LIBRARY) $(CLIBS) -o "$$root/check"; \
	BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 "$$root/check" >"$$root/result"; \
	diff -u test/fixtures/wpo-units/static-expected.txt "$$root/result"
WPO_TOOLS+=tools/wpo/effects.ben tools/wpo/call-targets.ben tools/wpo/summaries.ben
WPO_TOOLS+=tools/wpo/provenance.ben tools/wpo/captures.ben tools/wpo/cross-vector.ben
WPO_TOOLS+=tools/wpo/escape.ben tools/wpo/stack-heights.ben
WPO_TOOLS+=tools/wpo/cache.ben
WPO_TOOLS+=tools/wpo/incremental-summary.ben
WPO_TOOLS+=tools/wpo/seal.ben
WPO_TOOLS+=tools/wpo/early-compare.ben
WPO_TOOLS+=tools/wpo/early-verify.ben tools/wpo/early-shadow.ben
WPO_TOOLS+=tools/wpo/early-worklist.ben
WPO_TOOLS+=tools/wpo/early-facts.ben
WPO_TOOLS+=tools/wpo/early-escape.ben tools/wpo/early-inference.ben
WPO_TOOLS+=tools/wpo/early-inter-flow.ben tools/wpo/early-inter-index.ben tools/wpo/early-inter-worklist.ben
WPO_TOOLS+=tools/wpo/early-budget.ben
WPO_TOOLS+=tools/wpo/early-inline.ben tools/wpo/early-inline-tail.ben tools/wpo/early-fold.ben tools/wpo/early-optimize.ben
WPO_TOOLS+=tools/wpo/early-pair.ben tools/wpo/early-pair-joins.ben
WPO_TOOLS+=tools/wpo/early-join-bytecode.ben tools/wpo/early-join-entry.ben
WPO_TOOLS+=tools/wpo/early-text-length-proof.ben tools/wpo/early-text-length-entry.ben
WPO_TOOLS+=tools/wpo/early-lower.ben tools/wpo/early-copies.ben
WPO_TOOLS+=tools/wpo/early-loop-entry.ben
WPO_TOOLS+=tools/wpo/early-loop-proof.ben tools/wpo/early-loop-proof-cfg.ben
WPO_TOOLS+=tools/wpo/early-global-storage.ben tools/wpo/early-global-storage-proof.ben tools/wpo/early-global-storage-cut.ben
WPO_TOOLS+=tools/wpo/early-guarded-calls.ben
WPO_TOOLS+=tools/wpo/early-local-numbers.ben
WPO_TOOLS+=tools/wpo/early-loop-numbers.ben
WPO_TOOLS+=tools/wpo/early-global-predicates.ben
WPO_TOOLS+=tools/wpo/early-indexed-origins.ben tools/wpo/early-global-i32.ben tools/wpo/early-machine-i32.ben tools/wpo/i32-decode.ben
WPO_TOOLS+=tools/wpo/early-admit.ben tools/wpo/early-bytecode.ben
WPO_TOOLS+=tools/wpo/early-c-emit.ben tools/wpo/early-c-pair.ben tools/wpo/early-native.ben
WPO_TOOLS+=tools/wpo/early-representation.ben tools/wpo/early-representation-cut.ben
WPO_TOOLS+=tools/wpo/slot-types.ben
WPO_TOOLS+=tools/wpo/slot-storage.ben tools/wpo/slot-storage-i32.ben
WPO_TOOLS+=tools/wpo/early-global-arrays.ben tools/wpo/shared-array-storage.ben
WPO_TOOLS+=tools/wpo/array-math.ben
WPO_TOOLS+=tools/wpo/array-dense.ben
WPO_TOOLS+=tools/wpo/array-captures.ben
WPO_TOOLS+=tools/wpo/result-region.ben
WPO_TOOLS+=tools/wpo/array-transfer.ben
WPO_TOOLS+=tools/wpo/physical-scan.ben
WPO_TOOLS+=tools/wpo/early-machine.ben tools/wpo/early-machine-contract.ben tools/wpo/early-machine-live.ben
WPO_TOOLS+=tools/wpo/physical-cfg.ben
WPO_TOOLS+=tools/wpo/early-machine-region.ben tools/wpo/early-call-representation.ben
WPO_TOOLS+=tools/wpo/early-private-abi.ben
WPO_TOOLS+=tools/wpo/early-call-dispatch.ben
WPO_TOOLS+=tools/wpo/early-call-tokens.ben
WPO_TOOLS+=tools/wpo/early-machine-branches.ben tools/wpo/early-branch-text.ben
WPO_TOOLS+=tools/wpo/early-machine-chain.ben
WPO_TOOLS+=tools/wpo/early-machine-chain-vm.ben
WPO_TOOLS+=tools/wpo/aot-machine-frame.ben tools/wpo/aot-machine-plan.ben
WPO_TOOLS+=tools/wpo/aot-machine-captures.ben
WPO_TOOLS+=tools/wpo/aot-join-frame.ben
WPO_TOOLS+=tools/wpo/early-pair-count.ben tools/wpo/aot-pair-count.ben
WPO_TOOLS+=tools/wpo/aot-forward-plan.ben tools/wpo/aot-forward-executor.ben
WPO_TOOLS+=tools/wpo/aot-machine-span.ben tools/wpo/aot-machine-regions.ben
WPO_TOOLS+=tools/wpo/aot-local-numbers.ben
WPO_TOOLS+=tools/wpo/aot-region-cost.ben
WPO_TOOLS+=tools/wpo/aot-machine-strips.ben tools/wpo/aot-machine-helper.ben
WPO_TOOLS+=tools/wpo/slot-induction-bounds.ben
WPO_TOOLS+=tools/wpo/packed-reverse.ben
WPO_TOOLS+=tools/wpo/fold-differences.ben tools/wpo/fold-rows.ben
WPO_TOOLS+=tools/wpo/aot-machine-arm64.ben tools/wpo/aot-machine-recovery.ben tools/wpo/aot-machine-recovery-values.ben
WPO_TOOLS+=tools/wpo/early-machine-entry.ben tools/wpo/early-machine-c.ben tools/wpo/early-machine-c-check.ben
WPO_TOOLS+=tools/wpo/early-machine-nan.ben tools/wpo/early-machine-copies.ben
WPO_TOOLS+=tools/wpo/early-machine-ranges.ben tools/wpo/early-machine-double.ben
WPO_TOOLS+=tools/wpo/state-u32.ben tools/wpo/state-carry.ben
WPO_TOOLS+=tools/wpo/state-call.ben tools/wpo/state-chain.ben tools/wpo/state-repeat.ben tools/wpo/state-first-match.ben
WPO_TOOLS+=tools/wpo/early-machine-predicates.ben
WPO_TOOLS+=tools/wpo/early-machine-tail.ben tools/wpo/early-machine-tail-entry.ben
WPO_TOOLS+=tools/wpo/physical-arm64.ben tools/wpo/physical-arm64-asm.ben
WPO_TOOLS+=tools/wpo/physical-arm64-encode.ben tools/wpo/arm64-object.ben
WPO_TOOLS+=tools/wpo/physical-arm64-recovery.ben
WPO_TOOLS+=tools/wpo/physical-sysv.ben tools/wpo/physical-sysv-asm.ben
WPO_TOOLS+=tools/wpo/early-physical-entry.ben
WPO_TOOLS+=tools/wpo/loop-array.ben tools/wpo/loop-array-proof.ben tools/wpo/inline-feedback.ben
WPO_TOOLS+=tools/wpo/loop-array-indices.ben
WPO_TOOLS+=tools/wpo/early-profile-weights.ben tools/wpo/early-pc-weights.ben
WPO_TOOLS+=tools/wpo/early-lifetime.ben tools/wpo/early-lifetime-cfg.ben
WPO_TOOLS+=tools/wpo/early-lifetime-arguments.ben
WPO_TOOLS+=tools/wpo/early-tail-arguments.ben
WPO_TOOLS+=tools/wpo/recursive-components.ben
WPO_TOOLS+=tools/wpo/early-plan.ben tools/wpo/early-live.ben tools/wpo/early-tier.ben
WPO_TOOLS+=tools/wpo/unit-compile.ben tools/wpo/unit-graph.ben tools/wpo/unit-emit.ben tools/wpo/unit-build.ben
WPO_TOOLS+=tools/wpo/unit-runtime.h tools/wpo/unit-runtime.c
WPO_TOOLS+=tools/wpo/unit-objects.ben tools/wpo/unit-archive.ben tools/wpo/unit-static.ben
WPO_TOOLS+=tools/wpo/unit-abi.ben tools/wpo/unit-shared.ben tools/wpo/unit-library.ben

# Stage 1 never depends on this optional second link. Use the native-capable
# runtime object rather than the smaller interpreter-only CLI object.
.PHONY: wpo-stage2 test-wpo-stage2 test-wpo-stage2-host
wpo-stage2: $(NATIVE_TEST_RUNTIME)
	@echo "Building experimental Stage 2 compiler (build/bender-stage2). Stage 1 remains the default."
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/bootstrap.XXXXXXXX"); \
	trap 'rm -rf "$$root"' EXIT; \
	BENDER_NO_PROFILE=1 BENDER_NATIVE_TVEC_REGION=0 $(BENDER_TARGET) tools/wpo/stage2-generate.ben "$$root" "$(CURDIR)/build"; \
	$(HOSTCC) $(BUILD_CFLAGS) -Itools/wpo -ffp-contract=off -fno-fast-math \
	  -DBENDER_NATIVE_TELEMETRY=1 $(LDFLAGS) -o "$$root/stage2" \
	  tools/wpo/stage2-shell.c tools/wpo/stage2-host.c tools/wpo/unit-runtime.c \
	  "$$root/kernel.c" "$$root/kernel.a" $(filter-out build/shell.o,$(BENDER_TARGET_OBJECTS)) $(CLIBS); \
	mv "$$root/stage2" build/bender-stage2

test-wpo-stage2-host: $(NATIVE_TEST_RUNTIME)
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Itools/wpo $(LDFLAGS) tools/wpo/stage2-host.c tools/wpo/unit-runtime.c test/c/test-wpo-stage2-host.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-stage2-host
	@set -e; for mode in match disabled bad-abi stale captured-descriptor no-factory bad-entry bad-kernel; do \
	  disabled=0; if [ "$$mode" = disabled ]; then disabled=1; fi; \
	  BENDER_STAGE2_TRACE=1 BENDER_STAGE2_DISABLE=$$disabled BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 build/test-stage2-host "$$mode"; \
	done

test-wpo-stage2: wpo-stage2 test-wpo-stage2-host
	$(BENDER_TARGET) test/wpo-stage2-generate.ben "$(CURDIR)/build"
	$(PYTHON) -B test/wpo-stage2.py

WPO_UNIT_SUFFIX=$(if $(filter Darwin,$(UNAME)),dylib,so)
.PHONY: test-wpo-shared
test-wpo-shared: $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) test/wpo-unit-shared.ben
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/unit-library.XXXXXXXX"); \
	trap 'rm -rf "$$root"' EXIT; \
	$(BENDER_TARGET) build test/fixtures/wpo-units/manifest.ben --shared --prefix demo -o "$$root/api"; \
	$(BENDER_TARGET) tools/wpo/unit-library.ben test/fixtures/wpo-units/manifest.ben demo "$$root/other" build; \
	lib="$$root/api/libdemo.$(WPO_UNIT_SUFFIX)"; \
	for mode in linked dynamic; do \
	  if [ "$$mode" = linked ]; then arg="$$lib"; else arg=-DLOAD_AT_RUNTIME; fi; \
	  $(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -I"$$root/api" $(LDFLAGS) test/c/test-wpo-shared.c "$$arg" $(BENDER_STATIC_LIBRARY) $(CLIBS) -o "$$root/$$mode"; \
	  BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 "$$root/$$mode" "$$lib" "$$root/other/libdemo.$(WPO_UNIT_SUFFIX)" >"$$root/actual"; \
	  diff -u test/fixtures/wpo-units/expected.txt "$$root/actual"; \
	  echo "unit ABI: $$mode calls, version and foreign handle checks passed"; \
	done

.PHONY: test-wpo-static
test-wpo-static: $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) test/wpo-unit-archive.ben
	mkdir -p build/wpo-static/moved
	$(BENDER_TARGET) tools/wpo/unit-static.ben test/fixtures/wpo-units/library.ben first build/wpo-static/first.a build
	$(BENDER_TARGET) tools/wpo/unit-static.ben test/fixtures/wpo-units/manifest.ben second build/wpo-static/second.a build
	mv build/wpo-static/first.a build/wpo-static/second.a build/wpo-static/moved/
	$(PYTHON) -B test/wpo-unit-symbols.py build/wpo-static/moved
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Itools/wpo $(LDFLAGS) test/c/test-wpo-static.c tools/wpo/unit-runtime.c build/wpo-static/moved/first.a build/wpo-static/moved/second.a $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/wpo-static/check
	BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ./build/wpo-static/check >build/wpo-static/result.txt
	diff -u test/fixtures/wpo-units/static-expected.txt build/wpo-static/result.txt

.PHONY: test-wpo-units
test-wpo-units: $(NATIVE_TEST_RUNTIME)
	mkdir -p build/wpo-units
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Itools/wpo $(LDFLAGS) tools/wpo/unit-runtime.c test/c/test-wpo-unit-runtime.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/wpo-units/runtime-test
	BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1 ./build/wpo-units/runtime-test
	$(BENDER_TARGET) tools/wpo/unit-build.ben test/fixtures/wpo-units/manifest.ben build/wpo-units/app.c >build/wpo-units/compile.log
	test ! -s build/wpo-units/compile.log
	$(BENDER_TARGET) tools/wpo/unit-build.ben test/fixtures/wpo-units/library.ben build/wpo-units/lib.c
	! grep -F 'int main(' build/wpo-units/lib.c
	$(HOSTCC) $(BUILD_CFLAGS) -Itools/wpo -c build/wpo-units/lib.c -o build/wpo-units/lib.o
	$(HOSTCC) $(BUILD_CFLAGS) -Itools/wpo $(LDFLAGS) build/wpo-units/app.c tools/wpo/unit-runtime.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/wpo-units/app
	BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ./build/wpo-units/app sum >build/wpo-units/actual.txt
	diff -u test/fixtures/wpo-units/expected.txt build/wpo-units/actual.txt
	! ./build/wpo-units/app >build/wpo-units/bad-arity.txt 2>&1

.PHONY: bench-wpo-semantic-loops
bench-wpo-semantic-loops: $(NATIVE_TEST_RUNTIME)
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/ssa-loops.XXXXXXXX"); \
	trap 'rm -rf "$$root"' EXIT; \
	WPO_TIER_ROOT="$$root" XDG_CACHE_HOME="$$root" BENDER_WPO_INCREMENTAL=0 \
	BENDER_NO_PROFILE=1 BENDER_TIMESLICE=0 BENDER_QUANTUM_REFILL=0 $(BENDER_TARGET) --no-jit bench/wpo_semantic_loops.ben

.PHONY: test-wpo-aot-machine test-wpo-aot-join test-wpo-join-length
test-wpo-join-length: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-joined-length-scalar.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-joined-length-proof.ben
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-join-length.py

test-wpo-aot-join: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-join.ben
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-join.py $(ARGS)

.PHONY: test-wpo-pair-count test-wpo-pair-report
test-wpo-pair-report:
	$(PYTHON) -B bench/test_wpo_pair_report.py

test-parallel-group: test-wpo-pair-report
test-wpo-pair-count: $(NATIVE_TEST_RUNTIME) test-wpo-pair-report
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	$(PYTHON) -B bench/test_wpo_pair_count.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-pair-count.ben
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-pair-count.py

.PHONY: bench-wpo-pair-count
bench-wpo-pair-count: test-wpo-pair-count
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B bench/wpo_pair_count.py $(ARGS)

.PHONY: bench-wpo-join-length
bench-wpo-join-length: test-wpo-join-length test-wpo-pair-report
	$(PYTHON) -B bench/test_wpo_pair_count.py
	$(PYTHON) -B bench/wpo_pair_count.py --joined $(ARGS)

test-wpo-aot-machine: $(NATIVE_TEST_RUNTIME) test-wpo-aot-join test-wpo-pair-count test-wpo-join-length
	$(PYTHON) -B bench/test_wpo_aot_loops.py
	$(PYTHON) -B bench/test_wpo_predicate_report.py
	BENDER_MACHINE_BUILD=build BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-nan.ben
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-capture.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-span.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-region-cost.ben
	$(PYTHON) -B test/wpo-aot-region-cost.py
	$(PYTHON) -B test/wpo-aot-local-numbers.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-recovery.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-machine-plan.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-captures.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-machine-constants.ben
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-machine.py
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-live.py
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-machine-constants.py

.PHONY: test-wpo-aot-forward
test-wpo-aot-forward: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-forward-plan.ben
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Werror=missing-field-initializers -iquote src/core $(LDFLAGS) test/c/test-wpo-aot-forward.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-wpo-aot-forward
	BENDER_NO_PROFILE=1 BENDER_TIMESLICE=0 ./build/test-wpo-aot-forward
	CC='$(HOSTCC)' $(PYTHON) -B test/wpo-aot-forward.py $(ARGS)

.PHONY: test-wpo-machine-strips bench-wpo-machine-strips
test-wpo-machine-strips: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	$(PYTHON) -B bench/test_wpo_machine_strips.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-raw-runs.ben
	$(PYTHON) -B test/wpo-machine-strip.py
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/wpo-helper-fp.XXXXXXXX"); \
	trap 'rm -rf "$$root"' EXIT; \
	for sites in 0 1; do \
	  BENDER_NO_PROFILE=1 BENDER_WPO_SITES=$$sites $(BENDER_TARGET) --no-jit \
	    test/wpo-helper-fp.ben "$$root/wpo-helper-fp-generated.h"; \
	  $(HOSTCC) -std=c99 -O3 -fno-trapping-math -ffp-contract=off -UNDEBUG \
	    -Ibuild -Isrc/include -Isrc/conf -I"$$root" -DTEST_HELPER_SITES=$$sites \
	    test/wpo-helper-fp.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o "$$root/probe"; \
	  BENDER_JIT=off BENDER_NO_PROFILE=1 "$$root/probe"; \
	done

bench-wpo-machine-strips: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_machine_strips.py $(ARGS)

.PHONY: test-wpo-aot-math bench-wpo-arm64-math bench-wpo-u32-rem
bench-wpo-u32-rem: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_u32_rem.py $(ARGS)

bench-wpo-arm64-math: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_arm64_math.py $(ARGS)

test-wpo-aot-math: $(NATIVE_TEST_RUNTIME)
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-native-u32-rem.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-ranges.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-double.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-edge-facts.ben
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-live.py --math-passes
	@if test "$$(uname -m)" = arm64 || test "$$(uname -m)" = aarch64; then \
	  WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-live.py --arm64 --math-passes; \
	fi

.PHONY: test-wpo-aot-arm64
test-wpo-aot-arm64: $(NATIVE_TEST_RUNTIME)
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-copies.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-machine-copies.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD=build BENDER_WPO_MACHINE_ARM64_FAST=1 BENDER_WPO_MACHINE_NAN_CHAIN=1 $(BENDER_TARGET) --no-jit test/suite-wpo-physical-arm64.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-aot-machine-arm64.ben
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-machine-arm64.py
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-live.py --arm64

.PHONY: bench-wpo-aot-loops
bench-wpo-aot-loops: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_aot_loops.py $(ARGS)

.PHONY: bench-wpo-game-progress test-wpo-game-progress
test-parallel-group: test-wpo-game-progress
test-wpo-game-progress:
	$(PYTHON) -B bench/test_wpo_game_progress.py
	$(PYTHON) -B bench/test_wpo_game_history.py

.PHONY: bench-wpo-game-history
bench-wpo-game-history:
	$(PYTHON) -B bench/wpo_game_history.py $(ARGS)

bench-wpo-game-progress: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' $(PYTHON) -B bench/wpo_game_progress.py $(ARGS)

.PHONY: bench-wpo-revisions test-wpo-revision-probes
bench-wpo-revisions:
	CC='$(HOSTCC)' $(PYTHON) -B bench/wpo_revision_pair.py $(ARGS)

test-wpo-revision-probes:
	CC='$(HOSTCC)' $(PYTHON) -B bench/wpo_revision_probes.py $(ARGS)

.PHONY: bench-wpo-c-paired
bench-wpo-c-paired: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' $(PYTHON) -B bench/wpo_c_paired.py $(ARGS)

.PHONY: bench-wpo-go-paired
bench-wpo-go-paired:
	$(PYTHON) -B bench/wpo_go_paired.py $(ARGS)

.PHONY: test-stage1-report
.PHONY: test-affine-lowering
.PHONY: test-recursive-count-lowering
test-recursive-count-lowering: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/spec-lisp-panel/check_recursive_count.py $(ARGS)

test-affine-lowering: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/check_affine_lowering.py $(ARGS)

test-stage1-report:
	$(PYTHON) -B bench/application_report.py --check
	$(PYTHON) -B bench/stage1_report.py --check
	$(PYTHON) -B bench/wpo_revision_report.py --check

.PHONY: bench-wpo-machine-captures
bench-wpo-machine-captures: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' $(PYTHON) -B bench/wpo_machine_captures.py $(ARGS)

.PHONY: test-wpo-machine-capture-report
test-wpo-machine-capture-report:
	$(PYTHON) -B bench/test_wpo_machine_capture_report.py

.PHONY: test-wpo-chain-report test-wpo-chain-vm bench-wpo-chain-vm
test-wpo-chain-report:
	$(PYTHON) -B test/wpo-chain-report.py

test-parallel-group bench-wpo-chain-vm: test-wpo-chain-report

test-wpo-chain-vm bench-wpo-chain-vm: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	CC='$(HOSTCC)' $(PYTHON) -B test/wpo-chain-vm.py $(if $(filter bench-%,$@),--bench $(ARGS))

.PHONY: test-wpo-machine-c test-wpo-join-live bench-wpo-join-live test-wpo-join-report
test-wpo-join-report:
	$(PYTHON) -B test/wpo-join-report.py
	$(PYTHON) -B test/wpo-join-export.py

test-parallel-group: test-wpo-join-report

test-wpo-join-live: $(NATIVE_TEST_RUNTIME) test-wpo-join-report
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-join-bytecode.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-pair-joins.ben
	@set -e; headers=$$(mktemp -d "$(CURDIR)/build/join-headers.XXXXXXXX"); \
	  trap 'rm -rf "$$headers"' EXIT; \
	  cp build/bender.h src/include/bender-native-*.h "$$headers/"; \
	  BENDER_NO_PROFILE=1 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
	    $(BENDER_TARGET) --no-jit test/wpo-join-live.ben "$$headers"

bench-wpo-join-live: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	@set -e; test -z "$$(git status --porcelain)" || { echo 'requires a clean checkout' >&2; exit 1; }; \
	  root=$$(mktemp -d "$(CURDIR)/build/ssa-join.XXXXXXXX"); \
	  trap 'rm -rf "$$root"' EXIT; mkdir -m 700 "$$root/live"; \
	  WPO_JOIN_BUILD="$$(git log -1 --format=%h)" WPO_TIER_ROOT="$$root/live" XDG_CACHE_HOME="$$root" \
	    BENDER_NO_PROFILE=1 BENDER_TIMESLICE=0 BENDER_QUANTUM_REFILL=0 \
	    $(BENDER_TARGET) --no-jit bench/wpo_join_live.ben

.PHONY: test-wpo-machine-predicates
test-wpo-machine-predicates: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-predicates.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-global-predicates.ben
	@set -e; dir=$$(mktemp -d "$(CURDIR)/build/predicate.XXXXXXXX"); \
	  trap 'rm -rf "$$dir"' EXIT; \
	  BENDER_WPO_GLOBAL_PREDICATES=1 BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/wpo-machine-predicates.ben "$$dir"; \
	  $(HOSTCC) -std=c99 -O2 -Wall -Wextra -Werror -UNDEBUG -fno-fast-math -frounding-math -ftrapping-math -ffp-contract=off \
	    -Ibuild -I"$$dir" $(LDFLAGS) "$$dir/machine-predicate-control.c" "$$dir/machine-predicates.c" \
	    test/c/wpo-machine-predicates.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o "$$dir/compare"; \
	  BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=0 "$$dir/compare" $(ARGS)
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-live.py --predicates

.PHONY: test-wpo-machine-i32
test-wpo-machine-i32: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-indexed-origins.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-global-i32.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-storage-switches.ben
	BENDER_WPO_GLOBAL_PREDICATES=1 BENDER_WPO_GLOBAL_I32=1 BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-profile-weights.ben
	@set -e; dir=$$(mktemp -d "$(CURDIR)/build/machine-i32.XXXXXXXX"); \
	  trap 'rm -rf "$$dir"' EXIT; \
	  BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/wpo-machine-i32.ben "$$dir"; \
	  $(HOSTCC) -std=c99 -O2 -Wall -Wextra -Werror -UNDEBUG -fno-fast-math -frounding-math -ftrapping-math -ffp-contract=off \
	    -Ibuild -I"$$dir" $(LDFLAGS) "$$dir/machine-i32-control.c" "$$dir/machine-i32.c" \
	    test/c/wpo-machine-i32.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o "$$dir/compare"; \
	  BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=0 "$$dir/compare" $(ARGS)
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-live.py --i32
	WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-aot-forward.py --i32

.PHONY: test-wpo-text-length-live
test-wpo-text-length-live: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-text-length-proof.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-text-length-entry.ben
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/text-length.XXXXXXXX"); \
	  trap 'rm -rf "$$root"' EXIT; mkdir -m 700 "$$root/live"; \
	  cp build/bender.h src/include/bender-native-*.h "$$root/"; \
	  BENDER_NO_PROFILE=1 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
	    $(BENDER_TARGET) --no-jit test/wpo-text-length-live.ben "$$root" "$$root/live"

test-wpo-machine-c: $(NATIVE_TEST_RUNTIME) test-wpo-chain-vm test-wpo-join-live test-wpo-machine-predicates test-wpo-machine-i32 test-wpo-text-length-live
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-chain.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" CC='$(HOSTCC)' \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-machine-emission.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_MACHINE_EXPECT_LIVE=1 \
	  BENDER_WPO_MACHINE_C_POLL_VIEW=0 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-entry.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_MACHINE_EXPECT_LIVE=1 \
	  BENDER_WPO_MACHINE_C_POLL_VIEW=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-entry.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_MACHINE_EXPECT_LIVE=1 \
	  BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_WPO_MACHINE_C_POLL_VIEW=0 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-tail.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_MACHINE_EXPECT_LIVE=1 \
	  BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_WPO_MACHINE_C_POLL_VIEW=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-tail.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_NATIVE_FORCE_DEOPT=1 \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-machine-tail.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_MACHINE_EXPECT_LIVE=1 \
	  BENDER_WPO_MACHINE_C_POLL_VIEW=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-tail-arguments.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_NATIVE_FORCE_DEOPT=1 \
	  BENDER_WPO_MACHINE_C_POLL_VIEW=0 $(BENDER_TARGET) --no-jit test/suite-wpo-tail-arguments.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_MACHINE_EXPECT_LIVE=1 \
	  BENDER_WPO_MACHINE_C_POLL_VIEW=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
	  BENDER_GC_SCOPED_FULLROOTS=0 $(BENDER_TARGET) --no-jit test/suite-wpo-tail-arguments.ben

.PHONY: test-wpo-private-loop
test-wpo-private-loop: $(NATIVE_TEST_RUNTIME)
	@set -eu; dir=$$(mktemp -d "$(CURDIR)/build/private-loop.XXXXXXXX"); \
	trap 'rm -rf "$$dir"' EXIT; \
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/private-loop-probe.ben > "$$dir/probe.inc"; \
	grep -Fq 'vd5_ + vd5_;' "$$dir/probe.inc"; \
	$(HOSTCC) -O3 -std=c99 -fno-fast-math -ffp-contract=off -I"$$dir" test/c/private-loop-probe.c -lm -o "$$dir/probe"; \
	"$$dir/probe"

.PHONY: test-wpo-global-call
test-wpo-global-call: $(NATIVE_TEST_RUNTIME)
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-private-abi.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-call-abi-parity.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-call-representation.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-call-storage-length.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-text-child.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-branch-text.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-global-call-cut.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-local-numbers.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-loop-numbers.ben
	@set -e; live=1; \
	  headers=$$(mktemp -d "$(CURDIR)/build/branch-headers.XXXXXXXX"); \
	  trap 'rm -rf "$$headers"' EXIT; \
	  cp build/bender.h src/include/bender-native-*.h "$$headers/"; \
	  if ! /usr/bin/cc -dM -E -x c /dev/null | grep -q '^#define __clang__ '; then \
	    echo 'System cc lacks Clang FP support; checking machine-call fallback only'; live=0; \
	  fi; \
	  for suite in global-call-live machine-branches branch-text-live; do \
	  for view in 0 1; do \
	    BENDER_MACHINE_BUILD="$$headers" BENDER_NO_PROFILE=1 BENDER_MACHINE_EXPECT_LIVE=$$live \
	      BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_WPO_MACHINE_C_POLL_VIEW=$$view \
	      $(BENDER_TARGET) --no-jit test/suite-wpo-$$suite.ben; \
	  done; \
	  BENDER_MACHINE_BUILD="$$headers" BENDER_NO_PROFILE=1 BENDER_MACHINE_EXPECT_LIVE=0 \
	    BENDER_NATIVE_FORCE_DEOPT=1 $(BENDER_TARGET) --no-jit test/suite-wpo-$$suite.ben; \
	done

.PHONY: bench-wpo-physical
bench-wpo-physical: $(NATIVE_TEST_RUNTIME)
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/ssa-physical.XXXXXXXX"); \
	trap 'rm -rf "$$root"' EXIT; \
	WPO_TIER_ROOT="$$root" XDG_CACHE_HOME="$$root" BENDER_WPO_INCREMENTAL=0 \
	BENDER_WPO_MACHINE_ARM64=0 BENDER_WPO_MACHINE_TAIL=0 BENDER_WPO_MACHINE_C=0 \
	BENDER_NO_PROFILE=1 BENDER_TIMESLICE=0 BENDER_QUANTUM_REFILL=0 $(BENDER_TARGET) --no-jit bench/wpo_physical.ben

.PHONY: test-wpo-physical-linux
test-wpo-physical-linux: build/c/bender.c build/bender.h
	BENDER_MACHINE_BUILD="$(CURDIR)/build" sh test/wpo-sysv-linux.sh

.PHONY: test-wpo-physical-rosetta
test-wpo-physical-rosetta: build/c/bender.c build/bender.h
	CC=/usr/bin/clang BENDER_MACHINE_BUILD="$(CURDIR)/build" sh test/wpo-sysv-rosetta.sh

.PHONY: bench-wpo-physical-rosetta
bench-wpo-physical-rosetta: build/c/bender.c build/bender.h
	CC=/usr/bin/clang BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_BENCH_SYSV_LOOPS=1 sh test/wpo-sysv-rosetta.sh

.PHONY: test-wpo-physical-sysv
test-wpo-physical-sysv: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	$(BENDER_TARGET) -e '(assert (and (= :x64 (os/arch)) (has-value? [:linux :macos] (os/which))) "requires x86-64 SysV")'
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" CC=/usr/bin/clang \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-physical-sysv.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_NATIVE_FORCE_DEOPT=0 \
	  BENDER_MACHINE_TEST_SYSV_LOOPS=1 BENDER_MACHINE_EXPECT_LIVE=1 \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-machine-entry.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_NATIVE_FORCE_DEOPT=0 \
	  BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 $(BENDER_TARGET) --no-jit test/suite-wpo-physical-live.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_NATIVE_FORCE_DEOPT=1 \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-physical-live.ben

.PHONY: test-wpo-physical-arm64 test-wpo-loop-array test-wpo-inline-feedback
test-wpo-physical-arm64: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	$(BENDER_TARGET) -e '(assert (= :aarch64 (os/arch)) "requires AArch64")'
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" CC='$(HOSTCC)' \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-physical-arm64.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-physical-live.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_NATIVE_FORCE_DEOPT=1 \
	  $(BENDER_TARGET) --no-jit test/suite-wpo-physical-live.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_MACHINE_EXPECT_LIVE=1 \
	  BENDER_MACHINE_TEST_ARM64_LOOPS=1 BENDER_WPO_MACHINE_POLL_VIEW=0 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-entry.ben
	BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD="$(CURDIR)/build" BENDER_MACHINE_EXPECT_LIVE=1 \
	  BENDER_MACHINE_TEST_ARM64_LOOPS=1 BENDER_WPO_MACHINE_POLL_VIEW=1 $(BENDER_TARGET) --no-jit test/suite-wpo-machine-entry.ben

.PHONY: bench-wpo-layout test-wpo-layout-report
test-wpo-layout-report:
	$(PYTHON) -B test/wpo-layout-polls.py
	$(PYTHON) -B test/wpo-layout-report.py

test-parallel-group: test-wpo-layout-report

bench-wpo-layout: test-wpo-layout-report $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	$(PYTHON) -B bench/wpo_layout.py $(ARGS)

test-wpo-loop-array: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	CC='$(HOSTCC)' WPO_LOOP_ARRAY_CLIBS='$(CLIBS)' sh test/wpo-loop-array.sh
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-loop-layout.ben
	CC='$(HOSTCC)' WPO_LOOP_ARRAY_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-loop-layout.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-layout-latches.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-loop-multiple.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-loop-indices.ben
	CC='$(HOSTCC)' WPO_LOOP_ARRAY_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-layout-latches.py

test-wpo-inline-feedback: $(NATIVE_TEST_RUNTIME)
	CC='$(HOSTCC)' sh test/wpo-inline-feedback.sh

.PHONY: test-wpo-early-live test-wpo-early-tier
test-wpo-early-live: $(NATIVE_TEST_RUNTIME)
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) test/wpo-early-live.ben "$(CURDIR)/build" </dev/null

# Require native inline hits on a supported host with:
# WPO_TIER_EXPECT_INLINE=1 make NATIVE_EXECUTORS=1 test-wpo-early-tier
test-wpo-early-tier: $(NATIVE_TEST_RUNTIME)
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/ssa-tier.XXXXXXXX"); \
	trap 'rm -rf "$$root"' EXIT; \
	WPO_TIER_ROOT="$$root" XDG_CACHE_HOME="$$root" BENDER_WPO_INCREMENTAL=1 \
	BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(BENDER_TARGET) test/wpo-early-tier.ben

.PHONY: test-wpo-early-native
.PHONY: test-wpo-loop-polls
test-wpo-loop-polls: $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) test/wpo-early-native.ben
	$(HOSTCC) $(BUILD_CFLAGS) -std=c99 -fno-fast-math -ffp-contract=off -UNDEBUG $(LDFLAGS) \
		-iquote src/core -iquote build test/c/test-wpo-loop-polls.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-wpo-loop-polls
	./build/test-wpo-loop-polls
.PHONY: test-wpo-register-c
test-wpo-register-c: $(BENDER_TARGET)
	$(BENDER_TARGET) test/wpo-register-c.ben
	$(HOSTCC) $(REGISTER_ARCH) -std=c99 -O2 -Werror=unused-but-set-variable -ffp-contract=on -fno-fast-math -Isrc/include -Isrc/conf \
		-Ibuild -Wl,-dead_strip test/c/test-wpo-register-c.c src/core/wrap.c -o build/test-wpo-register-c
	./build/test-wpo-register-c

test-wpo-early-native: $(NATIVE_TEST_RUNTIME)
	$(BENDER_TARGET) test/wpo-early-native.ben
	$(HOSTCC) $(BUILD_CFLAGS) -std=c99 -fno-fast-math -ffp-contract=off -UNDEBUG $(LDFLAGS) test/c/test-wpo-early-native.c build/early-sub.c build/early-join.c build/early-pair.c build/early-predicate.c build/early-mixed.c build/early-narrow.c build/early-compute.c build/early-nested.c build/early-split.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-wpo-early-native
	./build/test-wpo-early-native

.PHONY: test-wpo-sealed-aot
test-wpo-sealed-aot: $(NATIVE_TEST_RUNTIME)
	sh test/wpo-sealed-aot.sh

.PHONY: test-wpo-rebuild
test-wpo-rebuild: $(NATIVE_TEST_RUNTIME)
	@set -e; root=$$(mktemp -d "$(CURDIR)/build/rebuild.XXXXXXXX"); \
	$(PYTHON) -B bench/wpo_scale.py --definitions 128 --density 4 --out "$$root/src"; \
	$(PYTHON) -B bench/wpo_rebuild.py "$$root/src/main.ben" --out "$$root/reports"

.PHONY: test-wpo-edit-timings
test-wpo-edit-timings: $(NATIVE_TEST_RUNTIME)
	WPO_CYCLE_TIMINGS=1 BENDER_AOT_JOBS=1 sh test/wpo-incremental-cycle.sh
	WPO_CYCLE_TIMINGS=1 BENDER_AOT_JOBS=2 sh test/wpo-incremental-cycle.sh

.PHONY: test-wpo-incremental-parts
test-wpo-incremental-parts: $(NATIVE_TEST_RUNTIME)
	sh test/wpo-incremental-parts.sh

.PHONY: test-wpo-incremental test-wpo-native-partition test-wpo-incremental-summary
test-wpo-incremental: $(NATIVE_TEST_RUNTIME)
	BENDER_AOT_JOBS=1 sh test/wpo-incremental-cycle.sh
	BENDER_AOT_JOBS=2 sh test/wpo-incremental-cycle.sh
test-wpo-native-partition: $(NATIVE_TEST_RUNTIME)
	CC='$(HOSTCC)' sh test/wpo-native-partition.sh
test-wpo-incremental-summary: $(BENDER_TARGET)
	sh test/wpo-incremental-summary.sh
WPO_TOOLS+=tools/wpo/observations.ben tools/wpo/budget.ben
WPO_TOOLS+=tools/wpo/profile-v2.ben
define install_wpo_tools
mkdir -p '$(DESTDIR)$(LIBDIR)/bender/tools/wpo'
cp $(WPO_TOOLS) '$(DESTDIR)$(LIBDIR)/bender/tools/wpo'
endef

# Native-only qualification; VM suites are discovered by make test.
.PHONY: test-wpo-compare
test-wpo-compare:
	$(PYTHON) -B bench/test_wpo_compare.py

.PHONY: test-wpo-evidence
.PHONY: test-wpo-sites
test-wpo-sites: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_sites.py $(ARGS)

test-wpo-evidence: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_evidence.py $(ARGS)

.PHONY: bench-wpo-recursion
bench-wpo-recursion: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_recursion.py $(ARGS)

.PHONY: bench-wpo-mutual
bench-wpo-mutual: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_mutual.py $(ARGS)

# AI-authored unscored controls. Run each timing target separately.
.PHONY: bench-profile-lru bench-profile-sieve bench-profile-matrix test-workload-profiles
bench-profile-lru: $(NATIVE_TEST_RUNTIME)
	@$(PYTHON) -B bench/profile-lru/run.py --bender "$(BENDER_TARGET)" --mode native $(ARGS)

bench-profile-sieve: $(NATIVE_TEST_RUNTIME)
	@$(PYTHON) -B bench/profile-sieve/run.py --bender "$(BENDER_TARGET)" --engine aot $(ARGS)

bench-profile-matrix: $(BENDER_TARGET)
	@$(PYTHON) -B bench/profile-matrix/run.py --bender "$(BENDER_TARGET)" $(ARGS)

test-workload-profiles: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/profile-lru/test_profile.py
	SIEVE_TEST_BENDER="$(BENDER_TARGET)" $(PYTHON) -B bench/profile-sieve/test_profile_sieve.py
	$(PYTHON) -B -m unittest discover -s bench/profile-matrix -p 'test_*.py'
	$(PYTHON) -B bench/profile-lru/run.py --bender "$(BENDER_TARGET)" --check --mode native
	$(PYTHON) -B bench/profile-sieve/run.py --bender "$(BENDER_TARGET)" --engine aot --sizes 100 1500

.PHONY: test-wpo-stages
test-wpo-stages: $(BENDER_TARGET)
	BENDER="$(CURDIR)/build/bender" sh test/wpo-stages.sh

.PHONY: test-wpo-registry
test-wpo-registry: $(NATIVE_TEST_RUNTIME)
	sh test/wpo-registry.sh

.PHONY: test-wpo-memory
test-wpo-memory: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_memory.py test/fixtures/wpo-pgo-cycle.ben --out "$$(mktemp -d build/memory.XXXXXXXX)/runs" --repeats 1
	$(PYTHON) -B bench/wpo_memory.py test/fixtures/wpo-pgo-cycle.ben --out "$$(mktemp -d build/memory.XXXXXXXX)/runs" --gc-pair --repeats 1
	$(PYTHON) -B bench/wpo_memory.py test/fixtures/wpo-pgo-cycle.ben --out "$$(mktemp -d build/memory.XXXXXXXX)/runs" --jobs-pair --repeats 1

.PHONY: test-wpo-compile-partition
test-wpo-compile-partition: $(NATIVE_TEST_RUNTIME)
	CC='$(HOSTCC)' sh test/wpo-compile-partition.sh

.PHONY: test-wpo-aot-jobs
test-wpo-aot-jobs: $(NATIVE_TEST_RUNTIME)
	CC='$(HOSTCC)' sh test/wpo-aot-jobs.sh

.PHONY: test-wpo-native-jobs
test-wpo-native-jobs: $(NATIVE_TEST_RUNTIME)
	CC='$(HOSTCC)' $(PYTHON) -B -m unittest discover -v -s bench -p 'test_wpo_native_jobs.py'

.PHONY: test-wpo-scale
test-wpo-scale: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/test_wpo_scale.py -v

.PHONY: test-wpo-compile
test-wpo-compile: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/test_wpo_compile.py

.PHONY: test-wpo-pgo-cycle
test-wpo-pgo-cycle: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-pgo-cycle.sh

.PHONY: test-wpo-scalar
test-wpo-scalar: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' WPO_SCALAR_CLIBS='$(CLIBS)' sh test/wpo-scalar.sh

.PHONY: test-wpo-scalar-cfg
test-wpo-scalar-cfg: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	BENDER_CODEGEN_SUPEROPS=1 CC='$(HOSTCC)' WPO_SCALAR_CLIBS='$(CLIBS)' sh test/wpo-scalar-cfg.sh
	BENDER_CODEGEN_SUPEROPS=0 CC='$(HOSTCC)' WPO_SCALAR_CLIBS='$(CLIBS)' sh test/wpo-scalar-cfg.sh

.PHONY: test-wpo-feedback
.PHONY: bench-wpo-feedback
bench-wpo-feedback: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_feedback.py $(ARGS)

.PHONY: test-wpo-read-feedback
test-wpo-read-feedback: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B test/wpo-read-feedback.py

.PHONY: test-wpo-profile-v2
test-wpo-profile-v2: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	CC='$(HOSTCC)' BENDER_TEST_RUNTIME="$(BENDER_STATIC_LIBRARY)" BENDER_GC_VERIFY=1 \
	  $(BENDER_TARGET) --no-jit test/wpo-length-dump.ben
	CC='$(HOSTCC)' sh test/wpo-profile-v2.sh

test-wpo-feedback: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-feedback.sh

.PHONY: test-wpo-aggregate-parity
test-wpo-aggregate-parity: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-aggregate-parity.sh

.PHONY: test-wpo-recursive
test-wpo-recursive: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-recursive.sh

.PHONY: test-wpo-unboxed
test-wpo-unboxed: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-unboxed.sh

.PHONY: test-wpo-unboxed-parity
test-wpo-unboxed-parity: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-unboxed-parity.sh

.PHONY: test-wpo-length-coverage
test-wpo-length-coverage: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_length_coverage.py $(ARGS)

# Compile the diagnostic core separately and link it ahead of the archive.
# The installed runtime stays untouched. AI-authored by OpenAI GPT-6.3 Astra.
.PHONY: test-wpo-key-work
test-wpo-key-work: $(NATIVE_TEST_RUNTIME) build/c/bender.c
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	$(PYTHON) -B bench/wpo_key_work.py --inject build/c/key-work.c
	$(HOSTCC) $(BUILD_CFLAGS) $(BENDER_METAL_CFLAGS) $(BENDER_ANE_CFLAGS) -c build/c/key-work.c -o build/key-work.o
	$(PYTHON) -B bench/wpo_key_work.py $(ARGS) build/key-work.o $(RECORD_SLOW_OBJS)

.PHONY: test-wpo-semantic-coverage
test-wpo-semantic-coverage: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/test_wpo_dispatch_coverage.py
	$(PYTHON) -B bench/wpo_semantic_coverage.py $(ARGS)

.PHONY: bench-wpo-loop-numbers
bench-wpo-loop-numbers: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/wpo_loop_numbers.py $(ARGS)

.PHONY: test-wpo-shared-arrays
test-wpo-shared-arrays: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-global-arrays.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-shared-array-storage.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-shared-arrays.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-array-math.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-array-dense.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-array-captures.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-array-multi.py
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-array-exact-math.py
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-array-captures.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-result-region.ben
	CC='$(HOSTCC)' $(PYTHON) -B test/wpo-result-region.py
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-array-dense.py

.PHONY: test-wpo-unboxed-length test-wpo-array-length-report bench-wpo-array-length
test-wpo-array-length-report:
	$(PYTHON) -B bench/test_wpo_array_length.py

bench-wpo-array-length: test-wpo-unboxed-length test-wpo-array-length-report
	$(PYTHON) -B bench/wpo_array_length.py $(ARGS)

.PHONY: test-wpo-length-write test-wpo-array-write-report bench-wpo-array-write
test-wpo-array-write-report:
	$(PYTHON) -B bench/test_wpo_array_write.py
	$(PYTHON) -B bench/test_wpo_writer_controls.py

test-parallel-group: test-wpo-array-length-report test-wpo-array-write-report

.PHONY: test-wpo-array-barrier
test-wpo-array-barrier: $(NATIVE_TEST_RUNTIME) $(BENDER_STATIC_LIBRARY) build/c/bender.c
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-array-barrier.py

test-wpo-length-write: test-wpo-array-barrier
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-slot-storage-write.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-slot-storage-i32.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-full-write.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-induction-bounds.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-length-write-emit.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-length-write.py
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-write-i32.py
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-i32-full-write.py

bench-wpo-array-write: test-wpo-length-write test-wpo-array-write-report
	$(PYTHON) -B bench/wpo_array_write.py $(ARGS)

.PHONY: bench-wpo-writer-controls
bench-wpo-writer-controls: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' $(PYTHON) -B bench/wpo_writer_controls.py $(ARGS)

.PHONY: test-wpo-array-math-report bench-wpo-array-math
test-wpo-array-math-report:
	$(PYTHON) -B bench/test_wpo_array_math.py

test-parallel-group: test-wpo-array-math-report

bench-wpo-array-math: $(NATIVE_TEST_RUNTIME) test-wpo-array-math-report
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	$(PYTHON) -B bench/wpo_array_math.py $(ARGS)

test-wpo-unboxed-length: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' && test '$(NATIVE_EXECUTORS_MODE)' = enabled || { echo 'requires NATIVE_EXECUTORS=1' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-unboxed-length.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-unboxed-length.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-slot-storage.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-unboxed-length.py --cfg
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-length-guard.py
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-slot-storage-loop.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-length-loop-emit.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-length-loop.py

.PHONY: test-wpo-state
test-wpo-state: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-state-u32.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-state-call.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-state-carry.ben
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-state-chain.ben
	CC='$(HOSTCC)' sh test/wpo-state.sh
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-state-call.py

.PHONY: test-wpo-direct
test-wpo-direct: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-direct.sh

.PHONY: test-wpo-closure-parity
test-wpo-closure-parity: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-closure-parity.sh

.PHONY: test-wpo-loop-parity
test-wpo-loop-parity: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-loop-parity.sh

.PHONY: test-wpo-bounds
test-wpo-bounds: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-bounds.sh

.PHONY: test-wpo-parity
test-wpo-parity: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-parity.sh test/fixtures/wpo-vector.ben test/fixtures/wpo-mutation.ben

include bench/bytecode-coverage/targets.mk
