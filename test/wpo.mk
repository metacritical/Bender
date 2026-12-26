# AI-authored native-only qualification; VM suites are discovered by make test.
.PHONY: test-wpo-parity
test-wpo-parity: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	CC='$(HOSTCC)' sh test/wpo-parity.sh test/fixtures/wpo-vector.ben test/fixtures/wpo-mutation.ben
