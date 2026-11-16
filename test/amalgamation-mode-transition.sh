#!/bin/sh
# AI-authored regression: run AFTER the wallgate in a disposable checkout.
# Usage: sh test/amalgamation-mode-transition.sh /path/to/gnu-make-3.81
# A separate fresh checkout is required per make version/configuration.
set -eu
MAKE=${1:-make}
CC=${CC:-cc}
AR=${AR:-ar}
PYTHON=${PYTHON:-python3}
if test -e build/c/bender.c || test -e build/.amalgamation-mode.before-transition-test; then
    echo 'choose a fresh disposable checkout without generated build products' >&2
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
    "$AR" t build/libbender.a > build/amalg-test-members.txt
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
    # mode. Override CC/LIBS as appropriate for the platform under test.
    "$CC" -Ibuild build/amalg-test-embedder.c build/libbender.a ${LIBS:--lm -lpthread -ldl} -o build/amalg-test-embedder
    ./build/amalg-test-embedder
}

"$MAKE" -j4 BENDER_NO_AMALG=0 all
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
"$MAKE" -j4 BENDER_NO_AMALG=1 all
check_mode 1
snapshot build/amalg-test-before.txt
"$MAKE" -j4 BENDER_NO_AMALG=1 all
snapshot build/amalg-test-after.txt
cmp build/amalg-test-before.txt build/amalg-test-after.txt
"$MAKE" -j4 BENDER_NO_AMALG=0 all
check_mode 0
snapshot build/amalg-test-before.txt
"$MAKE" -j4 BENDER_NO_AMALG=0 all
snapshot build/amalg-test-after.txt
cmp build/amalg-test-before.txt build/amalg-test-after.txt
# Also exercise an ordinary stamped full -> image transition.
"$MAKE" -j4 BENDER_NO_AMALG=1 all
check_mode 1
"$MAKE" -j4 BENDER_NO_AMALG=0 all
check_mode 0
