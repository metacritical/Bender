#!/bin/sh
# AI-authored regression: `make install` must provide everything an installed
# `bender --aot --native` needs. It installs into a private PREFIX, checks that
# every module the installed tools import is present, then builds and runs a
# tiny native AOT program from outside the repository using only the install.
# Run from the repository root:  make test-install-aot
set -eu
here=$(pwd)
root=$(mktemp -d "${TMPDIR:-/tmp}/bender-install-aot-XXXXXXXX")
trap 'rm -rf "$root"' EXIT HUP INT TERM
prefix="$root/prefix"
${MAKE:-make} install PREFIX="$prefix" LDCONFIG= > "$root/install.log" 2>&1 || {
    cat "$root/install.log" >&2; echo "make install failed" >&2; exit 1; }
tools="$prefix/lib/bender/tools"
# Every sibling module a tool imports (`(import ./name`), and the template
# callgraph slurps from its own directory, must be installed with it.
for tool in "$tools"/*.ben; do
    for dep in $(sed -n 's|^(import \./\([A-Za-z0-9_-]*\).*|\1|p' "$tool"); do
        test -f "$tools/$dep.ben" || {
            echo "installed $(basename "$tool") imports ./$dep, which is not installed" >&2; exit 1; }
    done
done
test -f "$tools/work-profile-template.c" || {
    echo "work-profile-template.c is not installed beside callgraph.ben" >&2; exit 1; }
# Tools that boot.ben spawns or runs by name (aot-run-tool / aot-tools-dir
# call sites), and files an installed tool slurps from its own directory by
# name (`"/name.ben"` / `"/name.c"` literals), must be installed as well.
for name in $(grep -E 'tooldir|aot-tools-dir|aot-run-tool' src/boot/boot.ben \
        | grep -oE '"/?[A-Za-z0-9_-]+\.ben"' | tr -d '"/' | sort -u) \
        $(grep -h 'slurp' "$tools"/*.ben | grep -oE '"/[A-Za-z0-9_-]+\.(ben|c)"' | tr -d '"/' | sort -u); do
    test -f "$tools/$name" || {
        echo "$name is spawned or read by name but is not installed" >&2; exit 1; }
done
test -f "$prefix/lib/bender/build/bender.h" && test -f "$prefix/lib/bender/build/libbender.a" || {
    echo "AOT root build/bender.h or build/libbender.a is not installed" >&2; exit 1; }
# A tiny native-eligible program, built and run from a directory with no
# access to the repository's tools/ or build/ trees.
work="$root/work"
mkdir "$work"
cat > "$work/tiny.ben" <<'EOF'
(defn spin [n]
  (var s 0)
  (for i 0 n (set s (+ s (* i 2))))
  s)
(print (spin 1000))
EOF
cd "$work"
export BENDER_TOOLS="$tools" BENDER_NO_PROFILE=1
XDG_CACHE_HOME="${XDG_CACHE_HOME:-$root/cache}"
export XDG_CACHE_HOME
"$prefix/bin/bender" --aot tiny.ben --native --no-auto-pgo -o tiny > build.log 2>&1 || {
    cat build.log >&2; echo "installed --aot --native build failed" >&2; exit 1; }
test -x ./tiny
./tiny > image.out
"$prefix/bin/bender" tiny.ben > vm.out
cmp image.out vm.out
test "$(cat image.out)" = 999000
cd "$here"
echo "installed --aot --native build passed"
