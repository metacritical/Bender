# AI-authored boxed effectful original-PC main/captured-call gate.
.PHONY: test-native-main-region
test-native-main-region: $(NATIVE_TEST_RUNTIME)
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-main-region.sh

# AI-authored additive proof and generic/resident differential gate.
.PHONY: test-native-accumulation
test-native-accumulation: $(NATIVE_TEST_RUNTIME)
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-accumulation.sh

# AI-authored opt-in PC0-entry split, exact-state differential matrix.
.PHONY: test-native-deferred-region
test-native-deferred-region: $(NATIVE_TEST_RUNTIME)
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-deferred-region.sh

.PHONY: test-native-region-emit
test-native-region-emit: $(NATIVE_TEST_RUNTIME)
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-region-emit.sh

.PHONY: test-native-known-call
test-native-known-call: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-known-call requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-known-call.sh

.PHONY: test-native-poll-visible
test-native-poll-visible: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-poll-visible requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-poll-visible.sh

.PHONY: test-native-mandel-region
test-native-mandel-region: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-mandel-region requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-mandel-region.sh

.PHONY: test-native-pc0-entry
test-native-pc0-entry: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-pc0-entry requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-pc0-entry does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-pc0-entry.sh
