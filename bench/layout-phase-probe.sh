#!/bin/bash
# AI-authored re-probe for BENDER_HOT_ENTRY_PHASE (src/core/layout.h,
# docs/internals/code-layout.md). Re-run it whenever run_vm changes.
#
# usage: bench/layout-phase-probe.sh OUTDIR
#   OUTDIR   a new directory (must not exist) for the trees, arms and results
#   PHASES   phases to build (default: 0 4 8 ... 60); the first is the
#            reference arm of every ratio
#   ROUNDS   timed rounds after one discarded warmup round (default 11)
#   WORKS    workloads (default: mandelbrot nbody regex-redux, plus
#            ttfx-expand ttfx-wipe ttfx-expand-AB when TTFX is set;
#            ttfx-wipe-AB is the same native image on wipe). Also
#            available: spectralnorm revcomp k-nucleotide binary-trees
#            fannkuch fasta (plain images) and mandelbrot-AB nbody-AB
#            spectralnorm-AB (native PGO images)
#   TTFX     path to a ttfx checkout (optional; enables the ttfx workloads)
#   AB=1     also build NATIVE_EXECUTORS=1 runtimes; required by *-AB works
#            (mandelbrot-AB and nbody-AB work without TTFX)
#   CFLAGS   base compiler flags (default -O2 -g)
#   WAIT_PATTERN  extended regex; timing also waits while `pgrep -f` matches
#            it (another benchmark harness, for example)
#
# The working tree (tracked and untracked, non-ignored files, so local edits
# are included) is copied into OUTDIR and built once. For every phase the
# runtime is then recompiled from that tree's build/c/bender.c with
# -DBENDER_HOT_ENTRY_PHASE=N, its run_vm placement is checked (address mod
# 4096 == N), and AOT images of the workloads are built from it. Then
# layout-phase-probe.py times paired, rotated rounds and prints the cycles
# table: per phase and workload, the median per-round ratio
# cycles(phase)/cycles(first phase) with a bootstrap 95% CI (> 1 = slower).
# Timing waits until no make, clang or cc1 process is running. Run it on a
# quiet machine; nothing else should be timing at the same time.
set -u
OUT=${1:?usage: layout-phase-probe.sh OUTDIR}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PHASES=${PHASES:-"0 4 8 12 16 20 24 28 32 36 40 44 48 52 56 60"}
ROUNDS=${ROUNDS:-11}
BASE_CFLAGS=${CFLAGS:-"-O2 -g"}
TTFX=${TTFX:-}
if [ -z "${WORKS:-}" ]; then
  WORKS="mandelbrot nbody regex-redux"
  [ -n "$TTFX" ] && WORKS="$WORKS ttfx-expand ttfx-wipe ttfx-expand-AB"
fi
case " $WORKS " in *-AB\ *) AB=1 ;; esac
AB=${AB:-}
[ -e "$OUT" ] && { echo "$OUT exists; pick a new directory" >&2; exit 2; }
export PATH=/usr/bin:/bin:/usr/sbin:/sbin:${PATH} LC_ALL=C
export PYTHONDONTWRITEBYTECODE=1 BENDER_LANES=0 BENDER_NO_PROFILE=1
unset BENDER_PROFILE BENDER_PROFILE_OUT NATIVE_EXECUTORS BENDER_NATIVE_EXECUTORS BENDER_CODEGEN_LEGACY
mkdir -p "$OUT/logs" "$OUT/scratch" "$OUT/arms"
OUT=$(cd "$OUT" && pwd)
export TMPDIR=$OUT/scratch XDG_CACHE_HOME=$OUT/cache
BG=$ROOT/bench/benchmarksgame
W="--seed 42 --max-frames 400 --dump-frames --input-file $TTFX/ruby-port/logo.txt"

kinds=plain; [ -n "$AB" ] && kinds="plain exec"
for kind in $kinds; do
  t=$OUT/tree-$kind; mkdir -p "$t"
  (cd "$ROOT" && git ls-files -z -co --exclude-standard | tar --null -T - -cf -) | tar -xf - -C "$t" \
    || { echo "copy of the tree failed" >&2; exit 1; }
  mk=""; [ $kind = exec ] && mk="NATIVE_EXECUTORS=1"
  (cd "$t" && make -j4 $mk CFLAGS="$BASE_CFLAGS" all) > "$OUT/logs/tree-$kind.log" 2>&1 \
    || { echo "$kind tree build failed: $OUT/logs/tree-$kind.log" >&2; exit 1; }
done

check_phase() {  # check_phase BINARY N: run_vm must sit at page offset N
  local a
  a=$(nm "$1" | awk '$3 == "_run_vm" || $3 == "run_vm" { print $1; exit }')
  [ -n "$a" ] || { echo "no run_vm symbol in $1" >&2; return 1; }
  [ $(( 0x$a % 4096 )) -eq "$2" ] || { echo "$1: run_vm at 0x$a, page offset $(( 0x$a % 4096 )), want $2" >&2; return 1; }
}

