#!/bin/sh
# AI-authored: the batched gates that individual changes skip (user decision,
# 2026-12-07). Run before a release or the final benchmark panel.
#
#   test/deferred-gates.sh [all|executors|gcc|bench]
#
#   executors  full clang native-executor suite (make -k test-executors),
#              including the native-diff build matrix.
#   gcc        GCC compile check: build the runtime with $GCC (default
#              gcc-16 / gcc) in a scratch copy and run `make test` there.
#              Clang is the supported compiler; GCC only has to build and run.
#   bench      the full multi-language benchmark panel (bench/micro/bench-all).
#   all        executors, then gcc, then bench.
#
# Each step writes its log to $OUT (default $TMPDIR/bender-deferred-gates).
set -u
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=${OUT:-${TMPDIR:-/tmp}/bender-deferred-gates}
mkdir -p "$out"
what=${1:-all}
status=0

run_executors() {
	echo "== clang: make -k test-executors (log: $out/executors.log)"
	make -C "$here" -k test-executors </dev/null >"$out/executors.log" 2>&1 \
		&& echo "   pass" || { echo "   FAIL (see log; known failures: captured-state, private-registration, tvec)"; status=1; }
}

run_gcc() {
	gcc=${GCC:-$(command -v gcc-16 || command -v gcc)}
	echo "== GCC compile check with $gcc (log: $out/gcc.log)"
	tree="$out/gcc-tree"
	rm -rf "$tree"
	git -C "$here" worktree add --detach "$tree" HEAD >"$out/gcc.log" 2>&1 || { echo "   FAIL: worktree"; status=1; return; }
	if make -C "$tree" -j4 CC="$gcc" HOSTCC="$gcc" >>"$out/gcc.log" 2>&1 \
		&& make -C "$tree" CC="$gcc" HOSTCC="$gcc" test </dev/null >>"$out/gcc.log" 2>&1; then
		echo "   pass"
	else
		echo "   FAIL (see log)"; status=1
	fi
	git -C "$here" worktree remove --force "$tree" >/dev/null 2>&1
}

run_bench() {
	echo "== benchmark panel (results under $out/panel)"
	"$here/bench/micro/bench-all" --out "$out/panel" >"$out/bench.log" 2>&1 \
		&& echo "   done: $out/panel/table.md" || { echo "   FAIL (see $out/bench.log)"; status=1; }
}

case "$what" in
	executors) run_executors ;;
	gcc) run_gcc ;;
	bench) run_bench ;;
	all) run_executors; run_gcc; run_bench ;;
	*) echo "usage: $0 [all|executors|gcc|bench]"; exit 2 ;;
esac
exit $status
