#!/bin/sh
# tools/p2-killswitch-matrix.sh -- run the P2 suites under every pair of P2
# kill switches, and with all of them off, on two binaries, and report any
# config whose outcome differs between them.
#
# usage: tools/p2-killswitch-matrix.sh NEW_BENDER BASE_BENDER OUTDIR [suite ...]
#
# A suite that asserts a P2-specific effect skips that assertion under its own
# switch (os/getenv), so under any config both binaries should agree: a
# suite that passes on the baseline must pass on the new binary. Exit
# codes are checked (a hang past the alarm or at exit is a failure).
# Each config runs with BENDER_LANES unset; the all-off config also runs
# under BENDER_LANES=0 and BENDER_LANES=2.
NEW=$1; BASE=$2; OUT=$3; shift 3
SUITES=${*:-"suite-p2-inbox suite-p2-inbox-wakeup suite-p2-mailbox suite-p2-parkroot suite-p2-recvfast suite-p2-runnext suite-p2-runnext-fair suite-p2-wake suite-p2-stop-pace suite-sched-fairness suite-mailbox suite-proc suite-lanes"}
SW="BENDER_P2_WAKE BENDER_P2_INBOX BENDER_P2_MAILBOX BENDER_SCHED_RUNNEXT BENDER_P2_RECVFAST BENDER_P2_PARKROOT BENDER_P2_INBOX_RECHECK"
mkdir -p "$OUT" || exit 2
cfgs=""
set -- $SW
for a in "$@"; do
  seen=0
  for b in $SW; do
    if [ $seen -eq 1 ]; then cfgs="$cfgs $a=0,$b=0"; fi
    [ "$a" = "$b" ] && seen=1
  done
done
alloff=$(echo $SW | sed 's/ /=0,/g')=0
cfgs="$cfgs $alloff"
run1() { # bin cfg lanes suite -> exit code
  envs=$(echo "$2" | tr ',' ' ')
  if [ "$3" = unset ]; then
    env -u BENDER_LANES $envs perl -e 'alarm 180; exec @ARGV' "$1" "test/$4.ben" > "$OUT/last.out" 2>&1
  else
    env BENDER_LANES=$3 $envs perl -e 'alarm 180; exec @ARGV' "$1" "test/$4.ben" > "$OUT/last.out" 2>&1
  fi
  rc=$?
  [ $rc -eq 0 ] && grep -q "✘" "$OUT/last.out" && rc=99
  echo $rc
}
diff=0; total=0; newfail=0
for c in $cfgs; do
  lanes="unset"; [ "$c" = "$alloff" ] && lanes="unset 0 2"
  for l in $lanes; do
    for s in $SUITES; do
      rn=$(run1 "$NEW" "$c" "$l" "$s"); cp "$OUT/last.out" "$OUT/new.out"
      rb=$(run1 "$BASE" "$c" "$l" "$s")
      total=$((total+1))
      st=same
      if [ "$rn" != 0 ] && [ "$rb" = 0 ]; then st=REGRESSION; diff=$((diff+1)); cp "$OUT/new.out" "$OUT/regress-$s-$l-$(echo $c | tr ',=' '__').out"; fi
      if [ "$rn" = 0 ] && [ "$rb" != 0 ]; then st=fixed; fi
      [ "$rn" != 0 ] && newfail=$((newfail+1))
      echo "$st new=$rn base=$rb lanes=$l $s $c"
    done
  done
done
echo "TOTAL runs=$total regressions=$diff new-failures=$newfail"
[ $diff -eq 0 ]
