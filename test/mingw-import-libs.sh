#!/bin/sh
# Check actual GNU Make link recipes without requiring a Windows toolchain.
# AI-authored by OpenAI GPT-6.3 Astra.
set -eu
plan=$("${MAKE:-make}" -nB UNAME=MINGW HAS_SHARED=1 all \
    test-gc-alloc-fast-parity test-gc-sweep-page-cache-parity test-arena-trim-accounting)
printf '%s\n' "$plan" | awk '
    /--out-implib,build\/bender[.]lib([[:space:]]|$)/ {
        if ($0 !~ / -o build\/bender[.]exe /) bad++
        cli++
    }
    /--out-implib,build\/libbender[.]lib([[:space:]]|$)/ {
        if ($0 !~ / -shared /) bad++
        dll++
    }
    / -o build\/test-gc-alloc-/ { alloc++ }
    / -o build\/test-gc-sweep-/ { sweep++ }
    / -o build\/test-arena-trim-accounting/ { trim++ }
    END {
        if (bad || cli != 1 || dll != 1 || alloc != 4 || sweep != 4 || trim != 1) {
            print "unexpected MinGW import writers or parity fixtures:", cli, dll, alloc, sweep, trim, bad
            exit 1
        }
    }'
echo "PASS MinGW CLI and shared library each own one import output"
