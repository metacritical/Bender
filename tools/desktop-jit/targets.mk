# Private experimental host, never included in default build/install lists.
.PHONY: desktop-jit desktop-jit-refresh-toolchain test-desktop-jit
desktop-jit: build/bender-jit

.PHONY: desktop-jit-platform
desktop-jit-platform:
	@test '$(NO_JIT)' != 1 || { echo "desktop JIT is excluded by NO_JIT=1" >&2; exit 1; }
	@test "$$(uname -sm)" = "Darwin arm64" || { echo "desktop JIT prototype requires arm64 macOS" >&2; exit 1; }
	@test '$(BENDERCONF_HEADER)' = 'src/conf/benderconf.h' && test '$(BENDER_NO_AMALG)' != 1 && test -z '$(RUN)' || \
		{ echo "desktop JIT requires the default native amalgamation and header configuration" >&2; exit 1; }

DESKTOP_JIT_CFLAGS=-O2 -std=c99 -fno-fast-math -ffp-contract=off -fwrapv -fno-math-errno -fno-trapping-math \
	-fvisibility=hidden -fPIC -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core
build/desktop-jit/runtime.o: build/c/bender.c tools/desktop-jit/targets.mk $(wildcard src/include/*.h) src/conf/benderconf.h | desktop-jit-platform
	mkdir -p build/desktop-jit
	/usr/bin/clang $(DESKTOP_JIT_CFLAGS) -c $< -o $@

build/desktop-jit/host: build/desktop-jit/runtime.o tools/desktop-jit/host.c tools/desktop-jit/desktop-unit.h tools/desktop-jit/targets.mk \
		$(wildcard src/include/*.h) src/conf/benderconf.h src/core/native_registry_internal.h | desktop-jit-platform
	mkdir -p build/desktop-jit
	/usr/bin/clang $(DESKTOP_JIT_CFLAGS) tools/desktop-jit/host.c $< -Wl,-export_dynamic $(CLIBS) -o $@

DESKTOP_JIT_TOOLCHAIN = build/desktop-jit/toolchain.json
$(DESKTOP_JIT_TOOLCHAIN): tools/desktop-jit/select-toolchain.py | desktop-jit-platform
	mkdir -p build/desktop-jit
	python3 -I $< $@

desktop-jit-refresh-toolchain: desktop-jit-platform
	mkdir -p build/desktop-jit
	python3 -I tools/desktop-jit/select-toolchain.py $(DESKTOP_JIT_TOOLCHAIN)

build/bender-jit: build/desktop-jit/host $(DESKTOP_JIT_TOOLCHAIN) tools/desktop-jit/run.py tools/desktop-jit/front.ben \
		tools/desktop-jit/child.py tools/desktop-jit/cache.py tools/desktop-jit/cache_recipe.py \
		tools/jit-executor-unit.ben $(wildcard tools/*.ben src/include/bender-*.h)
	mkdir -p build/desktop-jit/include build/desktop-jit/tools/desktop-jit
	cp src/include/bender.h src/conf/benderconf.h src/include/bender-*.h tools/desktop-jit/desktop-unit.h build/desktop-jit/include/
	cp tools/*.ben build/desktop-jit/tools/
	cp tools/desktop-jit/front.ben build/desktop-jit/tools/desktop-jit/
	cp tools/desktop-jit/child.py tools/desktop-jit/cache.py tools/desktop-jit/cache_recipe.py build/desktop-jit/
	cp tools/desktop-jit/run.py $@
	chmod +x $@

test-desktop-jit: desktop-jit
	python3 -I -m unittest discover -s tools/desktop-jit -p test_child.py
	python3 -I tools/desktop-jit/test_driver.py build/bender-jit
	python3 -I tools/desktop-jit/test_cache.py build/bender-jit
	python3 -I tools/desktop-jit/test_reduction.py build/bender-jit
	python3 -I bench/micro/desktop-jit/reduction-replay/run.py
