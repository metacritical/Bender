#!/bin/sh
# AI-authored Wine AOT regression. From the repo root after the MinGW build:
#   sh test/wine-aot-smoke.sh x86_64-w64-mingw32-gcc
# Use the Windows CLI for emission and the Linux-hosted compiler for linking.
set -eu
cc=${1:?pass the Linux-hosted MinGW C compiler}
src=test/fixtures/aot-multiseed.ben
root=$(mktemp -d build/wine-aot.XXXXXXXX)
trap 'rm -rf "$root"' EXIT
export BENDER_TOOLS=./tools BENDER_NATIVE_EXECUTORS=0 BENDER_NO_PROFILE=1
sh test/run-wine.sh ./build/bender.exe --no-jit test/suite-aot-pe.ben
# Exercise the driver's own MinGW suffix on the Linux-hosted cross-link.
# Keep all sources and output names quoted. AI-authored by OpenAI GPT-6.3 Astra.
sh test/run-wine.sh ./build/bender.exe --no-jit -e '
    (import ./tools/aot-pe :as pe)
    (each flag ((pe/target (os/which) "." "app") :libs) (print flag))' >"$root/link.flags"
libs=$(tr -d '\r' <"$root/link.flags")
test -n "$libs"

# Force the nested CLI to locate tools from a Windows absolute argv[0].
# Exercise the explicit override independently for the hybrid build.
# AI-authored by OpenAI GPT-6.3 Astra.
(
    unset BENDER_TOOLS
    export BENDER_PROBE_SOURCE="$src" BENDER_PROBE_OUT="$root/plain"
    sh test/run-wine.sh ./build/bender.exe -e '
        (def exe (os/realpath (dyn :executable)))
        (assert (string/find "\\" exe))
        (os/exit (os/execute [exe "--aot" (os/getenv "BENDER_PROBE_SOURCE")
                              "-c" "-o" (os/getenv "BENDER_PROBE_OUT")]))'
)
test -s "$root/plain.c"
sh test/run-wine.sh ./build/bender.exe --aot "$src" --native --no-auto-pgo \
    -c -o "$root/hybrid"

link() {
    output=$1
    shift
    "$cc" -Werror=implicit-function-declaration \
        -O3 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off \
        -Ibuild -Isrc/include "$@" $libs -o "$output"
}
link "$root/plain.exe" "$root/plain.c" build/libbender-vm.a
link "$root/hybrid.exe" -DBENDER_AOT_NATIVE_INIT -DBENDER_AOT_TRAINED=1 \
    -DBENDER_NATIVE_TELEMETRY=0 "$root/hybrid.c" "$root/hybrid-native/native.c" \
    build/libbender.a
# Use the same target flags as the Windows driver. The Linux-hosted linker
# runs outside Wine. AI-authored by OpenAI GPT-6.3 Astra.
sh test/run-wine.sh ./build/bender.exe --no-jit -e '
    (import ./tools/aot-pe :as pe)
    (each flag ((pe/target (os/which) "." "app") :size) (print flag))' >"$root/size.flags"
sizeflags=$(tr -d '\r' <"$root/size.flags")
test -n "$sizeflags"
link "$root/size.exe" -Oz -ffunction-sections -fdata-sections $sizeflags \
    "$root/plain.c" build/libbender-vm.a
test "$(wc -c <"$root/size.exe")" -le "$(wc -c <"$root/plain.exe")"

run_case() {
    arg=$1 expected=$2
    sh test/run-wine.sh ./build/bender.exe "$src" "$arg" >"$root/interpreter.out"
    tr -d '\r' <"$root/interpreter.out" >"$root/interpreter.text"
    printf '%s\n' "$expected" >"$root/expected"
    cmp "$root/expected" "$root/interpreter.text"
    for image in plain hybrid size; do
        sh test/run-wine.sh "$root/$image.exe" "$arg" >"$root/$image.out"
        cmp "$root/interpreter.out" "$root/$image.out"
    done
}
run_case 42 "43 1"
run_case 7 "seven! 1"
echo "PASS Wine AOT: plain, hybrid and size PE images agree with the interpreter on both workloads"
