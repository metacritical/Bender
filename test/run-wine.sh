#!/bin/sh
# AI-authored: MinGW appends .exe to extensionless C fixture output names.
# Linux Wine opens the Unix path literally. Keep the argument list and exit
# status intact, including for the deliberate GC verifier failures.
set -eu
program=$1
shift
if [ ! -f "$program" ] && [ -f "$program.exe" ]; then
    program=$program.exe
fi
exec wine "$program" "$@"
