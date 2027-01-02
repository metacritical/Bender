# Exercise stdio error boundaries in the actual runtime amalgamation.
# AI-authored by OpenAI GPT-6.3 Astra.
.PHONY: test-io-batches
test-io-batches: build/c/bender.c build/bender.h
	@test -z '$(RUN)' || { echo 'requires a POSIX host' >&2; exit 1; }
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DIO_BATCH_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-io-batches.c $(CLIBS) -o build/test-io-batches
	BENDER_LANES=0 ./build/test-io-batches
