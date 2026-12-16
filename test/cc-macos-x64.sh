#!/bin/sh
# AI-authored cross-check: use the same target for bootstrap, VM and AOT.
exec /usr/bin/clang -arch x86_64 "$@"
