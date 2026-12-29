#!/bin/sh
# AI-authored golden-output gate for tools/callgraph.ben and the modules it
# loads. It runs the working-tree tools and the tools of a baseline git
# revision with the SAME build/bender over the same inputs, in the same
# modes and from the same tool and output paths, and requires every emitted
# byte to match: stdout, stderr, the exit
# status, and every file written under the output directory (native.c,
# native-names.txt, native-executors.txt, native-continuations.txt,
# native-linked.jdn, native-protected.jdn, dce-excluded.txt, ...).
#
# It is a refactoring guard, not a specification: any intended change to
# callgraph output fails it against an older baseline, by design.
#
#   make test-callgraph-golden                       # baseline HEAD
#   make test-callgraph-golden CALLGRAPH_GOLDEN_BASE=<rev>
#   make test-callgraph-golden CALLGRAPH_GOLDEN_SET="BENDER_NATIVE_S1A=0"
#
# Extra local inputs (e.g. a large out-of-tree program) can be added with
#   CALLGRAPH_GOLDEN_EXTRA="/abs/entry.ben[=/abs/profile.jdn] ..."
# Each runs in every mode, plus the profile modes when a profile is given.
# Set CALLGRAPH_GOLDEN_KEEP=1 to keep the scratch tree for inspection.
set -eu
repo=$(pwd)
bender=${BENDER:-$repo/build/bender}
base=${CALLGRAPH_GOLDEN_BASE:-HEAD}
test -x "$bender" || { echo "callgraph-golden: $bender is not built" >&2; exit 1; }
root=$(mktemp -d "${TMPDIR:-/tmp}/callgraph-golden-XXXXXXXX")
if test -z "${CALLGRAPH_GOLDEN_KEEP:-}"; then
    trap 'rm -rf "$root"' EXIT HUP INT TERM
else
    echo "callgraph-golden: scratch kept at $root"
fi
mkdir "$root/base" "$root/head" "$root/out-base" "$root/out-head" "$root/profiles"
git -C "$repo" archive "$base" tools | tar -x -C "$root/base"
if test "${CALLGRAPH_GOLDEN_FP_FIX:-0}" = 1; then
    test "$(git rev-parse "$base^{commit}")" = cfd899cfe457e99bcbaa4b63d6f4c7afbf482d03 || {
        echo "callgraph-golden: FP correction requires the original Stage 1 reference" >&2
        exit 2
    }
    # Apply the reviewed correction only to the disposable reference tools.
    # Neither tool output nor the working-tree emitter is edited.
    (cd "$root/base" && git apply --no-index "$repo/test/fixtures/callgraph-golden-fp.patch")
    echo "callgraph-golden: reference includes the speculative FP correction"
    base="$base + callgraph-golden-fp.patch"
fi
cp -R "$repo/tools" "$root/head/tools"
# Callgraph reads these; nothing inherited from the caller may differ
# between the two sides or leak into a run.
unset BENDER_NATIVE_EXECUTORS BENDER_EXECUTOR_EDGE_MIN_CALLS \
    BENDER_EXECUTOR_LEAF_MIN_CALLS BENDER_EXEC_DEBUG BENDER_CALL_DEBUG \
    BENDER_SHAPE_REPORT BENDER_SEED_DEBUG BENDER_PROFILE BENDER_PROFILE_OUT \
    BENDER_NATIVE_S3LITE BENDER_NATIVE_FIELD_HINT BENDER_NATIVE_EQ_IDENTITY \
    BENDER_NATIVE_S1A BENDER_INLINE_DEBUG BENDER_WPO_NOTES
# Emit-time switches to apply to BOTH sides, e.g. the kill-switch-off proof:
#   make test-callgraph-golden CALLGRAPH_GOLDEN_BASE=<rev> \
#     CALLGRAPH_GOLDEN_SET="BENDER_NATIVE_S3LITE=0 BENDER_NATIVE_S1A=0"
# Anything else the caller exports is dropped above, so it cannot make the two
# sides differ or silently change what is compared.
for kv in ${CALLGRAPH_GOLDEN_SET:-}; do
    case $kv in
        BENDER_NATIVE_*=*) export "$kv" ;;
        *) echo "callgraph-golden: CALLGRAPH_GOLDEN_SET accepts BENDER_NATIVE_*=value only: $kv" >&2; exit 2 ;;
    esac
