#!/bin/bash
# Benchmarks Game runs for Bender/Bender: repeated timing, mean/min/max.
# Usage: ./run.sh [reps]   (default reps=3)
# Reports elapsed (real) seconds like the game does; also prints user+sys.
# Binaries must already be built (see build.sh / README).
set -u
REPS=${1:-3}
cd "$(dirname "$0")"
B=../../build/bender

machine() {
  sysctl -n machdep.cpu.brand_string 2>/dev/null || uname -m
  echo "bun: $(bun --version 2>/dev/null || echo n/a)"
}

FAILED=0
# check_file <label> <expected-file> <stdin-file|-> <cmd...>: run once, require
# exit status 0 and stdout byte-identical to the reference file. A nonzero exit
# status is a real failure now, not noise. Output goes straight to a file so
# trailing newlines are compared exactly (command substitution would strip
# them, and four of these programs end their output with a bare newline).
CHECK_OUT=${TMPDIR:-/tmp}/bg-check.out
check_file() {
  local label="$1" expected="$2" input="$3"; shift 3
  local status
  if [ "$input" = "-" ]; then
    "$@" > "$CHECK_OUT" 2>/dev/null
    status=$?
  else
    "$@" < "$input" > "$CHECK_OUT" 2>/dev/null
    status=$?
  fi
  if [ "$status" -ne 0 ]; then
    echo "FAIL $label: exit status $status (expected 0)"
    FAILED=1
  elif ! cmp -s "$CHECK_OUT" "$expected"; then
    echo "FAIL $label: output differs from $(basename "$expected")"
    cmp "$CHECK_OUT" "$expected" 2>&1 | head -1
    FAILED=1
  else
    echo "OK $label"
  fi
}

# time_case <label> <cmd...>: run REPS times, print each + stats
time_case() {
  local label="$1"; shift
  echo "### $label ($REPS reps)"
  local times=()
  for ((i = 1; i <= REPS; i++)); do
    local t
    t=$(TIMEFORMAT=%R; { time "$@" > /dev/null 2>&1; } 2>&1)
    times+=("$t")
    echo "  rep $i: ${t}s"
  done
  local stats
  stats=$(printf "%s\n" "${times[@]}" | python3 -c "
import sys, statistics
ts = sorted(float(l) for l in sys.stdin if l.strip())
print(f'mean={statistics.mean(ts):.3f} min={ts[0]:.3f} max={ts[-1]:.3f} n={len(ts)}')")
  echo "  $stats"
}

echo "machine: $(machine)"
echo "date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
echo

build_native() {
  local src="$1" out="$2"
  BENDER_TOOLS=../../tools $B --aot "$src" --native -o "$out" > /dev/null 2>&1 \
    || { echo "BUILD FAILED: $src"; exit 1; }
  echo "built $out ($(cat "${out}-native/native-names.txt" 2>/dev/null | tr '\n' ' '))"
}

build_native nbody.ben /tmp/bg-nbody
build_native spectralnorm.ben /tmp/bg-spectral
build_native fannkuch.ben /tmp/bg-fannkuch
echo

# Correctness first, against the checked-in reference outputs. `make
# test-benchmarksgame` is the authoritative gate (source plus plain --aot
# image); this repeats it for the binaries built above so a broken native
# build is caught before any timing is recorded.
echo "--- correctness ---"
FASTA_IN=expected/input.1000.fa
check_file "fasta 1000"          expected/fasta.1000.out        - $B fasta.ben 1000
check_file "binary-trees 10"     expected/binary-trees.10.out   - $B binary-trees.ben 10
check_file "mandelbrot 200"      expected/mandelbrot.200.out    - $B mandelbrot.ben 200
check_file "revcomp 1000"        expected/revcomp.1000.out      "$FASTA_IN" $B revcomp.ben
check_file "k-nucleotide 1000"   expected/knucleotide.1000.out  "$FASTA_IN" $B k-nucleotide.ben
check_file "regex-redux 1000"    expected/regexredux.1000.out   "$FASTA_IN" $B regex-redux.ben
check_file "nbody 1000"          expected/nbody.1000.out        - $B nbody.ben 1000
check_file "spectralnorm 100"    expected/spectralnorm.100.out  - $B spectralnorm.ben 100
check_file "fannkuch 7"          expected/fannkuch.7.out        - $B fannkuch.ben 7
check_file "nbody 1000 native"   expected/nbody.1000.out        - /tmp/bg-nbody 1000
check_file "spectral 100 native" expected/spectralnorm.100.out  - /tmp/bg-spectral 100
check_file "fannkuch 7 native"   expected/fannkuch.7.out        - /tmp/bg-fannkuch 7
[ "$FAILED" -eq 0 ] || { echo; echo "correctness FAILED"; exit 1; }
echo

# Performance sizes: chosen so a single source run lands roughly in the
# 0.3-3 s band on an M2 Pro (fasta's N, binary-trees' max depth, mandelbrot's
# bitmap size). These are timings for information, not a gate.
#
# The three FASTA readers share one generated input, and each was measured at
# its own size: k-nucleotide is the slowest of the three, so the shared file
# uses its size and the other two simply run faster.
PERF_FASTA=400000
PERF_FASTA_IN=/tmp/bg-input-$PERF_FASTA.fa
$B fasta.ben $PERF_FASTA > "$PERF_FASTA_IN" 2>/dev/null

echo "--- perf ---"
time_case "fasta 700000 interp" $B fasta.ben 700000
time_case "binary-trees 16 interp" $B binary-trees.ben 16
time_case "mandelbrot 1600 interp" $B mandelbrot.ben 1600
time_case "revcomp $PERF_FASTA interp" $B revcomp.ben < "$PERF_FASTA_IN"
time_case "k-nucleotide $PERF_FASTA interp" $B k-nucleotide.ben < "$PERF_FASTA_IN"
time_case "regex-redux $PERF_FASTA interp" $B regex-redux.ben < "$PERF_FASTA_IN"
