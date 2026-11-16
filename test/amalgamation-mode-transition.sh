#!/bin/sh
# AI-authored regression: run AFTER the wallgate in a disposable checkout.
# Usage: sh test/amalgamation-mode-transition.sh /path/to/gnu-make /path/to/cc /path/to/ar
# Default native ABI only, Linux or Darwin; no config.mk or feature flags.
# Archive checks sample members rather than proving the complete member set.
# Use a separate fresh checkout for each make version. No cross builds.
set -eu
if test "$#" -ne 3; then
    echo 'supply explicit make, compiler and archiver executable paths' >&2; exit 1
fi
MAKE=$1
CC=$2
AR=$3
PYTHON=${PYTHON:-python3}
case $(uname -s) in
    Darwin) LIBS='-lm -lpthread -ldl' ;;
    Linux) LIBS='-lm -lpthread -lrt -ldl' ;;
    *) echo 'only default native Darwin and Linux are supported' >&2; exit 1 ;;
esac
CFLAGS='-O2 -g'
COMMON_CFLAGS='-std=c99 -Wall -Wextra -Isrc/include -Isrc/conf -fvisibility=hidden -fPIC'
LDFLAGS='-rdynamic'
# Isolate inherited Make and compiler settings; Make and the embedder use the
# same explicitly selected compiler, linker flags and platform libraries.
clean_env() {
    env -i PATH="$PATH" HOME="${HOME:-/tmp}" TMPDIR="${TMPDIR:-/tmp}" "$@"
}
run_make() {
    clean_env "$MAKE" -j4 "CC=$CC" "HOSTCC=$CC" "HOSTAR=$AR" \
        "CFLAGS=$CFLAGS" "LDFLAGS=$LDFLAGS" "LIBBENDER_LDFLAGS=$LDFLAGS" \
        "CLIBS=$LIBS" "$@"
}
if test -e config.mk || test -e build/c/bender.c || test -e build/.amalgamation-mode.before-transition-test; then
    echo 'choose a fresh disposable checkout without config.mk or generated build products' >&2
    exit 1
fi

# Compare both content and nanosecond mtimes, including objects and products.
# This catches unnecessary recompilation/relinking even when bytes match.
snapshot() {
    "$PYTHON" -c '
import glob, hashlib, os
paths = ["build/.amalgamation-mode", "build/c/bender.c", "build/bender.o",
         "build/shell.o", "build/bender", "build/libbender.a"]
paths += glob.glob("build/core/*.bin.o") + glob.glob("build/core/*.boot.o")
paths += glob.glob("build/boot/*.boot.o") + ["build/bender_boot"]
paths += glob.glob("build/libbender.so") + glob.glob("build/libbender.dylib")
for path in sorted(paths):
    with open(path, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    print(path, os.stat(path).st_mtime_ns, digest)
' > "$1"
}

check_mode() {
    mode=$1
    if test "$mode" = 1; then
        grep -q '^/\* Image-only build' build/c/bender.c
    else
        grep -q '^/\* Amalgamated build' build/c/bender.c
    fi
    clean_env "$AR" t build/libbender.a > build/amalg-test-members.txt
    grep -qx 'bender.o' build/amalg-test-members.txt
    grep -qx 'shell.o' build/amalg-test-members.txt
    if test "$mode" = 1; then
        grep -qx 'abstract.bin.o' build/amalg-test-members.txt
        grep -qx 'gc_scratch.bin.o' build/amalg-test-members.txt
    else
        if grep -q '\.bin\.o$' build/amalg-test-members.txt; then
            echo 'stale modular object in full-amalgam archive' >&2; exit 1
        fi
    fi
    ./build/bender -e '(assert (= 2 (+ 1 1)))'
    # Link and execute a real embedder against the selected archive, in each
    # mode, with the explicitly selected runtime compiler and flags.
    # The fixed flag strings intentionally undergo shell word splitting.
    clean_env "$CC" $CFLAGS $COMMON_CFLAGS -Ibuild $LDFLAGS build/amalg-test-embedder.c build/libbender.a $LIBS -o build/amalg-test-embedder
    ./build/amalg-test-embedder
}

run_make BENDER_NO_AMALG=0 all
cat > build/amalg-test-embedder.c <<'EOF'
#include "bender.h"
int main(void) {
    bender_init();
    bender_deinit();
    return 0;
}
EOF
check_mode 0
# Model an old generated full amalgamation that predates the new stamp.
mv build/.amalgamation-mode build/.amalgamation-mode.before-transition-test
run_make BENDER_NO_AMALG=1 all
check_mode 1
snapshot build/amalg-test-before.txt
run_make BENDER_NO_AMALG=1 all
snapshot build/amalg-test-after.txt
cmp build/amalg-test-before.txt build/amalg-test-after.txt
run_make BENDER_NO_AMALG=0 all
check_mode 0
snapshot build/amalg-test-before.txt
run_make BENDER_NO_AMALG=0 all
snapshot build/amalg-test-after.txt
cmp build/amalg-test-before.txt build/amalg-test-after.txt
# Also exercise an ordinary stamped full -> image transition.
run_make BENDER_NO_AMALG=1 all
check_mode 1
run_make BENDER_NO_AMALG=0 all
check_mode 0
