#!/bin/sh
# P1 review final check: 1M wave.ben (BENDER_LANES=11), 8be80eed vs review
# HEAD, 2 reps alternating, load1 gate before each trial (> 6: wait up to
# 5 min, else run and FLAG); then 1M density (test/lanes-1m-regression.ben)
# with HEAD, clean exit required. Run from the repository root:
#   sh bench/results/pid-review-gates/final-check.sh <pre-bin> <head-bin>
PRE=$1
HEAD=$2
clean() { env $(env | grep -E '^(BENDER|JANET)' | cut -d= -f1 | sed 's/^/-u /') BENDER_NO_PROFILE=1 "$@"; }
gate() {
  i=0
  while :; do
    l=$(sysctl -n vm.loadavg | awk '{print $2}')
    if awk "BEGIN{exit !($l<=6)}"; then echo "$l"; return; fi
    i=$((i+1)); [ $i -ge 20 ] && { echo "$l FLAGGED"; return; }
    sleep 15
  done
}
for rep in 1 2; do
  if [ $rep = 1 ]; then order="pre head"; else order="head pre"; fi
  for arm in $order; do
    if [ $arm = pre ]; then b=$PRE; else b=$HEAD; fi
    l=$(gate)
    r=$(clean BENDER_LANES=11 $b bench/cross-runtime/wave.ben 1000000 2>&1 >/dev/null | tail -1)
    echo "wave rep=$rep arm=$arm load1=$l $r"
  done
done
l=$(gate)
s=$(date +%s)
clean perl -e 'alarm 600; exec @ARGV' $HEAD test/lanes-1m-regression.ben > /tmp/p1rv-density.log 2>&1
rc=$?
echo "density arm=head load1=$l exit=$rc secs=$(( $(date +%s)-s )) $(tail -1 /tmp/p1rv-density.log)"
