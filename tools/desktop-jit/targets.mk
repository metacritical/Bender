# Private experimental host, never included in default build/install lists.
.PHONY: desktop-jit test-desktop-jit
desktop-jit: build/bender-jit

build/desktop-jit/host: build/c/bender.c tools/desktop-jit/host.c $(wildcard src/include/*.h) src/core/native_registry_internal.h
	@test "$$(uname -sm)" = "Darwin arm64" || { echo "desktop JIT prototype requires arm64 macOS" >&2; exit 1; }
	mkdir -p build/desktop-jit
	$(CC) -O2 -std=c99 -fvisibility=hidden -fPIC -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core \
		tools/desktop-jit/host.c build/c/bender.c -Wl,-export_dynamic $(CLIBS) -o $@

build/bender-jit: build/desktop-jit/host build/bender.h tools/desktop-jit/run.py tools/desktop-jit/front.ben \
		tools/desktop-jit/child.py tools/jit-executor-unit.ben $(wildcard tools/*.ben src/include/bender-*.h)
	mkdir -p build/desktop-jit/include build/desktop-jit/tools/desktop-jit
	cp build/bender.h src/include/bender-*.h build/desktop-jit/include/
	cp tools/*.ben build/desktop-jit/tools/
	cp tools/desktop-jit/front.ben build/desktop-jit/tools/desktop-jit/
	cp tools/desktop-jit/child.py build/desktop-jit/
	cp tools/desktop-jit/run.py $@
	chmod +x $@

test-desktop-jit: desktop-jit
	python3 -I tools/desktop-jit/test_driver.py build/bender-jit
