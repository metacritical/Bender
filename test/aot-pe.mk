# Inspect the Windows link recipes from a POSIX build. AI-authored by OpenAI GPT-6.3 Astra.
.PHONY: test-mingw-import-libs test-aot-pe-driver
test-mingw-import-libs:
	MAKE='$(MAKE)' sh test/mingw-import-libs.sh

test-aot-pe-driver: $(BENDER_TARGET)
	BENDER_NO_PROFILE=1 $(PYTHON) -B test/aot-pe-driver.py $(BENDER_TARGET)
