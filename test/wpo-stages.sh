#!/bin/sh
# AI-authored TSV, append and artifact identity regression.
# From the repository root: BENDER="$PWD/build/bender" sh test/wpo-stages.sh
set -eu
bender=${BENDER:-$PWD/build/bender}
test -x "$bender" || { echo "wpo-stages: $bender is not built" >&2; exit 1; }
root=$(mktemp -d "${TMPDIR:-/tmp}/wpo-stages-XXXXXXXX")
root=$(cd "$root" && pwd)
trap 'rm -rf "$root"' EXIT HUP INT TERM

# Preserve the generated binding in a separate slot, so its actual symbol
# reaches the graph's extern lines and the comparison checks its spelling.
cat > "$root/gensym.ben" <<'EOF'
(defmacro indirect [x]
  (def callable (gensym))
  ~(do (var ,callable (identity ,x)) (,callable 1)))
(defn via-generated [f] (indirect f))
(print (via-generated identity))
EOF

export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_RECURSIVE=1
export BENDER_SA_REPORT=1 BENDER_SA_TYPES_REPORT=1 BENDER_FACTS_REPORT=1
unset BENDER_WPO_TIMINGS
report="$root/stages.tsv"

run() {
    side=$1
    mkdir "$root/run"
    "$bender" test/callgraph-golden-twice.ben "$PWD/tools/callgraph.ben" \
        test/fixtures/native-executor.ben "$root/gensym.ben" \
        --emit-native "$root/run/oracle" --emit-native-lib "$root/run/lib" \
        > "$root/run/stdout" 2> "$root/run/stderr"
    mv "$root/run" "$root/$side"
}

run off
test ! -e "$report"
printf 'previous\t0.000000000\t0\n' > "$report"
export BENDER_WPO_TIMINGS="$report"
run on

grep -Eq '^extern [0-9]+ _[[:alnum:]]+$' "$root/on/stdout"
test -s "$root/on/lib/native-executors.txt"
diff -r "$root/off" "$root/on"

# The same complete, ordered set of stages must append twice in one process.
# The emitted native.c size must match the final write count.
if ! awk -F '\t' -v bytes="$(wc -c < "$root/on/lib/native.c")" '
    NR == 1 { if ($0 != "previous\t0.000000000\t0") exit 1; next }
    NF != 3 || $1 !~ /^[a-z][a-z0-9-]*$/ ||
        $2 !~ /^[0-9]+\.[0-9]+$/ || $3 !~ /^[0-9]+$/ { exit 1 }
    $1 == "unit-load" { ++runs; stage = 0 }
    {
        ++stage
        if (runs == 1) {
            if ($1 in counts) exit 1
            counts[$1] = $3
            order[stage] = $1
            stages = stage
        } else if (runs != 2 || order[stage] != $1 || counts[$1] != $3) {
            exit 1
        }
    }
    END {
        if (runs != 2 || stage != stages || counts["unit-load"] < 3 ||
            counts["graph-walk"] <= 0 || counts["graph-fixpoint"] <= 0 ||
            counts["inference"] < counts["graph-walk"] ||
            counts["sa-cfa"] <= 0 || counts["sa-cfa-report"] <= 0 ||
            counts["sa-types-census"] <= 0 || counts["sa-types-powerset"] <= 0 ||
            counts["sa-facts"] <= 0 || counts["native-oracle"] <= 0 ||
            counts["native-candidates"] <= 0 || counts["native-recursion-plan"] <= 0 ||
            counts["executor-select"] <= 0 || counts["executor-emit"] <= 0 ||
            counts["native-c-assembly"] <= 0 || counts["native-c-write"] != bytes)
            exit 1
    }
' "$report"; then
    echo "wpo-stages: missing or malformed stage rows" >&2
    cat "$report" >&2
    exit 1
fi

# A later failure must leave the completed prefix and no row for the failed
# stage. The pinned fib executor needs a specific definition absent here.
if BENDER_WPO_TIMINGS="$root/partial.tsv" "$bender" tools/callgraph.ben "$root/gensym.ben" \
    --native-fib-frame --emit-native-lib "$root/refused" \
    > "$root/failure.stdout" 2> "$root/failure.stderr"; then
    echo "wpo-stages: native fib frame unexpectedly admitted" >&2
    exit 1
fi
grep -q 'no matching verified ten-word definition' "$root/failure.stderr"
test "$(tail -n 1 "$root/partial.tsv" | cut -f 1)" = "native-lib-setup"
echo "wpo-stages: append, completed-prefix reporting and byte-identical artifacts and CLI output"
