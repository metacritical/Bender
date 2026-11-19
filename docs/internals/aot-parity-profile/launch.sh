#!/bin/sh
# AI-authored: stdout regular file; exec preserves target process identity.
out=$1; shift
exec "$@" > "$out"
