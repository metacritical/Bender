#!/bin/sh
# G0a fixtures against an already built archive. For exact counts build with:
# make CFLAGS='-O2 -g -DBENDER_ALLOC_COUNT'
# Set SCRATCH_ALLOC_COUNT=1 when using that archive. C fixtures using state.h
# must match its compile switches; the normal reentry fixture uses public API.
# RIPWIRE_TEST_DEPS: src/core/buffer.c src/core/corelib.c src/core/pp.c src/core/string.c src/core/fiber.c src/core/marsh.c src/core/gc.c src/include/bender.h
set -eu
out=${SCRATCH_TEST_OUT:-tmp/scratch-fixtures}
mkdir -p "$out"
${CC:-cc} -O2 -g -Isrc/include -Isrc/conf test/c/test-scratch-reentry.c \
    build/libbender.a -lm -lpthread -ldl -o "$out/reentry"
BENDER_SCRATCH_BUFFERS=1 BENDER_NO_PROFILE=1 "$out/reentry"
if [ "${SCRATCH_ALLOC_COUNT:-0}" = 1 ]; then
    ${CC:-cc} -O2 -g -DBENDER_ALLOC_COUNT -Isrc/include -Isrc/conf -Isrc/core \
        test/c/test-scratch-buffers.c build/libbender.a -lm -lpthread -ldl \
        -o "$out/allocation-count"
    BENDER_SCRATCH_BUFFERS=1 BENDER_NO_PROFILE=1 "$out/allocation-count"
    BENDER_SCRATCH_BUFFERS=0 BENDER_NO_PROFILE=1 "$out/allocation-count" old
fi
