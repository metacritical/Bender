.PHONY: bench-bytecode-coverage bench-bytecode-numeric
.PHONY: bench-bytecode-nbody bench-bytecode-variants bench-bytecode-recurrence
.PHONY: bench-bytecode-layouts
bench-bytecode-layouts: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/bytecode-coverage/layouts.py $(ARGS)

.PHONY: bench-bytecode-captured bench-bytecode-transactions
bench-bytecode-transactions: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/bytecode-coverage/transaction-tests.py
	$(PYTHON) -B bench/bytecode-coverage/transactions.py $(ARGS)

.PHONY: test-wpo-retain-i32
test-wpo-retain-i32: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-retain-i32.ben
	CC='$(HOSTCC)' WPO_MACHINE_CLIBS='$(CLIBS)' $(PYTHON) -B test/wpo-retain-i32.py

bench-bytecode-captured: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/bytecode-coverage/captured.py $(ARGS)

.PHONY: bench-bytecode-fasta
bench-bytecode-fasta: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/bytecode-coverage/fasta.py $(ARGS)

bench-bytecode-variants: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/bytecode-coverage/extended-variants.py $(ARGS)

bench-bytecode-recurrence: $(NATIVE_TEST_RUNTIME)
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-nonnegative-ranges.ben
	$(PYTHON) -B bench/bytecode-coverage/recurrence.py $(ARGS)

bench-bytecode-nbody: $(NATIVE_TEST_RUNTIME)
	BENDER_NO_PROFILE=1 $(BENDER_TARGET) --no-jit test/suite-wpo-strip-receivers.ben
	$(PYTHON) -B bench/bytecode-coverage/nbody.py $(ARGS)

bench-bytecode-coverage:
	@test -n "$(SITE_VM)" && test -n "$(OUT)" || { echo 'set SITE_VM to the instrumented interpreter and OUT to a new directory' >&2; exit 1; }
	python3 -B bench/bytecode-coverage/qualify.py --site-vm "$(SITE_VM)" --out "$(OUT)" $(if $(AOT_VM),--aot-vm "$(AOT_VM)")
	python3 -B bench/bytecode-coverage/paired.py "$(OUT)" --out "$(OUT)/paired"

bench-bytecode-numeric: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/bytecode-coverage/peer-tests.py
	$(PYTHON) -B bench/bytecode-coverage/numeric.py $(ARGS)
