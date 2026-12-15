#!/bin/sh
# AI-authored I1 comparison. Keep the original REPO_ROOT [bench|check] [name...] entry point.
exec python3 -B "$(dirname "$0")/idiomatic-compare.py" "$@"
