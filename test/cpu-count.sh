#!/bin/sh
# AI-authored: print the number of online CPUs, or 1 if it cannot be found.
# Used by the Makefile `test` target to choose a default job count
# (override with TEST_JOBS=N; TEST_JOBS=1 forces the serial path).
for probe in "getconf _NPROCESSORS_ONLN" "nproc" "sysctl -n hw.ncpu"; do
  n=$($probe 2>/dev/null) || continue
  case "$n" in
    ''|*[!0-9]*) continue ;;
  esac
  if test "$n" -ge 1; then
    echo "$n"
    exit 0
  fi
done
# Windows (MSYS/MinGW) exposes the count through the environment.
case "${NUMBER_OF_PROCESSORS:-}" in
  ''|*[!0-9]*) ;;
  *) if test "$NUMBER_OF_PROCESSORS" -ge 1; then echo "$NUMBER_OF_PROCESSORS"; exit 0; fi ;;
esac
echo 1