first=""
for p in $PHASES; do
  [ -z "$first" ] && first=$p
  A=$OUT/arms/p$p
  for kind in $kinds; do
    t=$OUT/tree-$kind; d=$A/$kind; mk=""; [ $kind = exec ] && mk="NATIVE_EXECUTORS=1"
    mkdir -p "$d/build" "$d/src"
    # Remove every core object: CFLAGS changes do not trigger a rebuild, and
    # the CLI links build/bender-vm.o (default NATIVE_EXECUTORS mode) while
    # build/bender.o on Darwin is a relink of build/bender-core.o.
    (cd "$t" && rm -f build/bender.o build/bender-core.o build/bender-vm.o build/bender-vm-core.o \
      build/bender build/libbender.a build/libbender-vm.a build/bender.h \
      && make $mk CFLAGS="$BASE_CFLAGS -DBENDER_HOT_ENTRY_PHASE=$p" build/bender build/libbender.a build/libbender-vm.a build/bender.h) \
      > "$OUT/logs/arm-p$p-$kind.log" 2>&1 || { echo "p$p $kind build failed" >&2; exit 1; }
    check_phase "$t/build/bender" "$p" || exit 1
    cp "$t/build/bender" "$t/build/libbender.a" "$t/build/libbender-vm.a" "$t/build/bender.h" "$d/build/"
    cp -R "$t/tools" "$d/tools"; cp -R "$t/src/include" "$t/src/conf" "$d/src/"
  done
  mkdir -p "$A/img" "$A/cache" "$A/aot"
  for w in $WORKS; do
    case $w in
      ttfx-expand|ttfx-wipe) img=ttfx; [ -e "$A/img/ttfx" ] && continue
        (cd "$TTFX" && env XDG_CACHE_HOME=$A/cache BENDER_AOT_TEST_ROOT=$A/aot \
          "$A/plain/build/bender" --aot janet-port/bin/ttfx-cli.ben -o "$A/img/ttfx") ;;
      ttfx-*-AB) img=ttfx-AB; [ -e "$A/img/ttfx-AB" ] && continue
        # One native image, PGO-trained on all five effects in turn.
        (cd "$TTFX" && for e in wipe highlight expand randomsequence scattered; do
          env BENDER_NATIVE_EXECUTORS=1 BENDER_TOOLS=$A/exec/tools XDG_CACHE_HOME=$A/cache BENDER_AOT_TEST_ROOT=$A/aot \
            "$A/exec/build/bender" --aot janet-port/bin/ttfx-cli.ben --native --pgo "$W $e" -o "$A/img/$img" || exit 1
        done) ;;
      *-AB) prog=${w%-AB}; img=$w
        case $prog in mandelbrot) pa=200 ;; nbody) pa=1000 ;; spectralnorm) pa=100 ;; *) echo "no AB recipe for $w" >&2; exit 2 ;; esac
        (cd "$BG" && env BENDER_NATIVE_EXECUTORS=1 BENDER_TOOLS=$A/exec/tools XDG_CACHE_HOME=$A/cache BENDER_AOT_TEST_ROOT=$A/aot \
          "$A/exec/build/bender" --aot $prog.ben --native --pgo "$pa" -o "$A/img/$img" < /dev/null) ;;
      *) img=$w
        (cd "$BG" && env XDG_CACHE_HOME=$A/cache BENDER_AOT_TEST_ROOT=$A/aot \
          "$A/plain/build/bender" --aot $w.ben -o "$A/img/$w" < /dev/null) ;;
    esac > "$OUT/logs/img-p$p-$w.log" 2>&1 || { echo "p$p image $w failed: $OUT/logs/img-p$p-$w.log" >&2; exit 1; }
    check_phase "$A/img/$img" "$p" || exit 1
  done
done

case " $WORKS " in *\ regex-redux\ *|*\ revcomp\ *|*\ k-nucleotide\ *)
  (cd "$BG" && env XDG_CACHE_HOME=$OUT/arms/p$first/cache BENDER_AOT_TEST_ROOT=$OUT/arms/p$first/aot \
    "$OUT/arms/p$first/plain/build/bender" --aot fasta.ben -o "$OUT/fasta" < /dev/null) > "$OUT/logs/fasta.log" 2>&1 \
    && "$OUT/fasta" 400000 > "$OUT/input-400000.fa" || { echo "fasta input failed" >&2; exit 1; } ;;
esac

ARMS=""; for p in $PHASES; do ARMS="$ARMS p$p"; done
busy() {
  pgrep -q -x make || pgrep -q -x clang || pgrep -q -x cc1 && return 0
  [ -n "${WAIT_PATTERN:-}" ] && pgrep -q -f "$WAIT_PATTERN"
}
while busy; do sleep 30; done
WORKS="$WORKS" TTFX="$TTFX" python3 "$ROOT/bench/layout-phase-probe.py" "$OUT" "$ROUNDS" $ARMS