done
export BENDER_NO_PROFILE=1
fx=test/fixtures
gx=$fx/callgraph-golden
ncases=0
failed=""

# normalize FILE: the only log content allowed to differ. Stack-trace frames
# inside the tools themselves name the tool file and line, which a pure
# code move changes; a run of such frames collapses to one marker line (the
# error message and every non-tool frame are still compared). Printed raw
# objects (`<tuple 0x...>`, e.g. callgraph's unknown-edge line) show heap
# addresses, which differ whenever allocation does.
normalize() {
    awk '
      /^  in .*\[[^]]*\/tools\/[^]]*\.ben\]/ { if (!intool) print "  in <tools frames>"; intool = 1; next }
      { intool = 0; print }' "$1" |
        sed -E 's/<([a-z/-]+) 0x[0-9A-Fa-f]+>/<\1 0xADDR>/g' > "$1.norm"
    mv "$1.norm" "$1"
}

# run SIDE CASE ENV... -- ARGS...: one callgraph invocation. The output
# Both tool snapshots take turns at the same path. A symlink is insufficient
# because file resolution can expose its destination while compiling. Restore
# the staged snapshot after each process, including a nonzero exit. Output
# goes to the same directory path (also observable) before being archived.
run_side() {
    side=$1; case=$2; shift 2
    snapshot="$root/$side/tools"
    tools="$root/tools"
    mv "$snapshot" "$tools"
    mkdir "$root/run" "$root/run/gen"
    envs=""
    while test "$1" != "--"; do envs="$envs $1"; shift; done
    shift
    set +e
    # shellcheck disable=SC2086
    if test "${twice:-}" = 1; then
        set -- "$repo/test/callgraph-golden-twice.ben" "$tools/callgraph.ben" "$@"
    else
        set -- "$tools/callgraph.ben" "$@"
    fi
    (cd "$repo" && env $envs "$bender" "$@" \
        > "$root/run/stdout" 2> "$root/run/stderr")
    echo $? > "$root/run/exit"
    set -e
    mv "$tools" "$snapshot"
    normalize "$root/run/stdout"
    normalize "$root/run/stderr"
    mv "$root/run" "$root/out-$side/$case"
}

# check CASE ENV... -- ARGS...: run both sides and compare byte-for-byte.
check() {
    case=$1
    ncases=$((ncases + 1))
    run_side base "$@"
    run_side head "$@"
    if ! diff -r "$root/out-base/$case" "$root/out-head/$case" > "$root/$case.diff" 2>&1; then
        failed="$failed $case"
        echo "callgraph-golden: MISMATCH $case" >&2
        head -40 "$root/$case.diff" >&2
    fi
}

gen="$root/run/gen"
# modes NAME ENTRY [EXTRA ARGS...]: the standard mode set for one input.
modes() {
    name=$1; entry=$2; shift 2
    check "$name.plain" -- "$entry" "$@"
    check "$name.native" -- "$entry" "$@" --emit-native "$gen"
    check "$name.lib" -- "$entry" "$@" --emit-native-lib "$gen"
    check "$name.lib-exec" BENDER_NATIVE_EXECUTORS=1 -- "$entry" "$@" --emit-native-lib "$gen"
    check "$name.lib-dce" -- "$entry" "$@" --emit-native-lib "$gen" --dce
}
# profile_modes NAME ENTRY PROFILE: profile-driven widening and selection.
profile_modes() {
    name=$1; entry=$2; prof=$3
    check "$name.prof-native" -- "$entry" --profile "$prof" --emit-native "$gen"
    check "$name.prof-lib" -- "$entry" --profile "$prof" --emit-native-lib "$gen"
    check "$name.prof-lib-exec" BENDER_NATIVE_EXECUTORS=1 -- "$entry" --profile "$prof" --emit-native-lib "$gen"
    check "$name.prof-lib-exec-min1" BENDER_NATIVE_EXECUTORS=1 BENDER_EXECUTOR_EDGE_MIN_CALLS=1 \
        BENDER_EXECUTOR_LEAF_MIN_CALLS=1 -- "$entry" --profile "$prof" --emit-native-lib "$gen"
    check "$name.prof-debug" BENDER_NATIVE_EXECUTORS=1 BENDER_EXEC_DEBUG=1 BENDER_CALL_DEBUG=1 \
        BENDER_SHAPE_REPORT=1 BENDER_SEED_DEBUG=1 -- "$entry" --profile "$prof" --emit-native-lib "$gen"
}

