#!/bin/sh
# AI-authored phase qualification. Invoke from the integration checkout.
set -eu
test "$#" -eq 3 || { echo "usage: $0 PHASE COMMIT ABSOLUTE_OUTPUT_PARENT" >&2; exit 2; }
case "$1" in ''|*[!0-9]*) exit 2;; esac
case "$3" in /*) ;; *) exit 2;; esac
sha=$(git rev-parse --verify "$2^{commit}")
git merge-base --is-ancestor "$sha" HEAD
mkdir -p "$3"
run=$(mktemp -d "$3/p$1-$(git rev-parse --short "$sha").XXXXXXXX")
echo "$run"
echo "$sha" > "$run/commit"
git worktree add -q --detach "$run/checkout" "$sha"
cd "$run/checkout"
test "$(git rev-parse HEAD)" = "$sha"
test -z "$(git status --porcelain)"
step() {
    stage=$1
    shift
    echo "$stage: $*" >> "$run/commands"
    if "$@" > "$run/$stage.log" 2>&1; then
        echo "$stage passed" >> "$run/status"
    else
        rc=$?
        echo "$stage failed ($rc)" >> "$run/status"
        tail -15 "$run/$stage.log" >&2
        exit "$rc"
    fi
}
step build make -j4 all
step parity make test-wpo-parity
step upstream make test-clojure-compat
step test make -j4 -k test
test "$(git rev-parse HEAD)" = "$sha"
test -z "$(git status --porcelain)"
step bench make bench "ARGS=--out $run/report --blocks 5 --timeout 150 --no-build-bender"
test -s "$run/report/README.md"
tail -3 "$run/bench.log"
