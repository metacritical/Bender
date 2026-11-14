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
# check <label> <expected> <cmd...>: run once, require exit status 0 and an
# exact stdout match. A nonzero exit status is a real failure, not noise.
check() {
  local label="$1" expected="$2"; shift 2
  local out status
  out=$("$@" 2>/dev/null)
  status=$?
  if [ "$status" -ne 0 ]; then
    echo "FAIL $label: exit status $status (expected 0)"
    FAILED=1
  elif [ "$out" != "$expected" ]; then
    echo "FAIL $label: output mismatch"
    diff <(printf '%s\n' "$out") <(printf '%s\n' "$expected") | head -10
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

# correctness first (fail fast on mismatch)
echo "--- correctness ---"
check "nbody 1000 source" '-0.169075164
-0.169087605' $B nbody.ben 1000
check "spectral 100 source" '1.274219991' $B spectralnorm.ben 100
check "fannkuch 7 source" '228
Pfannkuchen(7) = 16' $B fannkuch.ben 7
check "nbody 1000 native" '-0.169075164
-0.169087605' /tmp/bg-nbody 1000
check "spectral 100 native" '1.274219991' /tmp/bg-spectral 100
check "fannkuch 7 native" '228
Pfannkuchen(7) = 16' /tmp/bg-fannkuch 7
[ "$FAILED" -eq 0 ] || { echo; echo "correctness FAILED"; exit 1; }
echo

echo "--- perf ---"
time_case "nbody 5M interp" $B nbody.ben 5000000
time_case "nbody 5M native" /tmp/bg-nbody 5000000
time_case "spectral 2000 interp" $B spectralnorm.ben 2000
time_case "spectral 2000 native" /tmp/bg-spectral 2000
time_case "fannkuch 10 interp" $B fannkuch.ben 10
time_case "fannkuch 10 native" /tmp/bg-fannkuch 10