# Snapshot of the inline fixtures test/suite-callgraph.ben writes to /tmp.
for f in "$gx"/cg-*.ben; do
    n=$(basename "$f" .ben)
    case $n in cg-ext-decls|cg-dynamic-hint-module) continue ;; esac
    modes "$n" "$f"
done
modes cg-ext-externs "$gx/cg-ext.ben" --externs "$gx/cg-ext-decls.ben"
modes cg-promote-policy "$gx/cg-promote.ben" --int-policy promote
check cg-bad-policy -- "$gx/cg-promote.ben" --int-policy explode --emit-native "$gen"
check cg-usage --
# Two runs inside one process, as `bender --aot` runs the tool: the second
# must not see the first run's state through the module cache.
twice=1
check reentrant-executor BENDER_NATIVE_EXECUTORS=1 -- "$fx/native-executor.ben" --emit-native-lib "$gen"
check reentrant-linked -- "$gx/linked/app.ben" --emit-native-lib "$gen" --dce
twice=
# Native executor, continuation, linkage and identity fixtures, each with a
# profile recorded once (shared by both sides) from the program itself.
for n in native-executor native-executor-mixed native-executor-ops-main \
    native-continuation native-continuation-chain native-op-cost native-puti \
    native-identity-key native-call-ladder native-closure; do
    modes "$n" "$fx/$n.ben"
    prof="$root/profiles/$n.jdn"
    (unset BENDER_NO_PROFILE; cd "$repo" && BENDER_PROFILE=1 BENDER_PROFILE_OUT="$prof" \
        "$bender" "$fx/$n.ben" > /dev/null 2>&1) || true
    test -s "$prof" && profile_modes "$n" "$fx/$n.ben" "$prof"
done
modes native-private-main "$fx/native-private-main.ben"
# Tier-A kernels defined in an imported module (native-linked.jdn), from
# test/suite-native-linked.ben.
modes linked-app "$gx/linked/app.ben"
for n in caller direct duplicate prefix alias-collision name-collision malformed \
    profile-caller profile-duplicate profile-same-name; do
    modes "hx-$n" "$fx/hinted-export/$n.ben"
done
for p in positive ambiguous merged merged-conflict wrong-line; do
    profile_modes "hx-profile-$p" "$fx/hinted-export/profile-caller.ben" \
        "$fx/hinted-export/profile-$p.jdn"
done
profile_modes hx-profile-same-name "$fx/hinted-export/profile-same-name.ben" \
    "$fx/hinted-export/profile-same-name.jdn"

# Malformed profiles: the early retention parse and the full validator
# must refuse them with the same messages.
for p in two-forms bad-calls bad-signatures; do
    check "profile-$p" -- "$fx/native-executor.ben" --profile "$gx/profile-$p.jdn" --emit-native-lib "$gen"
done

# Optional out-of-tree inputs.
x=0
for spec in ${CALLGRAPH_GOLDEN_EXTRA:-}; do
    x=$((x + 1))
    entry=${spec%%=*}
    modes "extra$x" "$entry"
    case $spec in *=*) profile_modes "extra$x" "$entry" "${spec#*=}" ;; esac
done

if test -n "$failed"; then
    echo "callgraph-golden: FAILED against $base:$failed" >&2
    exit 1
fi
echo "callgraph-golden: $ncases cases byte-identical against $base"
