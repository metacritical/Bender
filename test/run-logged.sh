#!/bin/sh
# AI-authored: run one test command with its output captured to a log file.
#
#   sh test/run-logged.sh LABEL LOGFILE COMMAND [ARGS...]
#
# On success print one line ("ok LABEL (Ns)") and keep the log. On failure
# print the failing command's full log and exit non-zero. Used by the `test`
# target so that `make -jN test` runs each suite as its own job without
# interleaving their output. Portable POSIX sh (no bashisms).

if test $# -lt 3; then
  echo "usage: run-logged.sh LABEL LOGFILE COMMAND [ARGS...]" >&2
  exit 2
fi
label=$1
log=$2
shift 2

logdir=${log%/*}
if test "$logdir" != "$log"; then
  mkdir -p "$logdir" || exit 1
fi

start=$(date +%s)
"$@" >"$log" 2>&1
status=$?
if test "$status" -eq 0; then
  end=$(date +%s)
  printf 'ok   %s (%ss)\n' "$label" "$((end - start))"
  exit 0
fi
end=$(date +%s)
printf 'FAIL %s (exit %s, %ss); full log (%s):\n' "$label" "$status" "$((end - start))" "$log"
cat "$log"
printf 'FAIL %s (exit %s)\n' "$label" "$status"
exit 1
