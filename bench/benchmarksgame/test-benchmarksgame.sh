#!/bin/sh
# Correctness gate for the Benchmarks Game suite.
#
# Runs every program twice -- once from source and once as a plain `--aot`
# image -- and requires both an exit status of 0 and output identical to the
# reference file in expected/. Meant to run in well under 30 seconds, so it
# uses the small reference sizes from the CLBG description pages, not the
# performance sizes (those live in run.sh).
#
# Usage: test-benchmarksgame.sh <bender-binary> [<work-dir>]
# Explicitly NOT wired into `make test`: `make test-benchmarksgame` is opt-in.

set -u

B=${1:?"usage: test-benchmarksgame.sh <bender-binary> [<work-dir>]"}
WORK=${2:-$(mktemp -d "${TMPDIR:-/tmp}/bgtest-XXXXXX")}
DIR=$(cd "$(dirname "$0")" && pwd)
EXP="$DIR/expected"

mkdir -p "$WORK"
FAILED=0
PASSED=0

fail() {
  echo "FAIL: $*"
  FAILED=$((FAILED + 1))
}

pass() {
  PASSED=$((PASSED + 1))
}

# run_case <label> <expected-file> <stdin-file|-|> <cmd...>
# Compares stdout to the expected file byte for byte and requires exit 0.
run_case() {
  label=$1
  expected=$2
  input=$3
  shift 3
  out="$WORK/out.$label"
  if [ "$input" = "-" ]; then
    "$@" > "$out" 2> "$WORK/err.$label"
  else
    "$@" < "$input" > "$out" 2> "$WORK/err.$label"
  fi
  status=$?
  if [ "$status" -ne 0 ]; then
    fail "$label: exit status $status (expected 0)"
    sed -n '1,5p' "$WORK/err.$label"
    return
  fi
  if ! cmp -s "$out" "$expected"; then
    fail "$label: output differs from $(basename "$expected")"
    cmp "$out" "$expected" 2>&1 | sed -n '1p'
    return
  fi
  pass
}

# One case for each program: `<name> <args...> <stdin>` where stdin may be a
# file path or `-` for none.
check_program() {
  name=$1
  small_args=$2
  stdin=$3
  src="$DIR/$name.ben"
  expected="$EXP/$4"

  if [ ! -f "$expected" ]; then
    fail "$name: missing reference file expected/$4"
    return
  fi

  # 1. From source.
  if [ "$stdin" = "-" ]; then
    run_case "$name.source" "$expected" - "$B" "$src" $small_args
  else
    run_case "$name.source" "$expected" "$stdin" "$B" "$src" $small_args
  fi

  # 2. As a plain --aot image (no --native/--pgo: this gate must stay cheap).
  image="$WORK/$name.img"
  if ! "$B" --aot "$src" -o "$image" > "$WORK/aot.$name.log" 2>&1; then
    fail "$name: --aot build failed"
    sed -n '1,5p' "$WORK/aot.$name.log"
    return
  fi
  if [ "$stdin" = "-" ]; then
    run_case "$name.image" "$expected" - "$image" $small_args
  else
    run_case "$name.image" "$expected" "$stdin" "$image" $small_args
  fi
}

# The generated FASTA input is this suite's own fasta output; regenerate it
# and confirm it still matches the checked-in reference before using it as
# stdin for the three FASTA readers.
gen="$WORK/input.1000.fa"
if ! "$B" "$DIR/fasta.ben" 1000 > "$gen" 2> "$WORK/fasta.gen.err"; then
  fail "fasta: could not generate the shared 1000-base input"
  sed -n '1,5p' "$WORK/fasta.gen.err"
elif ! cmp -s "$gen" "$EXP/input.1000.fa"; then
  fail "fasta: generated input differs from expected/input.1000.fa"
  cmp "$gen" "$EXP/input.1000.fa" 2>&1 | sed -n '1p'
else
  pass
fi

check_program fasta       1000 -        fasta.1000.out
check_program binary-trees 10  -        binary-trees.10.out
check_program mandelbrot  200  -        mandelbrot.200.out
check_program revcomp     ""   "$EXP/input.1000.fa"  revcomp.1000.out
check_program k-nucleotide ""  "$EXP/input.1000.fa"  knucleotide.1000.out
check_program regex-redux ""   "$EXP/input.1000.fa"  regexredux.1000.out
check_program nbody       1000 -        nbody.1000.out
check_program spectralnorm 100 -        spectralnorm.100.out
check_program fannkuch    7    -        fannkuch.7.out

echo
echo "test-benchmarksgame: $PASSED passed, $FAILED failed"
if [ "$FAILED" -ne 0 ]; then
  echo "work dir kept: $WORK"
  exit 1
fi
rm -rf "$WORK"
exit 0
